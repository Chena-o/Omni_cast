#include "WirelessManager.h"
#include "DeviceManager.h"
#include "DeviceHub.h"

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
}  // namespace

WirelessManager* WirelessManager::instance() {
    static WirelessManager mgr;
    return &mgr;
}

WirelessManager::WirelessManager(QObject* parent) : QObject(parent) {
    load();
    m_timer = new QTimer(this);
    m_timer->setInterval(5000);
    connect(m_timer, &QTimer::timeout, this, [this]{ reconnectTick(true); });
    m_timer->start();
}

void WirelessManager::load() {
    QSettings s;
    const QStringList raw = s.value(QStringLiteral("wireless/targets")).toStringList();
    m_targets.clear();
    for (const QString& entry : raw) {
        const int sep = entry.indexOf('|');
        Target t;
        if (sep == 1) {   // "H|ip:port" / "A|ip:port"
            t.type = (entry.at(0) == QLatin1Char('A')) ? DeviceType::Android : DeviceType::Harmony;
            t.ipPort = entry.mid(2);
        } else {          // 旧版：纯 ip:port，视为鸿蒙
            t.type = DeviceType::Harmony;
            t.ipPort = entry;
        }
        if (!t.ipPort.isEmpty()) m_targets.append(t);
    }
    m_usbMap.clear();
    const QStringList map = s.value(QStringLiteral("wireless/usbMap")).toStringList();
    for (const QString& entry : map) {
        const int sep = entry.indexOf('|');
        if (sep > 0) m_usbMap.insert(entry.left(sep), entry.mid(sep + 1));
    }
}

void WirelessManager::save() const {
    QStringList raw;
    for (const Target& t : m_targets) raw.append(t.key());
    QStringList map;
    for (auto it = m_usbMap.constBegin(); it != m_usbMap.constEnd(); ++it)
        map.append(it.key() + QLatin1Char('|') + it.value());
    QSettings s;
    s.setValue(QStringLiteral("wireless/targets"), raw);
    s.setValue(QStringLiteral("wireless/usbMap"), map);
}

QString WirelessManager::usbSerialFor(const QString& ipPort) const {
    return m_usbMap.value(ipPort.trimmed());
}

void WirelessManager::reconnectNow() {
    m_failStreak = 0;
    reconnectTick(false);
}

void WirelessManager::disconnectAll() {
    for (const Target& t : m_targets) {
        if (t.type == DeviceType::Android) DeviceManager::disconnectAndroidTcp(t.ipPort);
        else DeviceManager::disconnectHarmonyTcp(t.ipPort);
        log(QStringLiteral("退出应用断开无线 %1").arg(t.ipPort));
    }
    m_failStreak = 0;
}

QStringList WirelessManager::savedIpPorts() const {
    QStringList list;
    for (const Target& t : m_targets) list.append(t.ipPort);
    return list;
}

bool WirelessManager::isKnownWireless(const QString& serial) const {
    return indexOf(serial.trimmed()) >= 0;
}

int WirelessManager::indexOf(const QString& ipPort) const {
    for (int i = 0; i < m_targets.size(); ++i) {
        if (m_targets[i].ipPort == ipPort) return i;
    }
    return -1;
}

bool WirelessManager::isOnline(const Target& t, const QStringList& hdc, const QStringList& adb) const {
    return (t.type == DeviceType::Android ? adb : hdc).contains(t.ipPort);
}

bool WirelessManager::connectTarget(const Target& t) {
    return t.type == DeviceType::Android ? DeviceManager::connectAndroidTcp(t.ipPort)
                                         : DeviceManager::connectHarmonyTcp(t.ipPort);
}

