#pragma once

#include <QString>
#include <QWidget>

#ifdef _WIN32
#include <windows.h>
#include <dwmapi.h>
#endif

// 统一深色精致主题
namespace Theme {

// Windows 标题栏/外框（Win10 1809+）：苹果暗色主题 → 使用深色标题栏
inline void applyDarkFrame(QWidget* w) {
#ifdef _WIN32
    if (!w) return;
    const HWND hwnd = reinterpret_cast<HWND>(w->winId());
    BOOL on = TRUE;   // TRUE = 深色标题栏，与暗色主题一致
    // 20 = Win11/新版 1905+；19 = 旧版回退
    if (DwmSetWindowAttribute(hwnd, 20, &on, sizeof(on)) != S_OK) {
        DwmSetWindowAttribute(hwnd, 19, &on, sizeof(on));
    }
#else
    Q_UNUSED(w);
#endif
}

inline QString styleSheet() {
    // macOS 暗色（Dark Mode）风格：深灰卡片、系统蓝 #0A84FF
    return QStringLiteral(R"(
* { font-family: "PingFang SC", "Microsoft YaHei UI", "Segoe UI", sans-serif; font-size: 13px; }
QMainWindow, QDialog { background: #1e1e20; }
QWidget { background: #1e1e20; color: #e8e8ea; }
QToolBar { background: #28282a; border: none; spacing: 6px; padding: 6px; }
QToolBar QToolButton { background: transparent; color: #d5d5d8; border: none; border-radius: 8px; padding: 6px 10px; }
QToolBar QToolButton:hover { background: #39393d; color: #ffffff; }
QToolBar QToolButton:pressed { background: #48484d; }
QStatusBar { background: #28282a; color: #98989d; border-top: 1px solid #38383c; }
QStatusBar QLabel { color: #98989d; background: transparent; }
QLabel { background: transparent; }

QGroupBox {
    background: #28282a; border: 1px solid #3a3a3e; border-radius: 12px;
    margin-top: 14px; padding: 12px 10px 10px 10px;
}
QGroupBox::title {
    subcontrol-origin: margin; subcontrol-position: top left; left: 12px; top: 2px;
    color: #98989d; font-size: 12px; font-weight: 600;
}

QCheckBox { color: #d5d5d8; spacing: 8px; background: transparent; }
QCheckBox::indicator { width: 16px; height: 16px; border-radius: 5px; border: 1px solid #55555a; background: #2c2c2f; }
QCheckBox::indicator:hover { border-color: #0a84ff; }
QCheckBox::indicator:checked { background: #0a84ff; border-color: #0a84ff; image: none; }

QTreeWidget, QListWidget {
    background: #28282a; border: 1px solid #3a3a3e; border-radius: 12px;
    padding: 6px; outline: none; alternate-background-color: #28282a;
}
QTreeWidget::item { height: 30px; border-radius: 8px; padding-left: 6px; color: #e8e8ea; }
QTreeWidget::item:hover, QListWidget::item:hover { background: #333336; }
QTreeWidget::item:selected, QListWidget::item:selected {
    background: #0a84ff; color: #ffffff; border-radius: 8px;
}
QTreeWidget::branch { background: transparent; }
QHeaderView::section { background: #28282a; color: #98989d; border: none; }

QLineEdit, QSpinBox {
    background: #2c2c2f; color: #e8e8ea; border: 1px solid #3a3a3e;
    border-radius: 8px; padding: 6px 10px; selection-background-color: #0a84ff;
}
QLineEdit:focus, QSpinBox:focus { border-color: #0a84ff; background: #303034; }

/* 微调框（端口）上下按钮：透明按钮 + 亮色大箭头 */
QSpinBox::up-button, QSpinBox::down-button {
    background: transparent; border: none; width: 20px; height: 14px;
}
QSpinBox::up-button { subcontrol-origin: border; subcontrol-position: top right; }
QSpinBox::down-button { subcontrol-origin: border; subcontrol-position: bottom right; }
QSpinBox::up-button:hover { background: rgba(10, 132, 255, 60); border-radius: 4px; }
QSpinBox::down-button:hover { background: rgba(10, 132, 255, 60); border-radius: 4px; }
QSpinBox::up-button:pressed, QSpinBox::down-button:pressed { background: rgba(10, 132, 255, 140); border-radius: 4px; }
QSpinBox::up-arrow { image: url(:/icons/arrow-up.png); width: 14px; height: 14px; }
QSpinBox::down-arrow { image: url(:/icons/arrow-down.png); width: 14px; height: 14px; }

QComboBox {
    background: #2c2c2f; color: #e8e8ea; border: 1px solid #3a3a3e;
    border-radius: 8px; padding: 6px 12px;
}
QComboBox:hover { border-color: #55555a; }
QComboBox:focus { border-color: #0a84ff; }
QComboBox::drop-down { border: none; width: 26px; }
QComboBox::down-arrow { image: url(:/icons/arrow-down.png); width: 14px; height: 14px; }
QComboBox QAbstractItemView {
    background: #2c2c2f; color: #e8e8ea; border: 1px solid #3a3a3e;
    border-radius: 8px; selection-background-color: #0a84ff; selection-color: #ffffff; outline: none;
}

QPushButton[role="aux"] {
    background: #39393d; color: #e8e8ea; border: none;
    border-radius: 10px; padding: 9px 6px; font-size: 13px;
}
QPushButton[role="aux"]:hover { background: #48484d; color: #ffffff; }
QPushButton[role="aux"]:pressed { background: #2c2c2f; }
QPushButton[role="danger"] { background: #45302f; color: #ff9d97; border: none; border-radius: 10px; padding: 9px 6px; }
QPushButton[role="danger"]:hover { background: #553a38; color: #ffc4c0; }
QPushButton[role="danger"]:pressed { background: #3a2a29; }

QLabel[role="section"] { color: #98989d; font-size: 11px; letter-spacing: 1px; padding: 4px 2px; }
QLabel[role="title"] { color: #ffffff; font-size: 16px; font-weight: 600; }

QScrollBar:vertical { background: transparent; width: 9px; border-radius: 4px; margin: 2px; }
QScrollBar::handle:vertical { background: #55555a; border-radius: 4px; min-height: 24px; }
QScrollBar::handle:vertical:hover { background: #6a6a70; }
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }

QFileDialog, QMessageBox { background: #28282a; }
)");
}

}  // namespace Theme