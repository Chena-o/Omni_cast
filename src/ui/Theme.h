#pragma once

#include <QString>
#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

// 统一深色精致主题
namespace Theme {

// Windows 深色标题栏/外框（Win10 1809+），与应用深色主题一致
inline void applyDarkFrame(QWidget* w) {
#ifdef _WIN32
    if (!w) return;
    const HWND hwnd = reinterpret_cast<HWND>(w->winId());
    BOOL on = TRUE;
    // 20 = Win11/新版 1905+；19 = 旧版回退
    if (DwmSetWindowAttribute(hwnd, 20, &on, sizeof(on)) != S_OK) {
        DwmSetWindowAttribute(hwnd, 19, &on, sizeof(on));
    }
#else
    Q_UNUSED(w);
#endif
}

inline QString styleSheet() {
    return QStringLiteral(R"(
* { font-family: "Microsoft YaHei UI", "Segoe UI", sans-serif; font-size: 13px; }
QMainWindow, QDialog { background: #171a21; }
QWidget { background: #171a21; color: #e6e9f0; }
QToolBar { background: #1d2129; border: none; spacing: 6px; padding: 6px; }
QToolBar QToolButton { background: transparent; color: #cdd3df; border: none; border-radius: 6px; padding: 6px 10px; }
QToolBar QToolButton:hover { background: #2a3040; color: #ffffff; }
QToolBar QToolButton:pressed { background: #343b4e; }
QStatusBar { background: #1d2129; color: #9aa3b5; }
QStatusBar QLabel { color: #9aa3b5; background: transparent; }
QLabel { background: transparent; }
QCheckBox { color: #cdd3df; spacing: 8px; background: transparent; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 4px; border: 1px solid #3a4152; background: #232836; }
QCheckBox::indicator:checked { background: #4f8cff; border-color: #4f8cff; }
QTreeWidget { background: #1d2129; border: 1px solid #262c39; border-radius: 10px; padding: 6px; outline: none; }
QTreeWidget::item { height: 30px; border-radius: 6px; padding-left: 6px; }
QTreeWidget::item:hover { background: #262c39; }
QTreeWidget::item:selected { background: #2e3a55; color: #ffffff; }
QTreeWidget::branch { background: transparent; }
QHeaderView::section { background: #1d2129; color: #9aa3b5; border: none; }
QPushButton[role="aux"] {
    background: #232836; color: #dfe4ee; border: 1px solid #2c3342;
    border-radius: 9px; padding: 9px 4px; font-size: 13px;
}
QPushButton[role="aux"]:hover { background: #2e3a55; border-color: #4f8cff; color: #ffffff; }
QPushButton[role="aux"]:pressed { background: #3a4a6b; }
QPushButton[role="danger"] { background: #3a2730; color: #ff9db0; border: 1px solid #4b2f3a; border-radius: 9px; padding: 9px 4px; }
QPushButton[role="danger"]:hover { background: #4b2f3a; color: #ffc2cd; }
QLabel[role="section"] { color: #7d8698; font-size: 11px; letter-spacing: 1px; padding: 4px 2px; }
QLabel[role="title"] { color: #ffffff; font-size: 16px; font-weight: 600; }
QScrollBar:vertical { background: #1d2129; width: 8px; border-radius: 4px; }
QScrollBar::handle:vertical { background: #3a4152; border-radius: 4px; min-height: 24px; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
QFileDialog, QMessageBox { background: #1d2129; }
)");
}

}  // namespace Theme