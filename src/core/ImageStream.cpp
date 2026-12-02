#include "ImageStream.h"
#include "ProcessUtil.h"

#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <thread>

namespace {
void log(const QString& msg) {
    QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
    if (f.open(QIODevice::Append)) { f.write(("IMG: " + msg + "\n").toUtf8()); f.close(); }
}
}  // namespace

namespace { int s_streamSeq = 0; }

ImageStream::ImageStream(QObject* parent) : QObject(parent) {
    m_seq = ++s_streamSeq;
}

ImageStream::~ImageStream() {
    stop();
}

bool ImageStream::isRunning() const {
    return m_running;
}

QString ImageStream::execHdc(const QString& args, int* exitCode) {
    QProcess p;
    silenceConsole(&p);
    trackProcess(&p);
    p.start("hdc", QProcess::splitCommand(args));
    // 分段等待：stop() 时能在 200ms 内从本线程 kill 并退出，避免线程悬挂
    QElapsedTimer timer;
    timer.start();
    bool ok = false;
    while (!p.waitForFinished(200)) {
        if (!m_running || timer.elapsed() > 8000) {
            p.kill();
            p.waitForFinished(1000);
            break;
        }
    }
    ok = (p.state() == QProcess::NotRunning) && p.exitStatus() == QProcess::NormalExit;
    untrackProcess(&p);
    if (exitCode) {
        *exitCode = p.exitCode();
    }
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    const QString err = QString::fromUtf8(p.readAllStandardError());
    if (!ok) {
        log(QStringLiteral("hdc 超时: %1").arg(args));
    }
    return out + err;
}

bool ImageStream::start(const QString& serial, DeviceType type) {
    if (m_running) {
        stop();
    }
    m_serial = serial;
    m_type = type;

    const QString tmp = QDir::tempPath();
    for (int i = 0; i < 2; ++i) {
        m_localPath[i] = QDir::toNativeSeparators(
            tmp + QStringLiteral("/omnicast_%1_f%2.jpeg").arg(m_seq).arg(i));
        m_remotePath[i] = QStringLiteral("/data/local/tmp/omnicast_%1.jpeg").arg(i);
        m_state[i] = Free;
    }
    m_nextSlot = 0;

    if (m_type == DeviceType::Harmony) {
        execHdc(QString("-t %1 shell power-shell wakeup").arg(serial));
    }

    m_running = true;
    m_captureThread = QThread::create([this]() { runCapture(); });
    m_transferThread = QThread::create([this]() { runTransfer(); });
    m_decodeThread = QThread::create([this]() { runDecode(); });
    m_captureThread->start();
    m_transferThread->start();
    m_decodeThread->start();
    log(QStringLiteral("图片流已启动(三段流水线) serial=%1 type=%2").arg(serial).arg((int)m_type));
    return true;
}

void ImageStream::stop() {
    m_running = false;
    // 截图/回传工作线程各自分段等待 m_running，自行 kill 自己的子进程；
    // 不用全局 killActiveProcess（会误杀其他窗口的 adb/hdc 进程）
    {
        QMutexLocker l(&m_mutex);
        m_cond.wakeAll();
    }
    auto stopThread = [](QThread*& t) {
        if (!t) return;
        // 工作进程已可被 200ms 内打断，短暂等待；仍未结束则交由自清理
        if (t->wait(2000)) {
            delete t;
        } else {
            connect(t, &QThread::finished, t, &QThread::deleteLater);
        }
        t = nullptr;
    };
    stopThread(m_captureThread);
    stopThread(m_transferThread);
    stopThread(m_decodeThread);
    for (QString& p : m_localPath) {
        if (!p.isEmpty()) QFile::remove(p);
    }
}

int ImageStream::slotInState(SlotState s, int prefer) const {
    if (prefer >= 0 && m_state[prefer] == s) return prefer;
    for (int i = 0; i < 2; ++i) {
        if (i != prefer && m_state[i] == s) return i;
    }
    return -1;
}

