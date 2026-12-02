#pragma once

#include <QObject>
#include <QImage>
#include <QString>
#include <atomic>

class QThread;

// 安卓视频流：工作线程内 adb screenrecord 读 H.264 并解码，
// 仅把解码后的 QImage 抛回 GUI 线程，避免阻塞界面。
class AndroidStream : public QObject {
    Q_OBJECT
public:
    explicit AndroidStream(QObject* parent = nullptr);
    ~AndroidStream() override;

    bool start(const QString& serial, int maxDim = 1280, bool wireless = false);
    void stop();
    bool isRunning() const { return m_running; }

signals:
    void frameReady(const QImage& frame);
    void errorOccurred(const QString& msg);

private:
    void run();
    void runScrcpy();        // scrcpy server 模式：断线自动重试外层
    bool runScrcpyOnce();    // 单次会话；返回 false 表示失败可重试
    QString m_serial;
    int m_maxDim = 1280;
    bool m_wireless = false;
    std::atomic<bool> m_running {false};
    std::atomic<int> m_curOri {0};
    std::atomic<int> m_startOri {0};
    std::atomic<int> m_frameOri {0};
    std::atomic<bool> m_haveFrame {false};
    QThread* m_thread = nullptr;
};