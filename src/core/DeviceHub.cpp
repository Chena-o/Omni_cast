#include "DeviceHub.h"

#include <QTimer>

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
    const QList<DeviceInfo> devs = m_mgr.listDevices();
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