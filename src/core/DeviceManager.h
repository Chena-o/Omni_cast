#pragma once

#include <QObject>
#include <QString>
#include <QList>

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

private:
    QList<DeviceInfo> listHarmony();
    QList<DeviceInfo> listAndroid();
    QString m_hdcPath = "hdc";
};