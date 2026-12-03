#include "MainWindow.h"
#include "MirrorWindow.h"
#include "WirelessDialog.h"
#include "Theme.h"
#include "core/DeviceManager.h"
#include "core/DeviceHub.h"
#include "core/WirelessManager.h"

#include <QSystemTrayIcon>
#include <QMenu>
#include <QIcon>
#include <QMessageBox>
#include <QFile>
#include <QCoreApplication>
#include <QEvent>
#include <QApplication>
#include <QTreeWidget>
#include <QComboBox>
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
    // 启动流程：先展示设备列表（记录现有设备，不自动开口投屏窗口）
    m_startup = true;
    syncDevices();
    m_startup = false;
    showFallback(true);

    // 设备列表页展示无线重连进度（状态行）
    connect(WirelessManager::instance(), &WirelessManager::reconnectStatus, this, [this](const QString& msg){
        if (m_fallback && m_fallback->isVisible()) m_status->setText(msg);
    });
    // 无线连接成功（USB 切换）→ 打开无线投屏窗口，并关闭原 USB 投屏窗口
    connect(WirelessManager::instance(), &WirelessManager::wirelessConnected, this, [this](const QString& ipPort){
        QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
        auto bc = [&f](const QString& m){ if (f.open(QIODevice::Append)) { f.write(("BC: " + m + "\n").toUtf8()); f.close(); } };
        bc("wirelessConnected begin " + ipPort);
        for (const DeviceInfo& d : DeviceHub::instance()->devices())
            if (d.serial == ipPort) { bc("openDevice " + ipPort); openDevice(d); break; }
        bc("openDevice done");
        // 关闭切换前那条 USB 连接的投屏窗口（USB 仍插着时设备列表还在，需显式关）
        const QString usb = WirelessManager::instance()->usbSerialFor(ipPort);
        bc("usbSerial=" + usb);
        if (!usb.isEmpty()) {
            bc("closeDevice " + usb);
            closeDevice(usb);
            // 留在已知列表：USB 线仍插着时，防止自动投屏把 USB 窗口反复复活
            m_known.insert(usb);
            bc("closeDevice done");
        }
        bc("wirelessConnected end");
    });

    // 独立管理窗口已并入投屏窗侧栏；保留托盘入口用于退出程序
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(this);
        auto* menu = new QMenu;
        QAction* quit = menu->addAction(QStringLiteral("退出 OmniCast"));
        connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);
        m_tray->setContextMenu(menu);
        m_tray->setIcon(QIcon(":/icons/app.png"));
        m_tray->setToolTip(QStringLiteral("OmniCast（设备面板已集成在投屏窗口）"));
        m_tray->show();
    }
    // 退出前移除托盘图标 + 断开所有无线连接（保留记录，下次启动自动重连）
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this]{
        if (m_tray) m_tray->hide();
        WirelessManager::instance()->disconnectAll();
    });
}

MainWindow::~MainWindow() {
    for (auto it = m_mirrors.begin(); it != m_mirrors.end(); ++it) it.value()->stopMirror();
}

// 兜底窗口：无设备连接时展示，避免程序在后台"毫无反应"
void MainWindow::buildFallbackUi() {
    m_fallback = new QWidget(nullptr, Qt::Window);
    m_fallback->setWindowTitle(QStringLiteral("OmniCast — 设备列表（点击设备开始投屏）"));
    m_fallback->setMinimumSize(460, 640);
    m_fallback->resize(480, 700);
    m_fallback->installEventFilter(this);   // 拦截标题栏关闭按钮 → 退出确认
    Theme::applyDarkFrame(m_fallback);

    auto* lay = new QVBoxLayout(m_fallback);
    m_auto = new QCheckBox(QStringLiteral("插入设备自动投屏"), m_fallback);
    m_auto->setChecked(m_autoMirror);
    connect(m_auto, &QCheckBox::toggled, this, &MainWindow::setAutoMirror);
    lay->addWidget(m_auto);

    // 连接方式过滤：全部 / USB / 无线
    m_connFilter = new QComboBox(m_fallback);
    m_connFilter->addItems({QStringLiteral("全部连接"), QStringLiteral("USB 连接"), QStringLiteral("无线连接")});
    connect(m_connFilter, &QComboBox::currentIndexChanged, this, [this](int){ updateFallback(DeviceHub::instance()->devices()); });
    lay->addWidget(m_connFilter);

    m_tree = new QTreeWidget(m_fallback);
    m_tree->setHeaderHidden(true);
    m_tree->setRootIsDecorated(true);
    m_tree->setCursor(Qt::PointingHandCursor);
    connect(m_tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem* it, int){
        const QString serial = it->data(0, Qt::UserRole).toString();
        if (serial.isEmpty()) return;   // 分组行
        for (const DeviceInfo& d : DeviceHub::instance()->devices())
            if (d.serial == serial) { openDevice(d); break; }
    });
    lay->addWidget(m_tree, 1);

    auto* btns = new QHBoxLayout();
    auto* refresh = new QPushButton(QStringLiteral("刷新"), m_fallback);
    refresh->setProperty("role", "aux");
    refresh->setCursor(Qt::PointingHandCursor);
    // 刷新同时触发无线重连（忽略退避，立即尝试）
    connect(refresh, &QPushButton::clicked, this, [this]{
        WirelessManager::instance()->reconnectNow();
        DeviceHub::instance()->refresh();
    });
    btns->addWidget(refresh);
    auto* stopAll = new QPushButton(QStringLiteral("全部断开"), m_fallback);
    stopAll->setProperty("role", "danger");
    stopAll->setCursor(Qt::PointingHandCursor);
    connect(stopAll, &QPushButton::clicked, this, &MainWindow::requestStopAll);
    btns->addWidget(stopAll);
    lay->addLayout(btns);

    // 无线投屏入口：没插过 USB 的手机也能手动 ip:port 连接
    auto* wlanBtn = new QPushButton(QStringLiteral("📶 无线投屏（手动连接）"), m_fallback);
    wlanBtn->setProperty("role", "aux");
    wlanBtn->setCursor(Qt::PointingHandCursor);
    connect(wlanBtn, &QPushButton::clicked, this, [this]{
        WirelessDialog dlg(m_fallback);
        dlg.exec();
        DeviceHub::instance()->refresh();
    });
    lay->addWidget(wlanBtn);

    m_status = new QLabel(m_fallback);
    lay->addWidget(m_status);
}

