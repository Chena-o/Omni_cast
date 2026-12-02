#include "WirelessDialog.h"
#include "Theme.h"
#include "core/DeviceHub.h"
#include "core/DeviceManager.h"
#include "core/WirelessManager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QComboBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QListWidget>
#include <QLabel>
#include <QPushButton>
#include <QMessageBox>
#include <QApplication>

WirelessDialog::WirelessDialog(QWidget* parent) : QDialog(parent) {
    setWindowTitle(QStringLiteral("无线投屏"));
    setMinimumWidth(420);
    Theme::applyDarkFrame(this);

    auto* root = new QVBoxLayout(this);
    root->setSpacing(10);

    // ---- USB 设备一键切无线
    auto* g1 = new QGroupBox(QStringLiteral("用 USB 设备切换到无线（鸿蒙 / 安卓）"), this);
    auto* l1 = new QVBoxLayout(g1);
    auto* row1 = new QHBoxLayout();
    m_usbBox = new QComboBox(g1);
    m_usbBox->setMinimumWidth(200);
    row1->addWidget(m_usbBox, 1);
    row1->addWidget(new QLabel(QStringLiteral("端口"), g1));
    m_portBox = new QSpinBox(g1);
    m_portBox->setRange(1024, 65535);
    m_portBox->setValue(5555);
    row1->addWidget(m_portBox);
    m_switchBtn = new QPushButton(QStringLiteral("切换为无线"), g1);
    connect(m_switchBtn, &QPushButton::clicked, this, &WirelessDialog::doSwitch);
    row1->addWidget(m_switchBtn);
    l1->addLayout(row1);
    l1->addWidget(new QLabel(QStringLiteral("需手机已连 Wi-Fi，且与电脑同网。切换后 USB 连接会断开。"), g1));
    root->addWidget(g1);

    // ---- 手动连接
    auto* g2 = new QGroupBox(QStringLiteral("手动连接（已开启 TCP 的设备）"), this);
    auto* l2 = new QVBoxLayout(g2);
    auto* row2 = new QHBoxLayout();
    m_manualEdit = new QLineEdit(g2);
    m_manualEdit->setPlaceholderText(QStringLiteral("手机IP:端口，如 192.168.1.10:5555"));
    row2->addWidget(m_manualEdit, 1);
    m_manualBtn = new QPushButton(QStringLiteral("连接"), g2);
    connect(m_manualBtn, &QPushButton::clicked, this, &WirelessDialog::doManualConnect);
    row2->addWidget(m_manualBtn);
    l2->addLayout(row2);
    l2->addWidget(new QLabel(
        QStringLiteral("IP 填手机连接 Wi-Fi 后的地址：手机 设置 → WLAN → 点当前网络，查看「IP 地址」。\n"
                       "端口：安卓 adb tcpip 默认 5555（系统「无线调试」则填其显示的端口）；鸿蒙默认 5555。"), g2));
    root->addWidget(g2);

    // ---- 已保存目标
    auto* g3 = new QGroupBox(QStringLiteral("已保存的无线设备（断线自动重连）"), this);
    auto* l3 = new QVBoxLayout(g3);
    m_savedList = new QListWidget(g3);
    m_savedList->setMinimumHeight(100);
    l3->addWidget(m_savedList);
    m_forgetBtn = new QPushButton(QStringLiteral("断开并移除"), g3);
    connect(m_forgetBtn, &QPushButton::clicked, this, &WirelessDialog::doForget);
    l3->addWidget(m_forgetBtn, 0, Qt::AlignRight);
    root->addWidget(g3, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setProperty("role", "section");
    root->addWidget(m_status);

    auto* wm = WirelessManager::instance();
    connect(wm, &WirelessManager::logMessage, this, [this](const QString& m){ m_status->setText(m); });
    connect(wm, &WirelessManager::switchingChanged, this, [this](bool on){ setBusy(on); });
    connect(wm, &WirelessManager::targetsChanged, this, &WirelessDialog::refreshSavedList);
    connect(DeviceHub::instance(), &DeviceHub::changed, this, &WirelessDialog::refreshUsbList);

    refreshUsbList();
    refreshSavedList();
}

void WirelessDialog::refreshUsbList() {
    const QString keep = m_usbBox->currentData().toString();
    m_usbBox->clear();
    for (const DeviceInfo& d : DeviceHub::instance()->devices()) {
        if (d.wireless) continue;   // 已无线的目标不参与切换
        m_usbBox->addItem(QStringLiteral("%1  [%2]").arg(d.serial, d.typeName()), d.serial);
    }
    if (m_usbBox->count() == 0) {
        m_usbBox->addItem(QStringLiteral("（未连接 USB 设备）"), QString());
        m_switchBtn->setEnabled(false);
    } else {
        m_switchBtn->setEnabled(!WirelessManager::instance()->isSwitching());
    }
    const int idx = m_usbBox->findData(keep);
    if (idx >= 0) m_usbBox->setCurrentIndex(idx);
}

void WirelessDialog::refreshSavedList() {
    m_savedList->clear();
    QStringList online;
    for (const DeviceInfo& d : DeviceHub::instance()->devices())
        if (d.wireless) online.append(d.serial);

    for (const WirelessManager::Target& t : WirelessManager::instance()->savedTargets()) {
        const QString plat = (t.type == DeviceType::Android) ? QStringLiteral("安卓")
                                                             : QStringLiteral("鸿蒙");
        auto* item = new QListWidgetItem(
            QStringLiteral("%1  [%2]  %3").arg(t.ipPort, plat,
                online.contains(t.ipPort) ? QStringLiteral("在线")
                                          : QStringLiteral("离线（自动重连中）")),
            m_savedList);
        item->setData(Qt::UserRole, t.ipPort);
    }
}

void WirelessDialog::setBusy(bool busy) {
    m_switchBtn->setEnabled(!busy && !m_usbBox->currentData().toString().isEmpty());
    m_manualBtn->setEnabled(!busy);
    m_forgetBtn->setEnabled(!busy);
    if (busy) m_status->setText(QStringLiteral("正在切换为无线，请稍候…"));
}

void WirelessDialog::doSwitch() {
    const QString serial = m_usbBox->currentData().toString();
    if (serial.isEmpty()) return;
    const int port = m_portBox->value();
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const QString target = WirelessManager::instance()->switchToWireless(serial, port);
    QApplication::restoreOverrideCursor();
    if (!target.isEmpty()) {
        refreshSavedList();
        QMessageBox::information(this, windowTitle(),
            QStringLiteral("已切换为无线连接：%1\nUSB 线可以拔掉了。").arg(target));
    }
}

void WirelessDialog::doManualConnect() {
    QApplication::setOverrideCursor(Qt::WaitCursor);
    WirelessManager::instance()->connectManual(m_manualEdit->text());
    QApplication::restoreOverrideCursor();
    refreshSavedList();
}

void WirelessDialog::doForget() {
    QListWidgetItem* it = m_savedList->currentItem();
    if (!it) return;
    WirelessManager::instance()->forget(it->data(Qt::UserRole).toString());
    refreshSavedList();
}