#include "AndroidStream.h"
#include "DeviceManager.h"
#include "ProcessUtil.h"
#include "VideoDecoder.h"

#include <QProcess>
#include <QThread>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QTransform>
#include <QTcpSocket>
#include <QFileInfo>
#include <QDateTime>
#include <QtEndian>
#include <QFile>
#include <QCoreApplication>

AndroidStream::AndroidStream(QObject* parent) : QObject(parent) {}
AndroidStream::~AndroidStream() { stop(); }

bool AndroidStream::start(const QString& serial, int maxDim, bool wireless) {
    if (m_running) stop();
    m_serial = serial;
    m_maxDim = maxDim;
    m_wireless = wireless;
    m_running = true;
    m_thread = QThread::create([this]{ runScrcpy(); });
    m_thread->start();
    return true;
}

// scrcpy server 模式：设备侧 MediaCodec 采集编码（对标 scrcpy，USB/无线共用）。
// USB：高码率高帧率；无线：自动降到 150kbps/800p/3fps。
// 协议（v4.1, tunnel_forward）：video socket 依次为
//   [1B dummy][64B 设备名][4B codec "h264"][4B 宽][4B 高]
//   之后每帧 [8B pts][4B len][len 字节 Annex-B H264]（首帧为 SPS/PPS 配置包）
// 需要建立两条连接（video + control）server 才开始采集。
// 外层：会话失败自动重试（无线链路不稳时 server 会话可能随时中断）
void AndroidStream::runScrcpy() {
    auto adbLogLocal = [](const QString& msg) {
        QFile dbg(QCoreApplication::applicationDirPath() + "/debug.log");
        if (dbg.open(QIODevice::Append)) { dbg.write(("SCPY: " + msg + "\n").toUtf8()); dbg.close(); }
    };
    int fails = 0;
    while (m_running) {
        if (runScrcpyOnce()) break;
        adbLogLocal(QStringLiteral("会话失败，重试（第 %1 次）").arg(++fails));
        // 分段睡眠：stop() 时 100ms 内响应，确保线程先于对象析构退出
        for (int i = 0; i < 15 && m_running; ++i) QThread::msleep(100);
    }
}