void MainWindow::updateFallback(const QList<DeviceInfo>& devsIn) {
    if (!m_fallback) return;
    m_tree->clear();
    // 连接方式过滤：0=全部 1=USB 2=无线
    const int conn = m_connFilter ? m_connFilter->currentIndex() : 0;
    QList<DeviceInfo> devs;
    for (const DeviceInfo& d : devsIn) {
        if (conn == 1 && d.wireless) continue;
        if (conn == 2 && !d.wireless) continue;
        devs.append(d);
    }
    QTreeWidgetItem* ag = new QTreeWidgetItem(m_tree, {QStringLiteral("安卓 (Android)  0")});
    QTreeWidgetItem* hg = new QTreeWidgetItem(m_tree, {QStringLiteral("鸿蒙 (HarmonyOS)  0")});
    int na = 0, nh = 0;
    for (const DeviceInfo& d : devs) {
        QTreeWidgetItem* parent = (d.type == DeviceType::Android) ? ag : hg;
        const bool mirroring = m_mirrors.contains(d.serial);
        auto* item = new QTreeWidgetItem(parent, {QStringLiteral("%1%2 %3")
            .arg(mirroring ? QStringLiteral("● ") : QString(), d.serial,
                 d.wireless ? QStringLiteral("📶") : QStringLiteral("🔌"))});
        item->setData(0, Qt::UserRole, d.serial);
        item->setToolTip(0, mirroring ? QStringLiteral("投屏中（点击置前）")
                                      : QStringLiteral("点击开始投屏"));
        if (d.type == DeviceType::Android) ++na; else ++nh;
    }
    ag->setText(0, QStringLiteral("安卓 (Android)  %1").arg(na));
    hg->setText(0, QStringLiteral("鸿蒙 (HarmonyOS)  %1").arg(nh));
    ag->setExpanded(true);
    hg->setExpanded(true);
    if (devs.isEmpty() && conn != 0) {
        m_status->setText(QStringLiteral("当前连接方式下暂无设备"));
    } else if (devs.isEmpty()) {
        m_status->setText(QStringLiteral("未检测到设备，请插入设备（开启 USB 调试）…"));
    } else {
        m_status->setText(QStringLiteral("检测到 %1 台设备（安卓%2 / 鸿蒙%3）").arg(devs.size()).arg(na).arg(nh));
    }
}

// 兜底设备列表窗口标题栏 X → 弹出退出确认；是=彻底退出，否=留在程序
bool MainWindow::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_fallback && event->type() == QEvent::Close) {
        auto* ce = static_cast<QCloseEvent*>(event);
        const auto ret = QMessageBox::question(
            m_fallback, QStringLiteral("退出 OmniCast"),
            QStringLiteral("确定要退出 OmniCast 吗？\n退出后将断开所有投屏连接。"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        ce->ignore();   // 必须显式忽略，否则事件默认 accepted，窗口仍会被关闭
        if (ret == QMessageBox::Yes) {
            if (m_tray) m_tray->hide();
            qApp->quit();
        }
        return true;
    }
    return QObject::eventFilter(obj, event);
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
    // 设备列表页可见时始终同步刷新（USB 拔出/无线接入都能立即反映到树里）
    if (m_fallback && m_fallback->isVisible()) updateFallback(devs);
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
            if (m_autoMirror && !m_startup) openDevice(d);
        }
    }

    // 兜底：没有任何投屏窗口时显示设备列表；有投屏窗口时列表保持不动（便于继续切换设备）
    if (m_mirrors.isEmpty() && !m_fallback->isVisible()) showFallback(true);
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
    // 先占位再启动：startMirror 内部会触发 setActive→syncDevices 重入，
    // 若此时映射表里没有本设备会再次 openDevice，产生重复窗口（导致退出清理崩溃）
    m_mirrors.insert(info.serial, w);
    w->show();
    w->startMirror();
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
    // 仅结束当前所有投屏窗口及其采集进程，不重新枚举设备、不退出程序；
    // 先清空映射再逐个停止，避免 stopMirror→setActive→syncDevices 重入修改容器
    const QList<MirrorWindow*> wins = m_mirrors.values();
    m_mirrors.clear();
    for (MirrorWindow* w : wins) {
        w->stopMirror();
        w->close();
        w->deleteLater();
    }
    // 全部断开后显示设备列表页（程序驻留托盘，不退出）
    showFallback(true);
}
