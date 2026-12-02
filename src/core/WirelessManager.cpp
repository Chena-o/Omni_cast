#include "WirelessManager.h"
#include "DeviceManager.h"
#include "DeviceHub.h"
#include "ProcessUtil.h"

#include <QTimer>
#include <QSettings>
#include <QThread>
#include <QFile>
#include <QCoreApplication>

namespace {
void log(const QString& msg) {
    QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
    if (f.open(QIODevice::Append)) { f.write(("WLAN: " + msg + "\n").toUtf8()); f.close(); }
}

QStringList currentTargets() {
    QStringList list;
    const QString out = DeviceManager::runHdc(QStringLiteral("list targets"));
    for (const QString& raw : out.split('\n', Qt::SkipEmptyParts)) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || s.startsWith('[') || s.contains(QStringLiteral("Empty"))) continue;
        list.append(s);
    }
    return list;
}
}  // namespace

WirelessManager* WirelessManager::instance() {
    static WirelessManager mgr;
    return &mgr;
}

WirelessManager::WirelessManager(QObject* parent) : QObject(parent) {
    load();
    m_timer = new QTimer(this);
    m_timer->setInterval(5000);
    connect(m_timer, &QTimer::timeout, this, &WirelessManager::reconnectTick);
    m_timer->start();
}

void WirelessManager::load() {
    QSettings s;
    m_targets = s.value(QStringLiteral("wireless/targets")).toStringList();
    m_targets.removeDuplicates();
}

void WirelessManager::save() const {
    QSettings s;
    s.setValue(QStringLiteral("wireless/targets"), m_targets);
}

bool WirelessManager::isKnownWireless(const QString& serial) const {
    return m_targets.contains(serial.trimmed());
}

bool WirelessManager::inTargetList(const QString& ipPort) const {
    return m_targets.contains(ipPort.trimmed());
}

// 周期保活：无线目标不在线则尝试 tconn（退避：失败越多间隔越长）
void WirelessManager::reconnectTick() {
    if (m_targets.isEmpty() || m_switching) return;

    static int ticks = 0;
    ++ticks;
    if (m_failStreak > 0 && (ticks % qMin(m_failStreak + 1, 6)) != 0) return;

    const QStringList online = currentTargets();
    bool anyConnected = false;
    for (const QString& target : m_targets) {
        if (online.contains(target)) continue;
        log(QStringLiteral("重连 %1").arg(target));
        if (DeviceManager::connectHarmonyTcp(target)) {
            anyConnected = true;
            m_failStreak = 0;
            log(QStringLiteral("重连成功 %1").arg(target));
        } else {
            ++m_failStreak;
            log(QStringLiteral("重连失败 %1（连续 %2 次）").arg(target).arg(m_failStreak));
        }
    }
    if (anyConnected) DeviceHub::instance()->refresh();
}

QString WirelessManager::switchToWireless(const QString& usbSerial, int port) {
    if (m_switching) return QString();
    m_switching = true;
    emit switchingChanged(true);
    log(QStringLiteral("切换到无线：%1 port=%2").arg(usbSerial).arg(port));

    auto finish = [this](const QString& result) {
        m_switching = false;
        emit switchingChanged(false);
        return result;
    };

    const QString ip = DeviceManager::harmonyIp(usbSerial);
    if (ip.isEmpty()) {
        emit logMessage(QStringLiteral("读取设备 IP 失败，请确认手机已连接 Wi-Fi"));
        return finish(QString());
    }

    if (!DeviceManager::enableHarmonyTcp(usbSerial, port)) {
        emit logMessage(QStringLiteral("开启 TCP 监听失败（hdc tmode port）"));
        return finish(QString());
    }

    // tmode 会让设备侧 hdcd 重启，USB 目标短暂消失
    const QString target = QStringLiteral("%1:%2").arg(ip).arg(port);
    for (int i = 0; i < 6; ++i) {
        QThread::msleep(1200);
        if (DeviceManager::connectHarmonyTcp(target) && currentTargets().contains(target)) {
            if (!inTargetList(target)) {
                m_targets.append(target);
                save();
                emit targetsChanged();
            }
            m_failStreak = 0;
            log(QStringLiteral("无线已连接 %1").arg(target));
            DeviceHub::instance()->refresh();
            emit logMessage(QStringLiteral("已切换为无线连接：%1").arg(target));
            return finish(target);
        }
    }

    emit logMessage(QStringLiteral("无线连接超时：%1（请确认电脑与手机在同一网络）").arg(target));
    return finish(QString());
}

bool WirelessManager::connectManual(const QString& ipPort) {
    const QString target = ipPort.trimmed();
    if (!DeviceManager::isWirelessSerial(target)) {
        emit logMessage(QStringLiteral("格式应为 IP:端口，例如 192.168.1.10:5555"));
        return false;
    }
    if (!DeviceManager::connectHarmonyTcp(target) || !currentTargets().contains(target)) {
        emit logMessage(QStringLiteral("连接失败：%1").arg(target));
        return false;
    }
    if (!inTargetList(target)) {
        m_targets.append(target);
        save();
        emit targetsChanged();
    }
    m_failStreak = 0;
    DeviceHub::instance()->refresh();
    emit logMessage(QStringLiteral("已连接：%1").arg(target));
    return true;
}

void WirelessManager::forget(const QString& ipPort) {
    const QString target = ipPort.trimmed();
    DeviceManager::disconnectHarmonyTcp(target);
    m_targets.removeAll(target);
    save();
    emit targetsChanged();
    DeviceHub::instance()->refresh();
    log(QStringLiteral("已移除无线目标 %1").arg(target));
}