#include "DeviceManager.h"
#include "ProcessUtil.h"

#include <QProcess>
#include <QRegularExpression>
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>

DeviceManager::DeviceManager(QObject* parent) : QObject(parent) {}

void DeviceManager::setHdcPath(const QString& path) { m_hdcPath = path; }
QString DeviceManager::hdcPath() const { return m_hdcPath; }

QString DeviceManager::scrcpyDir() {
#ifdef Q_OS_WIN
    // 优先随包目录 <appdir>/scrcpy，其次开发机固定路径
    const QString bundled = QCoreApplication::applicationDirPath() + QStringLiteral("/scrcpy");
    if (QFileInfo::exists(bundled + QStringLiteral("/scrcpy.exe"))) return bundled;
    const QString dev = QStringLiteral("D:/Tools/scrcpy-win64-v4.1");
    if (QFileInfo::exists(dev + QStringLiteral("/scrcpy.exe"))) return dev;
    return QString();
#else
    // macOS：<App>.app/Contents/Resources/（含 scrcpy-server、可选 adb/hdc）
    const QString res = QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources");
    if (QFileInfo::exists(res + QStringLiteral("/scrcpy-server"))) return res;
    return QStringLiteral(".");
#endif
}

QString DeviceManager::adbPath() {
#ifdef Q_OS_WIN
    const QString dir = scrcpyDir();
    if (!dir.isEmpty()) return dir + QStringLiteral("/adb.exe");
    return QStringLiteral("adb");
#else
    const QString dir = scrcpyDir();
    if (QFileInfo::exists(dir + QStringLiteral("/adb"))) return dir + QStringLiteral("/adb");
    return QStringLiteral("adb");   // macOS 从 PATH（brew android-platform-tools）
#endif
}

QString DeviceManager::scrcpyPath() {
#ifdef Q_OS_WIN
    const QString dir = scrcpyDir();
    if (!dir.isEmpty()) return dir + QStringLiteral("/scrcpy.exe");
    return QStringLiteral("scrcpy");
#else
    return QStringLiteral("scrcpy");   // macOS 不依赖桌面端 scrcpy
#endif
}

QString DeviceManager::runHdc(const QString& args, int* exitCode) {
    QProcess p;
    silenceConsole(&p);
    p.start("hdc", QProcess::splitCommand(args));
    p.waitForFinished(5000);
    if (exitCode) *exitCode = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput()) + QString::fromUtf8(p.readAllStandardError());
}

QString DeviceManager::runAdb(const QString& args, int* exitCode) {
    QProcess p;
    silenceConsole(&p);
    p.start(adbPath(), QProcess::splitCommand(args));
    p.waitForFinished(5000);
    if (exitCode) *exitCode = p.exitCode();
    return QString::fromUtf8(p.readAllStandardOutput()) + QString::fromUtf8(p.readAllStandardError());
}

QList<DeviceInfo> DeviceManager::listHarmony() {
    QList<DeviceInfo> result;
    int code = 0;
    const QString out = runHdc("list targets", &code);
    if (code != 0) return result;
    const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
    for (const QString& raw : lines) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || s.startsWith('[')) continue;
        DeviceInfo info;
        info.serial = s;
        info.type = DeviceType::Harmony;
        info.wireless = isWirelessSerial(s);
        result.append(info);
    }
    return result;
}

QList<DeviceInfo> DeviceManager::listAndroid() {
    QList<DeviceInfo> result;
    const QString out = runAdb("devices");
    const QStringList lines = out.split('\n', Qt::SkipEmptyParts);
    for (const QString& raw : lines) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || s.startsWith("List of")) continue;
        const QStringList parts = s.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (parts.size() >= 2 && parts[1] == "device") {
            DeviceInfo info;
            info.serial = parts[0];
            info.type = DeviceType::Android;
            info.wireless = isWirelessSerial(parts[0]);
            result.append(info);
        }
    }
    return result;
}

// ---------------- 鸿蒙无线（TCP）----------------
bool DeviceManager::isWirelessSerial(const QString& serial) {
    static const QRegularExpression re(QStringLiteral(R"(^\d{1,3}(\.\d{1,3}){3}:\d+$)"));
    return re.match(serial.trimmed()).hasMatch();
}

QString DeviceManager::harmonyIp(const QString& serial) {
    const QString out = runHdc(QString("-t %1 shell ifconfig wlan0").arg(serial));
    static const QRegularExpression re(QStringLiteral(R"(inet addr:(\d+\.\d+\.\d+\.\d+))"));
    const auto m = re.match(out);
    return m.hasMatch() ? m.captured(1) : QString();
}

