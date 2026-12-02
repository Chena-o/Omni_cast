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

ImageStream::ImageStream(QObject* parent) : QObject(parent) {}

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
    const bool ok = p.waitForFinished(8000);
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
    const qint64 pid = QCoreApplication::applicationPid();
    for (int i = 0; i < 2; ++i) {
        m_localPath[i] = QDir::toNativeSeparators(
            tmp + QStringLiteral("/omnicast_f%1_%2.jpeg").arg(i).arg(pid));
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
    killActiveProcess();   // 打断正在阻塞的 hdc/adb 命令
    {
        QMutexLocker l(&m_mutex);
        m_cond.wakeAll();
    }
    auto stopThread = [](QThread*& t) {
        if (!t) return;
        if (t->wait(300)) {
            delete t;
        } else {
            // 线程还在收尾，不要阻塞 GUI，结束后自清理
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
        p.waitForFinished(5000);
        untrackProcess(&p);
        const QByteArray png = p.readAllStandardOutput();
        if (png.isEmpty()) return false;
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