#include <QApplication>
#include <QIcon>
#include <QDir>
#include <QFileInfo>

#include "ui/MainWindow.h"
#include "ui/Theme.h"

#ifdef _WIN32
#include <windows.h>
#include <dbghelp.h>
#include <exception>
static LONG WINAPI omnicastCrashFilter(EXCEPTION_POINTERS* ep) {
    static bool once = false;
    if (once) return EXCEPTION_CONTINUE_SEARCH;
    once = true;
    HANDLE f = CreateFileW(L"crash.dmp", GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) {
        MINIDUMP_EXCEPTION_INFORMATION mei;
        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = ep;
        mei.ClientPointers = FALSE;
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), f,
                          MiniDumpWithDataSegs, &mei, nullptr, nullptr);
        CloseHandle(f);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#endif

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetUnhandledExceptionFilter(omnicastCrashFilter);
#endif
    // ASan 报告重定向到文件（GUI 程序无控制台）
    freopen("asan.log", "w", stderr);
    QApplication app(argc, argv);
    app.setApplicationName("OmniCast");
    app.setOrganizationName("OmniCast");
    app.setStyleSheet(Theme::styleSheet());
    app.setWindowIcon(QIcon(":/icons/app.png"));

    // 优先使用随包分发的 hdc（<程序目录>/hdc），免配置；不存在回退系统 PATH
#ifdef Q_OS_WIN
    const QString bundledHdc = QCoreApplication::applicationDirPath() + QStringLiteral("/hdc");
#else
    const QString bundledHdc = QCoreApplication::applicationDirPath() + QStringLiteral("/../Resources/hdc");
#endif
    if (QFileInfo::exists(bundledHdc + QStringLiteral("/hdc.exe"))) {
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", QDir::toNativeSeparators(bundledHdc).toUtf8() + ";" + path);
    }

    // 管理面板已集成在投屏窗口侧栏；关闭全部投屏窗后程序驻留托盘，等待设备热插拔
    app.setQuitOnLastWindowClosed(false);
    new MainWindow(&app);
    return app.exec();
}