#include "InputController.h"
#include "ProcessUtil.h"

#include <QProcess>
#include <QCoreApplication>
#include <QFileInfo>
#include <QThread>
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

QString InputController::execAdbOut(const QString& shellArgs) {
    QProcess p;
    silenceConsole(&p);
    p.start(DeviceManager::adbPath(), QProcess::splitCommand(QString("-s %1 shell %2").arg(m_serial, shellArgs)));
    p.waitForFinished(5000);
    return QString::fromUtf8(p.readAllStandardOutput()) + QString::fromUtf8(p.readAllStandardError());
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
    // 中文/文本输入：uitest uiInput text 走 UITest 文本提交通道，支持中文
    // （uinput -K -t 是按键事件模拟，仅 ASCII）。命令不能与其他参数组合。
    QString esc;
    for (const QChar c : str) {
        switch (c.unicode()) {
            case '"': case '$': case '`': case '\\':
                esc += QLatin1Char('\\'); break;
        }
        esc += c;
    }
    exec(QString("uitest uiInput text \"%1\"").arg(esc));
}

namespace {
// OpenHarmony 按键码（uinput -K）
enum HarmonyKey {
    HKEY_BACK = 2, HKEY_DPAD_UP = 2012, HKEY_DPAD_DOWN = 2013,
    HKEY_DPAD_LEFT = 2014, HKEY_DPAD_RIGHT = 2015, HKEY_TAB = 2049,
    HKEY_ENTER = 2054, HKEY_DEL = 2055, HKEY_FORWARD_DEL = 2056,
    HKEY_ESCAPE = 2084, HKEY_SPACE = 2021,
};
// Android KEYCODE（adb input keyevent）
enum AndroidKey {
    AKEY_DPAD_UP = 19, AKEY_DPAD_DOWN = 20, AKEY_DPAD_LEFT = 21,
    AKEY_DPAD_RIGHT = 22, AKEY_TAB = 61, AKEY_ENTER = 66,
    AKEY_DEL = 67, AKEY_FORWARD_DEL = 112, AKEY_ESCAPE = 111,
    AKEY_BACK = 4, AKEY_SPACE = 62,
};

// 安卓 adb input text 只接受 ASCII，且需转义特殊字符
QString escapeAdbText(const QString& raw, bool* asciiOk) {
    QString out;
    for (const QChar c : raw) {
        const char16_t u = c.unicode();
        if (u > 0x7E) { *asciiOk = false; continue; }
        switch (u) {
            case ' ':  out += QStringLiteral("\\ "); break;
            case '"':  out += QStringLiteral("\\\""); break;
            case '$':  out += QStringLiteral("\\$"); break;
            case '`':  out += QStringLiteral("\\`"); break;
            case '\\': out += QStringLiteral("\\\\"); break;
            default:   out += c;
        }
    }
    return out;
}
}  // namespace

// Qt 控制键映射：返回 true 表示已处理
bool InputController::keyFromQt(int qtKey, int modifiers) {
    Q_UNUSED(modifiers);
    const bool android = (m_type == DeviceType::Android);
    int harmony = 0, ad = 0;
    switch (qtKey) {
        case Qt::Key_Backspace:    harmony = HKEY_DEL;          ad = AKEY_DEL; break;
        case Qt::Key_Delete:       harmony = HKEY_FORWARD_DEL;  ad = AKEY_FORWARD_DEL; break;
        case Qt::Key_Return: case Qt::Key_Enter: harmony = HKEY_ENTER; ad = AKEY_ENTER; break;
        case Qt::Key_Escape:       harmony = HKEY_ESCAPE;       ad = AKEY_ESCAPE; break;
        case Qt::Key_Tab:          harmony = HKEY_TAB;          ad = AKEY_TAB; break;
        case Qt::Key_Up:           harmony = HKEY_DPAD_UP;      ad = AKEY_DPAD_UP; break;
        case Qt::Key_Down:         harmony = HKEY_DPAD_DOWN;    ad = AKEY_DPAD_DOWN; break;
        case Qt::Key_Left:         harmony = HKEY_DPAD_LEFT;    ad = AKEY_DPAD_LEFT; break;
        case Qt::Key_Right:        harmony = HKEY_DPAD_RIGHT;   ad = AKEY_DPAD_RIGHT; break;
        default: return false;
    }
    sendKey(harmony, ad);
    return true;
}

