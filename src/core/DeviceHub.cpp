#include "DeviceHub.h"
#include "WirelessManager.h"

#include <QTimer>
#include <QSet>

DeviceHub* DeviceHub::instance() {
    static DeviceHub hub;
    return &hub;
}

DeviceHub::DeviceHub(QObject* parent) : QObject(parent) {
    m_poll = new QTimer(this);
    connect(m_poll, &QTimer::timeout, this, &DeviceHub::refresh);
    m_poll->start(2000);
    refresh();
}

void DeviceHub::refresh() {
    QList<DeviceInfo> devs = m_mgr.listDevices();
    // 同一台设备 USB 与无线同时在线时，优先保留 USB，隐藏无线副本
    QSet<QString> usbSerials;
    for (const DeviceInfo& d : devs)
        if (!d.wireless) usbSerials.insert(d.serial);
    QList<DeviceInfo> filtered;
    for (const DeviceInfo& d : devs) {
        if (d.wireless && usbSerials.contains(WirelessManager::instance()->usbSerialFor(d.serial)))
            continue;
        filtered.append(d);
    }
    devs = filtered;
    bool diff = devs.size() != m_devices.size();
    if (!diff) {
        for (int i = 0; i < devs.size(); ++i)
            if (devs[i].serial != m_devices[i].serial || devs[i].type != m_devices[i].type) { diff = true; break; }
    }
    if (diff) { m_devices = devs; emit changed(); }
}

void DeviceHub::setActive(const QString& serial, bool on) {
    const bool had = m_active.contains(serial);
    if (on == had) return;
    if (on) m_active.insert(serial); else m_active.remove(serial);
    emit changed();
}