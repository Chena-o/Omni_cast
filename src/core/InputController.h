#pragma once

#include <QObject>
#include <QString>
#include <QPoint>
#include "DeviceManager.h"

// 输入控制：鸿蒙用 uinput，安卓用 adb input。
// 窗口坐标 → 设备坐标换算由 ScreenWidget 完成。
class InputController : public QObject {
    Q_OBJECT
signals:
    void imeStatus(const QString& msg);   // 安装/切换输入法进度，供状态栏展示
public:
    explicit InputController(QObject* parent = nullptr);

    void setSerial(const QString& serial);
    void setDeviceType(DeviceType t) { m_type = t; }
    void setDeviceSize(int width, int height);

    void tap(const QPoint& devicePoint);
    void swipe(const QPoint& from, const QPoint& to, int smoothTimeMs = 300);
    void longPress(const QPoint& devicePoint, int durationMs = 500);
    void key(int keyCode);
    void text(const QString& str);
    // 结束投屏时还原安卓原输入法（若被 ADBKeyboard 接管）
    void restoreIme() { if (m_type == DeviceType::Android) adbRestoreIme(); }

    // 键盘输入映射：Qt 按键 → 设备按键/文本。返回 false 表示不认识该键。
    // 控制键（退格/回车/方向键/Esc 等）直接注入；可打印字符走文本通道。
    bool keyFromQt(int qtKey, int modifiers);
    // 批量文本注入（支持中文）。安卓不支持非 ASCII 时返回 false 并给出原因。
    bool textFromQt(const QString& str, QString* err = nullptr);

    // 辅助键（双平台）
    void back();
    void home();
    void recents();
    void volumeUp();
    void volumeDown();
    void power();

private:
    QPoint clamp(const QPoint& devicePoint) const;
    void exec(const QString& shellArgs);          // 鸿蒙 hdc shell
    void execAdb(const QString& shellArgs);       // 安卓 adb shell
    QString execAdbOut(const QString& shellArgs); // 安卓 adb shell，返回输出
    void sendKey(int harmonyCode, int androidCode);
    // 安卓中文：ADBKeyboard 输入法注入
    // 返回：1=就绪可注入 0=后台安装中（文本已排队） -1=失败（err 给出原因）
    int adbEnsureKeyboard(QString* err);
    void adbRestoreIme();                         // 还原原输入法
    static QString adbApkPath();

    QString m_serial;
    DeviceType m_type = DeviceType::Harmony;
    int m_width = 0;
    int m_height = 0;
    QString m_prevIme;        // 原默认输入法（注入结束后还原）
    bool m_imeInstalling = false;
    QString m_pendingText;    // 安装期间排队的待注入文本
};