bool DeviceManager::enableHarmonyTcp(const QString& serial, int port) {
    // tmode port 会让设备侧 hdcd 重启并监听 TCP，USB 目标随后消失
    const QString out = runHdc(QString("-t %1 tmode port %2").arg(serial).arg(port));
    return !out.contains(QStringLiteral("Fail"), Qt::CaseInsensitive)
        && !out.contains(QStringLiteral("error"), Qt::CaseInsensitive)
        && !out.contains(QStringLiteral("Unknown"), Qt::CaseInsensitive);
}

bool DeviceManager::connectHarmonyTcp(const QString& ipPort) {
    const QString out = runHdc(QString("tconn %1").arg(ipPort));
    return out.contains(QStringLiteral("OK"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("Connect"), Qt::CaseInsensitive);
}

void DeviceManager::disconnectHarmonyTcp(const QString& ipPort) {
    runHdc(QString("tconn %1 -remove").arg(ipPort));
}

// ---------------- 安卓无线（TCP）----------------
QString DeviceManager::androidIp(const QString& serial) {
    const QString route = runAdb(QString("-s %1 shell ip route").arg(serial));
    static const QRegularExpression reSrc(QStringLiteral(R"(src (\d+\.\d+\.\d+\.\d+))"));
    auto m = reSrc.match(route);
    if (m.hasMatch()) return m.captured(1);

    // 回退：ip -f inet addr show wlan0
    const QString addr = runAdb(QString("-s %1 shell ip -f inet addr show wlan0").arg(serial));
    static const QRegularExpression reInet(QStringLiteral(R"(inet (\d+\.\d+\.\d+\.\d+))"));
    m = reInet.match(addr);
    return m.hasMatch() ? m.captured(1) : QString();
}

bool DeviceManager::enableAndroidTcp(const QString& serial, int port) {
    const QString out = runAdb(QString("-s %1 tcpip %2").arg(serial).arg(port));
    return out.contains(QStringLiteral("restarting in TCP mode"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("TCP mode"), Qt::CaseInsensitive);
}

bool DeviceManager::connectAndroidTcp(const QString& ipPort) {
    const QString out = runAdb(QString("connect %1").arg(ipPort));
    return out.contains(QStringLiteral("connected to"), Qt::CaseInsensitive);
}

void DeviceManager::disconnectAndroidTcp(const QString& ipPort) {
    runAdb(QString("disconnect %1").arg(ipPort));
}

QStringList DeviceManager::listHdcTargets() {
    QStringList list;
    const QString out = runHdc(QStringLiteral("list targets"));
    for (const QString& raw : out.split('\n', Qt::SkipEmptyParts)) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || s.startsWith('[') || s.contains(QStringLiteral("Empty"))) continue;
        list.append(s);
    }
    return list;
}

QStringList DeviceManager::listAdbTargets() {
    QStringList list;
    const QString out = runAdb(QStringLiteral("devices"));
    for (const QString& raw : out.split('\n', Qt::SkipEmptyParts)) {
        const QString s = raw.trimmed();
        if (s.isEmpty() || s.startsWith("List of")) continue;
        const QStringList parts = s.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
        if (parts.size() >= 2 && parts[1] == "device") list.append(parts[0]);
    }
    return list;
}

QList<DeviceInfo> DeviceManager::listDevices() {
    QList<DeviceInfo> all = listHarmony();
    all.append(listAndroid());
    return all;
}

DeviceInfo DeviceManager::queryInfo(const DeviceInfo& dev) {
    DeviceInfo info = dev;
    if (dev.type == DeviceType::Harmony) {
        info.model = runHdc(QString("-t %1 shell param get const.product.model").arg(dev.serial)).trimmed();
        const QString snapOut = runHdc(QString("-t %1 shell snapshot_display -f /data/local/tmp/hcc_info.jpeg").arg(dev.serial));
        static const QRegularExpression re(QStringLiteral(R"(width:\s*(\d+).*height:\s*(\d+))"),
                                           QRegularExpression::DotMatchesEverythingOption);
        const auto m = re.match(snapOut);
        if (m.hasMatch()) { info.width = m.captured(1).toInt(); info.height = m.captured(2).toInt(); }
    } else {
        info.model = runAdb(QString("-s %1 shell getprop ro.product.model").arg(dev.serial)).trimmed();
        const QString wm = runAdb(QString("-s %1 shell wm size").arg(dev.serial));
        static const QRegularExpression re(QStringLiteral(R"((\d+)x(\d+))"));
        const auto m = re.match(wm);
        if (m.hasMatch()) { info.width = m.captured(1).toInt(); info.height = m.captured(2).toInt(); }
    }
    return info;
}