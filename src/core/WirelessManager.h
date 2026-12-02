#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include "DeviceManager.h"

class QTimer;

// 无线投屏管理（鸿蒙 hdc / 安卓 adb）：
// 把 USB 设备切换为 TCP 连接、记住无线目标、断线自动重连。
// 连接后设备以 ip:port 出现在设备列表，后续命令无需改动。
// 目标存储格式："H|ip:port"（鸿蒙）/ "A|ip:port"（安卓），兼容旧版纯 "ip:port"（视为鸿蒙）。
class WirelessManager : public QObject {
    Q_OBJECT
public:
    struct Target {
        DeviceType type = DeviceType::Harmony;
        QString ipPort;
        QString key() const { return (type == DeviceType::Android ? QStringLiteral("A|")
                                                                 : QStringLiteral("H|")) + ipPort; }
    };

    static WirelessManager* instance();

    QList<Target> savedTargets() const { return m_targets; }
    QStringList savedIpPorts() const;
    bool isKnownWireless(const QString& serial) const;
    bool isSwitching() const { return m_switching; }

    // 把当前 USB 连接的设备切换为无线，成功返回 ip:port，失败返回空
    QString switchToWireless(const QString& usbSerial, int port = 5555);
    // 手动连接（ip:port）：先尝试鸿蒙 hdc，再尝试安卓 adb
    bool connectManual(const QString& ipPort);
    void forget(const QString& ipPort);   // 断开并移除记录

signals:
    void switchingChanged(bool on);
    void logMessage(const QString& msg);
    void targetsChanged();

private:
    explicit WirelessManager(QObject* parent = nullptr);
    void reconnectTick();
    void load();
    void save() const;
    int indexOf(const QString& ipPort) const;
    bool connectTarget(const Target& t);
    bool isOnline(const Target& t, const QStringList& hdc, const QStringList& adb) const;

    QTimer* m_timer = nullptr;
    QList<Target> m_targets;
    bool m_switching = false;
    int m_failStreak = 0;   // 连续重连失败次数（用于退避）
};