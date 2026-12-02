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
    // 优先随包目录 <appdir>/scrcpy，其次开发机固定路径
    const QString bundled = QCoreApplication::applicationDirPath() + QStringLiteral("/scrcpy");
    if (QFileInfo::exists(bundled + QStringLiteral("/scrcpy.exe"))) return bundled;
    const QString dev = QStringLiteral("D:/Tools/scrcpy-win64-v4.1");
    if (QFileInfo::exists(dev + QStringLiteral("/scrcpy.exe"))) return dev;
    return QString();
}

QString DeviceManager::adbPath() {
    const QString dir = scrcpyDir();
    if (!dir.isEmpty()) return dir + QStringLiteral("/adb.exe");
    return QStringLiteral("adb");
}

QString DeviceManager::scrcpyPath() {
    const QString dir = scrcpyDir();
    if (!dir.isEmpty()) return dir + QStringLiteral("/scrcpy.exe");
    return QStringLiteral("scrcpy");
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
            result.append(info);
        }
    }
    return result;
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