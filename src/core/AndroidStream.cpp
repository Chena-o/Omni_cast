#include "AndroidStream.h"
#include "DeviceManager.h"
#include "ProcessUtil.h"
#include "VideoDecoder.h"

#include <QProcess>
#include <QThread>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QTransform>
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
    m_thread = QThread::create([this]{ run(); });
    m_thread->start();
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