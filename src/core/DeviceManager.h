#pragma once

#include <QObject>
#include <QString>
#include <QList>
#include <QStringList>

// 设备类型
enum class DeviceType { Harmony, Android };

// 设备信息
struct DeviceInfo {
    QString serial;
    DeviceType type = DeviceType::Harmony;
    QString model;
    QString osVersion;
    int width = 0;
    int height = 0;
    int battery = -1;
    bool wireless = false;   // 序列号为 ip:port 形式（TCP 连接）

    QString typeName() const {
        return type == DeviceType::Android ? QStringLiteral("Android") : QStringLiteral("HarmonyOS");
    }
};

// 设备检测：同时枚举鸿蒙(hdc)与安卓(adb)，支持热插拔轮询
class DeviceManager : public QObject {
    Q_OBJECT
public:
    explicit DeviceManager(QObject* parent = nullptr);

    QList<DeviceInfo> listDevices();
    DeviceInfo queryInfo(const DeviceInfo& dev);

    void setHdcPath(const QString& path);
    QString hdcPath() const;

    // 安卓工具（随包 scrcpy 目录内的 adb / scrcpy）
    static QString adbPath();
    static QString scrcpyPath();
    static QString scrcpyDir();

    static QString runHdc(const QString& args, int* exitCode = nullptr);
    static QString runAdb(const QString& args, int* exitCode = nullptr);

    // ---------------- 鸿蒙无线（TCP）----------------
    static bool isWirelessSerial(const QString& serial);      // 形如 192.168.1.10:5555
    static QString harmonyIp(const QString& serial);          // 取设备 wlan0 的 IP
    static bool enableHarmonyTcp(const QString& serial, int port);  // hdc tmode port N
    static bool connectHarmonyTcp(const QString& ipPort);     // hdc tconn ip:port
    static void disconnectHarmonyTcp(const QString& ipPort);  // hdc tconn ip:port -remove

    // ---------------- 安卓无线（TCP）----------------
    static QString androidIp(const QString& serial);
    static bool enableAndroidTcp(const QString& serial, int port);  // adb tcpip N
    static bool connectAndroidTcp(const QString& ipPort);          // adb connect ip:port
    static void disconnectAndroidTcp(const QString& ipPort);       // adb disconnect ip:port

    // 在线目标列表（无线保活/重连用）
    static QStringList listHdcTargets();
    static QStringList listAdbTargets();

private:
    QList<DeviceInfo> listHarmony();
    QList<DeviceInfo> listAndroid();
    QString m_hdcPath = "hdc";
};