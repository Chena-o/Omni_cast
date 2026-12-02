#pragma once

#include <QObject>
#include <QImage>
#include <QString>
#include <QMutex>
#include <QWaitCondition>
#include <atomic>
#include "DeviceManager.h"

class QThread;

// 图片流兜底：鸿蒙用 snapshot_display，安卓用 adb screencap。
// 三段流水线，双槽状态机：截图线程 | 回传线程 | 解码线程 并行，
// 让「截图(N+1)」与「回传/解码(N)」重叠，帧率提升约 20~30%。
// 帧率上限由设备侧截图速度决定（约 2fps），点击/滑动控制不受影响。
class ImageStream : public QObject {
    Q_OBJECT
public:
    explicit ImageStream(QObject* parent = nullptr);
    ~ImageStream() override;

    bool start(const QString& serial, DeviceType type = DeviceType::Harmony);
    void stop();
    bool isRunning() const;

signals:
    void frameReady(const QImage& frame);
    void errorOccurred(const QString& message);

private:
    // 槽状态机：Free → Capturing → Captured → Transferring → Ready → Decoding → Free
    // 安卓跳过远程阶段：Free → Capturing → Ready → Decoding → Free
    enum SlotState { Free, Capturing, Captured, Transferring, Ready, Decoding };

    void runCapture();    // 设备侧截图 → 槽
    void runTransfer();   // 远程文件 → 本地槽（file recv）
    void runDecode();     // 本地文件 → QImage → 渲染
    bool captureTo(int slot);
    int slotInState(SlotState s, int prefer = -1) const;
    QString execHdc(const QString& args, int* exitCode = nullptr);

    QString m_serial;
    DeviceType m_type = DeviceType::Harmony;
    int m_seq = 0;   // 实例序号：临时文件名隔离，多窗口互不覆盖
    QString m_remotePath[2];
    QString m_localPath[2];
    std::atomic<bool> m_running {false};
    QThread* m_captureThread = nullptr;
    QThread* m_transferThread = nullptr;
    QThread* m_decodeThread = nullptr;

    mutable QMutex m_mutex;
    QWaitCondition m_cond;
    SlotState m_state[2] = {Free, Free};
    int m_nextSlot = 0;   // 截图交替使用槽，减少与回传抢同一槽
};