// 文本注入：鸿蒙 uitest uiInput text 支持中文；安卓 ASCII 走 input text，
// 中文走 ADBKeyboard 输入法（未安装时后台异步安装，期间文本排队）
bool InputController::textFromQt(const QString& str, QString* err) {
    if (str.isEmpty()) return true;
    if (m_type == DeviceType::Android) {
        bool asciiOk = true;
        const QString esc = escapeAdbText(str, &asciiOk);
        if (!esc.isEmpty()) execAdb(QString("input text \"%1\"").arg(esc));
        if (!asciiOk) {
            const int st = adbEnsureKeyboard(err);
            if (st == 0) {   // 后台安装中：排队，装完自动补发
                m_pendingText += str;
                if (err) err->clear();
                return true;
            }
            if (st < 0) return false;
            const QByteArray b64 = str.toUtf8().toBase64();
            execAdb(QString("am broadcast -a ADB_INPUT_B64 --es msg %1").arg(QString::fromLatin1(b64)));
        }
        return true;
    }
    text(str);
    return true;
}

QString InputController::adbApkPath() {
    const QString bundled = QCoreApplication::applicationDirPath() + QStringLiteral("/apk/ADBKeyboard.apk");
    if (QFileInfo::exists(bundled)) return bundled;
    // 开发目录回退：<build>/../resources/apk
    const QString dev = QCoreApplication::applicationDirPath() + QStringLiteral("/../resources/apk/ADBKeyboard.apk");
    if (QFileInfo::exists(dev)) return dev;
    return QString();
}

// 确保设备上装有 ADBKeyboard 并设为默认输入法；记录原输入法供还原。
// 快路径（已安装）同步执行；未安装时后台线程安装，不阻塞 UI。
// 返回：1=就绪 0=后台安装中 -1=失败
int InputController::adbEnsureKeyboard(QString* err) {
    const QString IME_ID = QStringLiteral("com.android.adbkeyboard/.AdbIME");
    const QString cur = execAdbOut(QStringLiteral("settings get secure default_input_method")).trimmed();
    if (cur == IME_ID) return 1;

    if (m_prevIme.isEmpty()) m_prevIme = cur;

    // 已安装检测：`ime list -s` 只列已启用的输入法，未启用的新装包查不到，
    // 需用 pm list packages 判断安装状态
    const bool installed = execAdbOut(QStringLiteral("pm list packages com.android.adbkeyboard"))
                               .contains(QStringLiteral("com.android.adbkeyboard"));
    if (!installed) {
        // 不自动安装：保持设备原输入法（部分机型 MIUI 等安装授权繁琐），
        // 用户自行安装 ADBKeyboard 后中文注入才可用
        if (err) *err = QStringLiteral("设备未安装 ADBKeyboard，安卓中文输入不可用（英文输入不受影响）");
        return -1;
    }

    // 已安装：启用并切换（毫秒级，可同步）
    execAdb(QStringLiteral("ime enable com.android.adbkeyboard/.AdbIME"));
    const QString setOut = execAdbOut(QStringLiteral("ime set com.android.adbkeyboard/.AdbIME"));
    if (execAdbOut(QStringLiteral("settings get secure default_input_method")).trimmed() != IME_ID) {
        if (err) *err = QStringLiteral("启用 ADBKeyboard 输入法失败：%1").arg(setOut.trimmed());
        return -1;
    }
    return 1;
}

void InputController::adbRestoreIme() {
    if (m_prevIme.isEmpty()) return;
    execAdb(QString("ime set %1").arg(m_prevIme));
    m_prevIme.clear();
}