bool AndroidStream::runScrcpyOnce() {
    auto adbLog = [](const QString& msg) {
        QFile dbg(QCoreApplication::applicationDirPath() + "/debug.log");
        if (dbg.open(QIODevice::Append)) { dbg.write(("SCPY: " + msg + "\n").toUtf8()); dbg.close(); }
    };

    // 解码器：scrcpy 输出 Annex-B H264
    VideoDecoder dec;
    dec.open();
    connect(&dec, &VideoDecoder::frameDecoded, this, [this](const QImage& img){
        if (img.isNull()) return;
        m_haveFrame = true;
        emit frameReady(img);
    }, Qt::DirectConnection);

    // 1. 推送 server jar（独立文件名：同路径反复运行可能触发 dalvik-cache 损坏而 Aborted）
    const QString jar = DeviceManager::scrcpyDir() + QStringLiteral("/scrcpy-server");
    if (!QFileInfo::exists(jar)) {
        emit errorOccurred(QStringLiteral("缺少 scrcpy-server，视频流不可用"));
        return false;
    }
    // 唯一文件名：设备 dalvik-cache 按路径缓存，同路径第二次运行会 Aborted
    const QString remoteJar = QStringLiteral("/data/local/tmp/omnicast_%1_%2.jar")
                                  .arg(QCoreApplication::applicationPid())
                                  .arg(QDateTime::currentMSecsSinceEpoch());
    adbLog(QStringLiteral("会话开始 serial=%1 wireless=%2").arg(m_serial).arg(m_wireless));
    {
        QProcess p;
        silenceConsole(&p);
        p.start(DeviceManager::adbPath(), {"-s", m_serial, "push", jar, remoteJar});
        QElapsedTimer pushT; pushT.start();
        while (!p.waitForFinished(200)) {
            if (!m_running || pushT.elapsed() > 15000) { p.kill(); p.waitForFinished(1000); break; }
        }
        const QString out = QString::fromUtf8(p.readAllStandardOutput())
                          + QString::fromUtf8(p.readAllStandardError());
        adbLog(QStringLiteral("push exit=%1 out=%2").arg(p.exitCode()).arg(out.trimmed()));
        if (p.exitCode() != 0 || !out.contains(QStringLiteral("pushed"))) {
            emit errorOccurred(QStringLiteral("推送 scrcpy server 失败"));
            return false;
        }
    }

    // 2. scid/端口/转发（按 serial 哈希，多窗口互不冲突）。
    // 注意：server 按 16 进制解析 scid，且必须 ≤ 0x7FFFFFFF（int 上限），否则启动即 Aborted
    const quint32 scid = quint32(qHash(m_serial) % 0x7FFFFFFFu);
    const QString scidHex = QStringLiteral("%1").arg(scid, 8, 16, QLatin1Char('0'));
    const QString sockName = QStringLiteral("scrcpy_%1").arg(scidHex);
    const int port = 32000 + int(qHash(m_serial) % 2000);
    {
        QProcess p;
        silenceConsole(&p);
        p.start(DeviceManager::adbPath(), {"-s", m_serial, "forward", QStringLiteral("tcp:%1").arg(port),
                                           QStringLiteral("localabstract:%1").arg(sockName)});
        p.waitForFinished(5000);
    }

    // 3. 启动 server（长驻进程，退出时 kill）。USB 高画质，无线低码率
    const QString quality = m_wireless
        ? QStringLiteral("video_bit_rate=4000000 max_fps=60")   // 无线：带宽跑 7fps@150k 有富余，放开到 USB 同级
        : QStringLiteral("video_bit_rate=8000000 max_fps=60");
    QProcess srv;
    silenceConsole(&srv);
    QStringList srvArgs{"-s", m_serial, "shell",
        QStringLiteral("CLASSPATH=%1 app_process /system/bin com.genymobile.scrcpy.Server 4.1 "
                       "log_level=error tunnel_forward=true scid=%2 audio=false video=true "
                       "video_codec=h264 %3").arg(remoteJar).arg(scidHex).arg(quality)};
    srv.start(DeviceManager::adbPath(), srvArgs);
    {
        QElapsedTimer stT; stT.start();
        while (srv.state() == QProcess::Starting && m_running && stT.elapsed() < 5000)
            srv.waitForStarted(200);
        if (!m_running || srv.state() == QProcess::NotRunning) {
            emit errorOccurred(QStringLiteral("启动 scrcpy server 失败"));
            return false;
        }
    }
    // 等设备侧 socket 出现（server 启动失败/Aborted 时不会出现），并记录 server 输出
    {
        QProcess p;
        silenceConsole(&p);
        bool found = false;
        for (int i = 0; i < 30 && m_running; ++i) {
            p.start(DeviceManager::adbPath(), {"-s", m_serial, "shell",
                       QStringLiteral("cat /proc/net/unix | grep %1 || true").arg(sockName)});
            p.waitForFinished(1000);
            if (QString::fromUtf8(p.readAllStandardOutput()).contains(sockName)) { found = true; break; }
            const QString err = QString::fromUtf8(srv.readAllStandardError());
            if (!err.isEmpty()) adbLog(QStringLiteral("server stderr: %1").arg(err.trimmed()));
        }
        adbLog(QStringLiteral("server socket %1 (scid=%2 sock=%3)")
                   .arg(found ? QStringLiteral("OK") : QStringLiteral("NOT-FOUND"))
                   .arg(scid).arg(sockName));
        if (!found) {
            emit errorOccurred(QStringLiteral("scrcpy server 启动失败（详见日志）"));
            srv.kill();
            return false;
        }
    }

    // 4. 双连接（video + control），server 才开始采集
    QTcpSocket video, control;
    auto connectSock = [&](QTcpSocket* s)->bool {
        s->connectToHost(QStringLiteral("127.0.0.1"), quint16(port));
        QElapsedTimer cT; cT.start();
        while (s->state() != QTcpSocket::ConnectedState && m_running && cT.elapsed() < 5000)
            s->waitForConnected(200);
        return s->state() == QTcpSocket::ConnectedState;
    };
    if (!connectSock(&video) || !connectSock(&control)) {
        adbLog(QStringLiteral("连接失败 port=%1 video=%2 control=%3 srvAlive=%4")
                   .arg(port).arg(video.state()).arg(control.state()).arg(srv.state()));
        emit errorOccurred(QStringLiteral("连接 scrcpy server 失败（端口 %1）").arg(port));
        srv.kill();
        return false;
    }
    video.setSocketOption(QAbstractSocket::ReceiveBufferSizeSocketOption, 1 << 20);

    auto readExact = [&](QTcpSocket* s, int n)->QByteArray {
        QByteArray out;
        QElapsedTimer t; t.start();
        while (out.size() < n && m_running && s->state() == QTcpSocket::ConnectedState) {
            out += s->read(n - out.size());
            if (out.size() < n && !s->waitForReadyRead(200) && t.elapsed() > 30000) break;
        }
        return out;
    };

    // 5. 头部：1B dummy + 64B 设备名 + 4B codec + 4B 保留(0x80000000) + 4B 宽 + 4B 高 = 81B
    const QByteArray head = readExact(&video, 81);
    if (head.size() < 81) {
        adbLog(QStringLiteral("视频头不足 head=%1").arg(head.size()));
        emit errorOccurred(QStringLiteral("scrcpy 视频头读取失败"));
        srv.kill();
        return false;
    }
    adbLog(QStringLiteral("分辨率 %1x%2")
               .arg(qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(head.constData()) + 73))
               .arg(qFromBigEndian<quint32>(reinterpret_cast<const uchar*>(head.constData()) + 77)));

    // 6. 帧循环：8B pts + 4B len + 数据 → 解码
    qint64 frames = 0;
    QElapsedTimer fpsLog; fpsLog.start();
    while (m_running && srv.state() == QProcess::Running) {
        QByteArray hdr = readExact(&video, 12);
        if (hdr.size() < 12) {
            adbLog(QStringLiteral("帧头中断 srv=%1").arg(srv.state()));
            if (m_running) emit errorOccurred(QStringLiteral("scrcpy 视频流中断"));
            break;
        }
        const quint32 len = qFromBigEndian<quint32>(
            reinterpret_cast<const uchar*>(hdr.constData()) + 8);
        if (len == 0 || len > (100u << 20)) {   // 异常帧长：流错位保护
            adbLog(QStringLiteral("异常帧长 %1，停止会话").arg(len));
            break;
        }
        QByteArray payload = readExact(&video, int(len));
        if (payload.size() < int(len)) { adbLog(QStringLiteral("帧数据不足 %1/%2").arg(payload.size()).arg(len)); break; }
        ++frames;
        if (fpsLog.elapsed() > 5000) {
            adbLog(QStringLiteral("帧率 %1 fps（%2 帧）").arg(frames / 5.0, 0, 'f', 1).arg(frames));
            frames = 0; fpsLog.restart();
        }
        dec.feed(payload);
    }

    // 7. 清理：worker 内只做瞬时操作（kill + 关 socket），
    // forward 移除/rm jar 等慢命令放独立线程——stop() 只等线程 2 秒，
    // 收尾若超过 2 秒对象就会被析构，worker 触碰野指针导致闪退
    video.close(); control.close();
    srv.kill();
    srv.waitForFinished(1000);
    const QString serial = m_serial;
    const int cleanupPort = port;
    std::thread([serial, cleanupPort]{
        QProcess p;
        silenceConsole(&p);
        p.start(DeviceManager::adbPath(), {"-s", serial, "forward", "--remove",
                                           QStringLiteral("tcp:%1").arg(cleanupPort)});
        p.waitForFinished(3000);
        p.start(DeviceManager::adbPath(), {"-s", serial, "shell",
                    QStringLiteral("for f in /data/local/tmp/omnicast_*.jar; do rm -f $f; done")});
        p.waitForFinished(3000);
    }).detach();
    adbLog(QStringLiteral("会话结束"));
    return true;
}