// 周期保活：无线目标不在线则尝试重连（退避：失败越多间隔越长）
void WirelessManager::reconnectTick(bool useBackoff) {
    if (m_targets.isEmpty() || m_switching) return;

    ++m_ticks;
    if (useBackoff && m_failStreak > 0 && (m_ticks % qMin(m_failStreak + 1, 6)) != 0) return;

    const QStringList hdc = DeviceManager::listHdcTargets();
    const QStringList adb = DeviceManager::listAdbTargets();
    bool anyConnected = false, anyAttempt = false;
    for (const Target& t : m_targets) {
        if (isOnline(t, hdc, adb)) continue;
        anyAttempt = true;
        emit reconnectStatus(QStringLiteral("无线重连中：%1 …").arg(t.ipPort));
        log(QStringLiteral("重连 %1 (%2)").arg(t.ipPort,
            t.type == DeviceType::Android ? QStringLiteral("adb") : QStringLiteral("hdc")));
        if (connectTarget(t)) {
            anyConnected = true;
            m_failStreak = 0;
            log(QStringLiteral("重连成功 %1").arg(t.ipPort));
            emit reconnectStatus(QStringLiteral("无线重连成功：%1").arg(t.ipPort));
        } else {
            ++m_failStreak;
            log(QStringLiteral("重连失败 %1（连续 %2 次）").arg(t.ipPort).arg(m_failStreak));
            emit reconnectStatus(QStringLiteral("无线重连失败：%1（将在后台自动重试）").arg(t.ipPort));
        }
    }
    if (!anyAttempt) emit reconnectStatus(QStringLiteral("无线连接正常"));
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

    // 判定设备类型（来自当前设备列表）
    DeviceType type = DeviceType::Harmony;
    for (const DeviceInfo& d : DeviceHub::instance()->devices()) {
        if (d.serial == usbSerial) { type = d.type; break; }
    }
    const bool isAndroid = (type == DeviceType::Android);

    const QString ip = isAndroid ? DeviceManager::androidIp(usbSerial)
                                 : DeviceManager::harmonyIp(usbSerial);
    if (ip.isEmpty()) {
        emit logMessage(QStringLiteral("读取设备 IP 失败，请确认手机已连接 Wi-Fi"));
        return finish(QString());
    }

    const bool enabled = isAndroid ? DeviceManager::enableAndroidTcp(usbSerial, port)
                                   : DeviceManager::enableHarmonyTcp(usbSerial, port);
    if (!enabled) {
        emit logMessage(isAndroid ? QStringLiteral("开启 TCP 监听失败（adb tcpip）")
                                  : QStringLiteral("开启 TCP 监听失败（hdc tmode port）"));
        return finish(QString());
    }

    const QString target = QStringLiteral("%1:%2").arg(ip).arg(port);
    const int retries = isAndroid ? 4 : 6;
    const int waitMs = isAndroid ? 800 : 1200;
    for (int i = 0; i < retries; ++i) {
        QThread::msleep(waitMs);
        const bool ok = isAndroid ? DeviceManager::connectAndroidTcp(target)
                                  : DeviceManager::connectHarmonyTcp(target);
        if (ok && (isAndroid ? DeviceManager::listAdbTargets() : DeviceManager::listHdcTargets())
                     .contains(target)) {
            const int idx = indexOf(target);
            if (idx < 0) {
                Target t;
                t.type = type;
                t.ipPort = target;
                m_targets.append(t);
                save();
                emit targetsChanged();
            } else {
                m_targets[idx].type = type;   // 同 IP 端口类型修正
                save();
            }
            m_usbMap.insert(target, usbSerial);   // 记录 USB↔无线对应（USB 优先去重）
            save();
            m_failStreak = 0;
            log(QStringLiteral("无线已连接 %1").arg(target));
            DeviceHub::instance()->refresh();
            emit wirelessConnected(target);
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
    // 先鸿蒙后安卓
    const DeviceType types[2] = {DeviceType::Harmony, DeviceType::Android};
    for (DeviceType type : types) {
        const bool ok = (type == DeviceType::Android) ? DeviceManager::connectAndroidTcp(target)
                                                      : DeviceManager::connectHarmonyTcp(target);
        const QStringList online = (type == DeviceType::Android) ? DeviceManager::listAdbTargets()
                                                                 : DeviceManager::listHdcTargets();
        if (ok && online.contains(target)) {
            Target t;
            t.type = type;
            t.ipPort = target;
            const int idx = indexOf(target);
            if (idx < 0) m_targets.append(t);
            else m_targets[idx].type = type;
            save();
            emit targetsChanged();
            m_failStreak = 0;
            DeviceHub::instance()->refresh();
            emit wirelessConnected(target);
            emit logMessage(QStringLiteral("已连接：%1").arg(target));
            return true;
        }
    }
    emit logMessage(QStringLiteral("连接失败：%1").arg(target));
    return false;
}

void WirelessManager::forget(const QString& ipPort) {
    const QString target = ipPort.trimmed();
    const int idx = indexOf(target);
    const DeviceType type = (idx >= 0) ? m_targets[idx].type : DeviceType::Harmony;
    if (type == DeviceType::Android) DeviceManager::disconnectAndroidTcp(target);
    else DeviceManager::disconnectHarmonyTcp(target);
    if (idx >= 0) m_targets.removeAt(idx);
    save();
    emit targetsChanged();
    DeviceHub::instance()->refresh();
    log(QStringLiteral("已移除无线目标 %1").arg(target));
}