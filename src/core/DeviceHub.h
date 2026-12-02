#pragma once

#include <QObject>
#include <QList>
#include <QSet>
#include <QString>
#include "DeviceManager.h"

class QTimer;

// 共享设备中心：统一枚举设备 + 维护投屏状态，供管理器/各投屏窗同步
class DeviceHub : public QObject {
    Q_OBJECT
public:
    static DeviceHub* instance();

    QList<DeviceInfo> devices() const { return m_devices; }
    bool isActive(const QString& serial) const { return m_active.contains(serial); }
    void setActive(const QString& serial, bool on);
    void refresh();  // 立即重新枚举设备

signals:
    void changed();

private:
    explicit DeviceHub(QObject* parent = nullptr);

    DeviceManager m_mgr;
    QTimer* m_poll = nullptr;
    QList<DeviceInfo> m_devices;
    QSet<QString> m_active;
};