void AndroidStream::run() {
    VideoDecoder dec;
    dec.open();
    // screenrecord 会话方向固定为起始方向；按 (当前-起始) 旋转差对齐到实际显示方向
    connect(&dec, &VideoDecoder::frameDecoded, this, [this](const QImage& img){
        m_frameOri = (img.width() > img.height()) ? 1 : 0;
        m_haveFrame = true;
        const int delta = (m_curOri.load() - m_startOri.load() + 4) % 4;
        QImage out = img;
        if (delta) out = img.transformed(QTransform().rotate(-delta * 90));
        static QSize lastImg; static int lastDelta = -1;
        if (img.size() != lastImg || delta != lastDelta) {
            lastImg = img.size(); lastDelta = delta;
            QFile dbg(QCoreApplication::applicationDirPath() + "/debug.log");
            if (dbg.open(QIODevice::Append)) {
                dbg.write(QString("AS: img=%1x%2 start=%3 cur=%4 delta=%5 out=%6x%7\n")
                    .arg(img.width()).arg(img.height()).arg(m_startOri.load())
                    .arg(m_curOri.load()).arg(delta).arg(out.width()).arg(out.height()).toUtf8());
                dbg.close();
            }
        }
        emit frameReady(out);
    }, Qt::DirectConnection);

    auto readOri = [this]{
        const QString out = DeviceManager::runAdb(QString("-s %1 shell dumpsys display").arg(m_serial));
        static const QRegularExpression re(QStringLiteral("mCurrentOrientation=(\\d)"));
        const auto m = re.match(out);
        if (m.hasMatch()) m_curOri = m.captured(1).toInt();
    };
    QElapsedTimer oriClock; oriClock.start();

    while (m_running) {
        readOri();
        m_startOri = m_curOri.load();
        QProcess p;
        silenceConsole(&p);
        trackProcess(&p);
        QStringList args{"-s", m_serial, "exec-out", "screenrecord", "--output-format=h264",
                         "--time-limit=180"};
        if (m_wireless) args << "--bit-rate" << "4000000";   // 无线降码率，避免 Wi-Fi 卡顿
        args << "-";
        p.start(DeviceManager::adbPath(), args);

        while (m_running && p.state() != QProcess::NotRunning) {
            if (oriClock.elapsed() > 800) { oriClock.restart(); readOri(); }
            // 方向变化：结束当前会话，外层循环按新方向重启编码（避免旋转角度换算歧义）
            if (m_curOri.load() != m_startOri.load()) break;
            if (p.waitForReadyRead(200)) {
                const QByteArray d = p.readAllStandardOutput();
                if (!d.isEmpty()) dec.feed(d);
            }
        }
        p.waitForFinished(1000);
        untrackProcess(&p);
    }
}

void AndroidStream::stop() {
    m_running = false;
    killActiveProcess();   // 打断阻塞中的 screenrecord/adb
    if (m_thread) {
        if (m_thread->wait(300)) {
            delete m_thread;
        } else {
            connect(m_thread, &QThread::finished, m_thread, &QThread::deleteLater);
        }
        m_thread = nullptr;
    }
}