// 第一段：设备侧截图（鸿蒙写远程文件；安卓 screencap 直接写本地）
bool ImageStream::captureTo(int slot) {
    if (m_type == DeviceType::Android) {
        QProcess p;
        silenceConsole(&p);
        trackProcess(&p);
        p.start(DeviceManager::adbPath(), {"-s", m_serial, "exec-out", "screencap", "-p"});
        QElapsedTimer capTimer;
        capTimer.start();
        // 边跑边读：exec-out 输出的 PNG 可达数 MB，超过管道缓冲后子进程会阻塞写入，
        // 若等进程结束再读会永久卡死（无线黑屏的根因）。
        // 无线链路可能极慢（实测 15~44s/张），超时放宽到 60s
        QByteArray png;
        while (p.state() != QProcess::NotRunning) {
            png += p.readAllStandardOutput();
            if (!m_running || capTimer.elapsed() > 60000) {
                log(QStringLiteral("screencap 超时/中止 serial=%1 elapsed=%2ms")
                        .arg(m_serial).arg(capTimer.elapsed()));
                p.kill();
                p.waitForFinished(1000);
                break;
            }
            p.waitForReadyRead(200);
        }
        png += p.readAllStandardOutput();
        untrackProcess(&p);
        if (png.isEmpty()) {
            log(QStringLiteral("screencap 无输出 serial=%1 err=%2 exit=%3")
                    .arg(m_serial, p.errorString()).arg(p.exitCode()));
            return false;
        }
        QFile f(m_localPath[slot]);
        if (!f.open(QIODevice::WriteOnly)) return false;
        f.write(png);
        f.close();
        return true;
    }

    const QString snapOut = execHdc(
        QString("-t %1 shell snapshot_display -f %2").arg(m_serial, m_remotePath[slot]));
    return snapOut.contains(QStringLiteral("success"));
}

void ImageStream::runCapture() {
    log(QStringLiteral("截图线程进入"));
    int failures = 0;
    while (m_running) {
        int slot = -1;
        {
            QMutexLocker l(&m_mutex);
            while (m_running) {
                slot = slotInState(Free, m_nextSlot);
                if (slot >= 0) break;
                m_cond.wait(&m_mutex, 50);
            }
            if (!m_running) break;
            m_state[slot] = Capturing;
            m_nextSlot = slot ^ 1;
        }

        const bool ok = captureTo(slot);

        {
            QMutexLocker l(&m_mutex);
            if (ok) {
                // 安卓数据已落到本地文件，直接进入待解码；鸿蒙等待回传
                m_state[slot] = (m_type == DeviceType::Android) ? Ready : Captured;
            } else {
                m_state[slot] = Free;
            }
            m_cond.wakeAll();
        }

        if (!m_running) break;
        if (!ok) {
            if (++failures >= 10) {
                emit errorOccurred(QStringLiteral("截图连续失败，图片流停止"));
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            continue;
        }
        failures = 0;
    }
    log(QStringLiteral("截图线程结束"));
}

// 第二段：回传到本地槽（与下一次截图并行）
void ImageStream::runTransfer() {
    int count = 0;
    while (true) {
        int slot = -1;
        {
            QMutexLocker l(&m_mutex);
            while (m_running && (slot = slotInState(Captured)) < 0) m_cond.wait(&m_mutex, 100);
            if (!m_running && slotInState(Captured) < 0) break;
            if (slot < 0) continue;
            m_state[slot] = Transferring;
        }

        QFile::remove(m_localPath[slot]);   // 防回传失败时残留旧帧
        execHdc(QString("-t %1 file recv %2 \"%3\"")
                    .arg(m_serial, m_remotePath[slot], m_localPath[slot]));
        const bool ok = QFileInfo(m_localPath[slot]).size() > 0;

        {
            QMutexLocker l(&m_mutex);
            m_state[slot] = ok ? Ready : Free;
            if (ok) ++count;
            m_cond.wakeAll();
        }
    }
    log(QStringLiteral("回传线程结束 recv=%1").arg(count));
}

// 第三段：解码并送渲染
void ImageStream::runDecode() {
    int frames = 0;
    QElapsedTimer fpsClock;
    fpsClock.start();
    while (true) {
        int slot = -1;
        {
            QMutexLocker l(&m_mutex);
            while (m_running && (slot = slotInState(Ready)) < 0) m_cond.wait(&m_mutex, 100);
            if (!m_running && slotInState(Ready) < 0) break;
            if (slot < 0) continue;
            m_state[slot] = Decoding;
        }

        const QImage img(m_localPath[slot]);

        {
            QMutexLocker l(&m_mutex);
            m_state[slot] = Free;
            m_cond.wakeAll();
        }

        if (!img.isNull()) {
            ++frames;
            if (frames == 1) {
                log(QStringLiteral("首帧 %1x%2").arg(img.width()).arg(img.height()));
            } else if (frames % 10 == 0) {
                const double fps = frames * 1000.0 / qMax<qint64>(1, fpsClock.elapsed());
                log(QStringLiteral("累计 %1 帧，平均 %2 fps").arg(frames).arg(fps, 0, 'f', 2));
            }
            emit frameReady(img);
        }
    }
    log(QStringLiteral("解码线程结束 frames=%1").arg(frames));
}