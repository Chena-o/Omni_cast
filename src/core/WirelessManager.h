#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QTimer;

// 鸿蒙无线投屏管理：把 USB 设备切换为 TCP 连接、记住无线目标、断线自动重连。
// 连接后设备以 ip:port 出现在 hdc list targets 中，后续所有 hdc 命令无需改动。
class WirelessManager : public QObject {
    Q_OBJECT
public:
    static WirelessManager* instance();

    QStringList savedTargets() const { return m_targets; }
    bool isKnownWireless(const QString& serial) const;   // 是否已记录在案的无线目标
    bool isSwitching() const { return m_switching; }

    // 把当前 USB 连接的鸿蒙设备切换为无线，成功返回 ip:port，失败返回空
    QString switchToWireless(const QString& usbSerial, int port = 5555);
    // 手动连接（ip:port）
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
    bool inTargetList(const QString& ipPort) const;

    QTimer* m_timer = nullptr;
    QStringList m_targets;
    bool m_switching = false;
    int m_failStreak = 0;   // 连续重连失败次数（用于退避）
};