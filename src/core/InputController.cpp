#include "InputController.h"
#include "ProcessUtil.h"

#include <QProcess>
#include <chrono>
#include <thread>

InputController::InputController(QObject* parent) : QObject(parent) {}

void InputController::setSerial(const QString& serial) {
    m_serial = serial;
}

void InputController::setDeviceSize(int width, int height) {
    m_width = width;
    m_height = height;
}

void InputController::exec(const QString& shellArgs) {
    QProcess p;
    silenceConsole(&p);
    p.start("hdc", QProcess::splitCommand(QString("-t %1 shell %2").arg(m_serial, shellArgs)));
    p.waitForFinished(1000);
}

void InputController::execAdb(const QString& shellArgs) {
    QProcess p;
    silenceConsole(&p);
    p.start(DeviceManager::adbPath(), QProcess::splitCommand(QString("-s %1 shell %2").arg(m_serial, shellArgs)));
    p.waitForFinished(1000);
}

void InputController::sendKey(int harmonyCode, int androidCode) {
    if (m_type == DeviceType::Android) {
        execAdb(QString("input keyevent %1").arg(androidCode));
    } else {
        exec(QString("uinput -K -d %1 -u %1").arg(harmonyCode));
    }
}

void InputController::back()      { sendKey(2, 4); }        // KEYCODE_BACK
void InputController::home()      { sendKey(1, 3); }        // KEYCODE_HOME
void InputController::recents()   {
    if (m_type == DeviceType::Android) { sendKey(0, 187); return; }
    // 鸿蒙手势导航：底部上滑并悬停调出任务台
    if (m_width > 0 && m_height > 0) {
        const int cx = m_width / 2;
        exec(QString("uinput -T -m %1 %2 %1 %3 -k 600 400")
                 .arg(cx).arg(m_height - 5).arg(m_height / 2));
    } else { sendKey(3, 187); }
}
void InputController::volumeUp()  { sendKey(16, 24); }
void InputController::volumeDown(){ sendKey(17, 25); }
void InputController::power()     { sendKey(18, 26); }

QPoint InputController::clamp(const QPoint& p) const {
    if (m_width <= 0 || m_height <= 0) {
        return p;
    }
    return QPoint(qBound(0, p.x(), m_width - 1),
                  qBound(0, p.y(), m_height - 1));
}

void InputController::tap(const QPoint& devicePoint) {
    const QPoint d = clamp(devicePoint);
    if (m_type == DeviceType::Android) {
        execAdb(QString("input tap %1 %2").arg(d.x()).arg(d.y()));
    } else {
        exec(QString("uinput -T -c %1 %2").arg(d.x()).arg(d.y()));
    }
}

void InputController::swipe(const QPoint& from, const QPoint& to, int smoothTimeMs) {
    const QPoint d1 = clamp(from);
    const QPoint d2 = clamp(to);
    const int smooth = qBound(50, smoothTimeMs, 2000);
    if (m_type == DeviceType::Android) {
        execAdb(QString("input swipe %1 %2 %3 %4 %5")
                    .arg(d1.x()).arg(d1.y()).arg(d2.x()).arg(d2.y()).arg(smooth));
    } else {
        exec(QString("uinput -T -m %1 %2 %3 %4 %5")
                 .arg(d1.x()).arg(d1.y()).arg(d2.x()).arg(d2.y()).arg(smooth));
    }
}

void InputController::longPress(const QPoint& devicePoint, int durationMs) {
    const QPoint d = clamp(devicePoint);
    const int dur = qBound(100, durationMs, 3000);
    if (m_type == DeviceType::Android) {
        execAdb(QString("input swipe %1 %2 %1 %2 %3").arg(d.x()).arg(d.y()).arg(dur));
    } else {
        exec(QString("uinput -T -d %1 %2").arg(d.x()).arg(d.y()));
        std::this_thread::sleep_for(std::chrono::milliseconds(dur));
        exec(QString("uinput -T -u %1 %2").arg(d.x()).arg(d.y()));
    }
}

void InputController::key(int keyCode) {
    exec(QString("uinput -K -d %1 -u %1").arg(keyCode));
}

void InputController::text(const QString& str) {
    // 键盘文本输入；帮助说明 text 命令不能与其他命令组合
    exec(QString("uinput -K -t %1").arg(str));
}