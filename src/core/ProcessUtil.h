#pragma once

#include <QProcess>
#include <QMutex>
#include <QSet>

// Windows 下 GUI 程序启动控制台子进程（hdc.exe）时，默认会闪出 CMD 窗口。
// 给所有 QProcess 加上 CREATE_NO_WINDOW 标志抑制之。
inline void silenceConsole(QProcess* p) {
#ifdef Q_OS_WIN
    p->setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments* args) {
        args->flags |= 0x08000000UL;  // CREATE_NO_WINDOW（避免引入 windows.h 的宏冲突）
    });
#else
    Q_UNUSED(p);
#endif
}

// 活动子进程登记（支持多线程并发多个进程）：
// stop 时强制 kill 正在阻塞等待的 hdc/adb 进程，避免 GUI 卡顿
inline QMutex& activeProcMutex() { static QMutex m; return m; }
inline QSet<QProcess*>& activeProcs() { static QSet<QProcess*> s; return s; }

inline void trackProcess(QProcess* p) {
    QMutexLocker l(&activeProcMutex());
    if (p) activeProcs().insert(p);
}

inline void untrackProcess(QProcess* p) {
    QMutexLocker l(&activeProcMutex());
    activeProcs().remove(p);
}

inline void killActiveProcess() {
    QMutexLocker l(&activeProcMutex());
    for (QProcess* p : activeProcs()) p->kill();
    activeProcs().clear();
}
