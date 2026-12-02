#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QMap>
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
    // 该无线目标对应的 USB 序列号（切换无线时记录），未记录返回空
    QString usbSerialFor(const QString& ipPort) const;

    // 立即重连所有离线无线目标（忽略退避），完成后刷新设备列表
    void reconnectNow();

    // 断开所有无线连接但不移除记录（下次启动自动重连）
    void disconnectAll();

    // 把当前 USB 连接的设备切换为无线，成功返回 ip:port，失败返回空
    QString switchToWireless(const QString& usbSerial, int port = 5555);
    // 手动连接（ip:port）：先尝试鸿蒙 hdc，再尝试安卓 adb
    bool connectManual(const QString& ipPort);
    void forget(const QString& ipPort);   // 断开并移除记录

signals:
    void switchingChanged(bool on);
    void logMessage(const QString& msg);
    void targetsChanged();
    void reconnectStatus(const QString& msg);   // 供设备列表页展示重连进度
    void wirelessConnected(const QString& ipPort);   // 无线连接建立（手动/切换），用于自动投屏

private:
    explicit WirelessManager(QObject* parent = nullptr);
    void reconnectTick(bool useBackoff = true);
    void load();
    void save() const;
    int indexOf(const QString& ipPort) const;
    bool connectTarget(const Target& t);
    bool isOnline(const Target& t, const QStringList& hdc, const QStringList& adb) const;

    QTimer* m_timer = nullptr;
    QList<Target> m_targets;
    QMap<QString, QString> m_usbMap;   // ip:port → 切换前的 USB 序列号（USB 优先去重用）
    bool m_switching = false;
    int m_failStreak = 0;   // 连续重连失败次数（用于退避）
    int m_ticks = 0;        // 重连节拍计数
};