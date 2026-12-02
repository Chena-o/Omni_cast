#include "MainWindow.h"
#include "MirrorWindow.h"
#include "Theme.h"
#include "core/DeviceManager.h"
#include "core/DeviceHub.h"
#include "core/WirelessManager.h"

#include <QSystemTrayIcon>
#include <QMenu>
#include <QIcon>
#include <QApplication>
#include <QTreeWidget>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>

static MainWindow* s_inst = nullptr;
MainWindow* MainWindow::instance() { return s_inst; }

MainWindow::MainWindow(QObject* parent) : QObject(parent) {
    s_inst = this;
    buildFallbackUi();
    connect(DeviceHub::instance(), &DeviceHub::changed, this, &MainWindow::syncDevices);
    syncDevices();

    // 独立管理窗口已并入投屏窗侧栏；保留托盘入口用于退出程序
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        auto* tray = new QSystemTrayIcon(this);
        auto* menu = new QMenu;
        QAction* quit = menu->addAction(QStringLiteral("退出 OmniCast"));
        connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
        tray->setContextMenu(menu);
        tray->setIcon(QIcon(":/icons/app.png"));
        tray->setToolTip(QStringLiteral("OmniCast（设备面板已集成在投屏窗口）"));
        tray->show();
    }
}

MainWindow::~MainWindow() {
    for (auto it = m_mirrors.begin(); it != m_mirrors.end(); ++it) it.value()->stopMirror();
}

// 兜底窗口：无设备连接时展示，避免程序在后台"毫无反应"
void MainWindow::buildFallbackUi() {
    m_fallback = new QWidget(nullptr, Qt::Window);
    m_fallback->setWindowTitle(QStringLiteral("OmniCast — 设备列表"));
    m_fallback->resize(400, 520);
    Theme::applyDarkFrame(m_fallback);

    auto* lay = new QVBoxLayout(m_fallback);
    m_auto = new QCheckBox(QStringLiteral("插入设备自动投屏"), m_fallback);
    m_auto->setChecked(m_autoMirror);
    connect(m_auto, &QCheckBox::toggled, this, &MainWindow::setAutoMirror);
    lay->addWidget(m_auto);

    m_tree = new QTreeWidget(m_fallback);
    m_tree->setHeaderHidden(true);
    lay->addWidget(m_tree, 1);

    auto* btns = new QHBoxLayout();
    auto* refresh = new QPushButton(QStringLiteral("刷新"), m_fallback);
    connect(refresh, &QPushButton::clicked, DeviceHub::instance(), &DeviceHub::refresh);
    btns->addWidget(refresh);
    auto* stopAll = new QPushButton(QStringLiteral("全部断开"), m_fallback);
    connect(stopAll, &QPushButton::clicked, this, &MainWindow::requestStopAll);
    btns->addWidget(stopAll);
    lay->addLayout(btns);

    m_status = new QLabel(m_fallback);
    lay->addWidget(m_status);
}

void MainWindow::updateFallback(const QList<DeviceInfo>& devs) {
    if (!m_fallback) return;
    m_tree->clear();
    QTreeWidgetItem* ag = new QTreeWidgetItem(m_tree, {QStringLiteral("安卓 (Android)  0")});
    QTreeWidgetItem* hg = new QTreeWidgetItem(m_tree, {QStringLiteral("鸿蒙 (HarmonyOS)  0")});
    int na = 0, nh = 0;
    for (const DeviceInfo& d : devs) {
        QTreeWidgetItem* parent = (d.type == DeviceType::Android) ? ag : hg;
        new QTreeWidgetItem(parent, {QStringLiteral("%1  [%2]")
            .arg(d.serial, m_mirrors.contains(d.serial) ? QStringLiteral("投屏中") : QStringLiteral("未投屏"))});
        if (d.type == DeviceType::Android) ++na; else ++nh;
    }
    ag->setText(0, QStringLiteral("安卓 (Android)  %1").arg(na));
    hg->setText(0, QStringLiteral("鸿蒙 (HarmonyOS)  %1").arg(nh));
    ag->setExpanded(true);
    hg->setExpanded(true);
    if (devs.isEmpty()) {
        m_status->setText(QStringLiteral("未检测到设备，请插入设备（开启 USB 调试）…"));
    } else {
        m_status->setText(QStringLiteral("检测到 %1 台设备（安卓%2 / 鸿蒙%3）").arg(devs.size()).arg(na).arg(nh));
    }
}

void MainWindow::showFallback(bool show) {
    if (!m_fallback) return;
    if (show) {
        updateFallback(DeviceHub::instance()->devices());
        m_fallback->show();
    } else if (m_fallback->isVisible()) {
        m_fallback->hide();
    }
}

void MainWindow::syncDevices() {
    const QList<DeviceInfo> devs = DeviceHub::instance()->devices();
    QSet<QString> current;
    for (const DeviceInfo& d : devs) current.insert(d.serial);

    // 无线设备断线不立即关窗：交给 WirelessManager 自动重连，避免窗口闪断
    for (const QString& s : m_known) {
        if (current.contains(s)) continue;
        if (WirelessManager::instance()->isKnownWireless(s)) continue;
        closeDevice(s);
    }
    for (const DeviceInfo& d : devs) {
        if (!m_known.contains(d.serial)) {
            m_known.insert(d.serial);
            if (m_autoMirror) openDevice(d);
        }
    }

    // 兜底：没有任何投屏窗口时显示设备列表窗口
    showFallback(m_mirrors.isEmpty());
}

void MainWindow::openDevice(const DeviceInfo& info) {
    if (m_mirrors.contains(info.serial)) {
        MirrorWindow* w = m_mirrors.value(info.serial);
        w->show(); w->raise(); w->activateWindow();
        return;
    }
    MirrorWindow* w = new MirrorWindow(info.serial, info.type);
    connect(w, &MirrorWindow::disconnectRequested, this, &MainWindow::closeDevice);
    connect(w, &MirrorWindow::openRequested, this, [this](const QString& s){
        for (const DeviceInfo& d : DeviceHub::instance()->devices()) if (d.serial == s) { openDevice(d); break; }
    });
    w->show();
    w->startMirror();
    m_mirrors.insert(info.serial, w);
    showFallback(false);
}

void MainWindow::closeDevice(const QString& serial) {
    if (m_mirrors.contains(serial)) {
        MirrorWindow* w = m_mirrors.take(serial);
        w->stopMirror();
        w->close();
        w->deleteLater();
    }
    m_known.remove(serial);
}

void MainWindow::requestStopAll() {
    // 仅结束当前所有投屏窗口及其采集进程，不重新枚举设备；
    // 保留 m_known，避免热插拔检测随即又把设备自动投屏回来
    for (auto it = m_mirrors.begin(); it != m_mirrors.end(); ++it) {
        MirrorWindow* w = it.value();
        w->stopMirror();
        w->close();
        w->deleteLater();
    }
    m_mirrors.clear();
    // 全部断开后显示兜底窗口
    showFallback(true);
}
