#pragma once

#include <QObject>
#include <QString>
#include <QPoint>
#include "DeviceManager.h"

// 输入控制：鸿蒙用 uinput，安卓用 adb input。
// 窗口坐标 → 设备坐标换算由 ScreenWidget 完成。
class InputController : public QObject {
    Q_OBJECT
public:
    explicit InputController(QObject* parent = nullptr);

    void setSerial(const QString& serial);
    void setDeviceType(DeviceType t) { m_type = t; }
    void setDeviceSize(int width, int height);

    void tap(const QPoint& devicePoint);
    void swipe(const QPoint& from, const QPoint& to, int smoothTimeMs = 300);
    void longPress(const QPoint& devicePoint, int durationMs = 500);
    void key(int keyCode);
    void text(const QString& str);

    // 辅助键（双平台）
    void back();
    void home();
    void recents();
    void volumeUp();
    void volumeDown();
    void power();

private:
    QPoint clamp(const QPoint& devicePoint) const;
    void exec(const QString& shellArgs);          // 鸿蒙 hdc shell
    void execAdb(const QString& shellArgs);       // 安卓 adb shell
    void sendKey(int harmonyCode, int androidCode);

    QString m_serial;
    DeviceType m_type = DeviceType::Harmony;
    int m_width = 0;
    int m_height = 0;
};