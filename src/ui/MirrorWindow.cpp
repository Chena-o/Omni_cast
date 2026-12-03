#include "MirrorWindow.h"

#include "ScreenWidget.h"
#include "WirelessDialog.h"
#include "Theme.h"
#include "core/ScreenStream.h"
#include "core/ImageStream.h"
#include "core/AndroidStream.h"
#include "core/VideoDecoder.h"
#include "core/InputController.h"
#include "core/ScreenRecorder.h"
#include "core/ProcessUtil.h"
#include "core/DeviceHub.h"
#include "core/WirelessManager.h"
#include "MainWindow.h"

#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QStatusBar>
#include <QTreeWidget>
#include <QComboBox>
#include <QCheckBox>
#include <QKeyEvent>
#include <QHeaderView>
#include <QFileDialog>
#include <QDateTime>
#include <QScreen>
#include <QGuiApplication>
#include <QFile>
#include <QProcess>
#include <QTimer>
#include <QCoreApplication>

namespace {
void trace(const QString& msg) {
    QFile f(QCoreApplication::applicationDirPath() + "/debug.log");
    if (f.open(QIODevice::Append)) { f.write(("MIRROR: " + msg + "\n").toUtf8()); f.close(); }
}
}

MirrorWindow::MirrorWindow(const QString& serial, DeviceType type, QWidget* parent)
    : QMainWindow(parent), m_serial(serial), m_type(type) {
    trace(QStringLiteral("ctor %1").arg(serial));
    m_deviceManager = new DeviceManager(this);
    m_stream = new ScreenStream(this);
    m_imageStream = new ImageStream(this);
    m_androidStream = new AndroidStream(this);
    m_decoder = new VideoDecoder(this);
    m_input = new InputController(this);
    m_input->setDeviceType(type);
    m_screen = new ScreenWidget(this);
    m_screen->setInputController(m_input);
    m_recorder = new ScreenRecorder(this);

    // 输入法（中文注入）双平台开启：鸿蒙走 uitest uiInput text，
    // 安卓走 ADBKeyboard；关闭 IME 会导致 Windows 输入法被强制英文无法切换
    m_screen->setImeEnabled(true);

    // 键盘输入：缓冲静默后批量注入
    m_kbdFlush = new QTimer(this);
    m_kbdFlush->setSingleShot(true);
    connect(m_kbdFlush, &QTimer::timeout, this, [this]{
        if (m_kbdBuf.isEmpty() || !m_input || m_stopping) return;
        const QString buf = m_kbdBuf;
        m_kbdBuf.clear();
        QString err;
        if (!m_input->textFromQt(buf, &err) && !err.isEmpty())
            statusBar()->showMessage(err, 6000);
    });

    buildUi();
    Theme::applyDarkFrame(this);
    setWindowTitle(QStringLiteral("OmniCast — %1 [%2]").arg(serial,
        type == DeviceType::Android ? QStringLiteral("Android") : QStringLiteral("HarmonyOS")));

    connect(m_decoder, &VideoDecoder::frameDecoded, m_screen, &ScreenWidget::setFrame);
    connect(m_screen, &ScreenWidget::frameShown, this, &MirrorWindow::onFrameShown);
    // 键盘/输入法事件来自画面控件（焦点所在），统一映射到手机
    connect(m_screen, &ScreenWidget::keyCaptured, this, &MirrorWindow::handleKey);
    connect(m_screen, &ScreenWidget::textCommitted, this, [this](const QString& s){
        m_kbdBuf += s;
        m_kbdFlush->start(300);
    });
    // ADBKeyboard 安装/切换进度 → 状态栏
    if (m_input)
        connect(m_input, &InputController::imeStatus, this, [this](const QString& m){
            statusBar()->showMessage(m, 15000);
        });
    connect(m_stream, &ScreenStream::videoFailed, this, &MirrorWindow::startImageFallback);
    connect(m_imageStream, &ImageStream::frameReady, m_screen, &ScreenWidget::setFrame);
    connect(m_androidStream, &AndroidStream::frameReady, m_screen, &ScreenWidget::setFrame);
    connect(m_androidStream, &AndroidStream::frameReady, this, [this]{
        if (m_imageStream->isRunning()) m_imageStream->stop();  // 视频恢复则停图片兜底
    });
    connect(m_stream, &ScreenStream::errorOccurred, this, [this](const QString& m){ statusBar()->showMessage(m, 5000); });
    connect(m_imageStream, &ImageStream::errorOccurred, this, [this](const QString& m){ statusBar()->showMessage(m, 5000); });
    connect(DeviceHub::instance(), &DeviceHub::changed, this, &MirrorWindow::rebuildDeviceList);

    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    const int h = avail.height() * 3 / 5;
    resize(h * 9 / 16 + 190, h);
    static int cascade = 0;
    move(avail.x() + 40 + (cascade % 6) * 40, avail.y() + 40 + (cascade % 6) * 40);
    ++cascade;
}

MirrorWindow::~MirrorWindow() {
    trace(QStringLiteral("dtor begin"));
    stopMirror();
    trace(QStringLiteral("dtor end"));
}

void MirrorWindow::buildUi() {
    trace(QStringLiteral("buildUi begin"));
    QWidget* central = new QWidget(this);
    QHBoxLayout* root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->addWidget(m_screen, 1);

    // 右侧栏：收起/缩放 + 设备列表 + 分组操作按钮
    m_side = new QWidget(central);
    m_side->setFixedWidth(190);
    QVBoxLayout* col = new QVBoxLayout(m_side);
    col->setContentsMargins(8, 8, 8, 8);
    col->setSpacing(6);

    QHBoxLayout* hdr = new QHBoxLayout(); hdr->setSpacing(4);
    auto hbtn = [this, hdr](const QString& t, auto slot, int w = 0){
        QPushButton* b = new QPushButton(t, m_side); b->setProperty("role", "aux");
        b->setCursor(Qt::PointingHandCursor); b->setFocusPolicy(Qt::NoFocus); if (w) b->setFixedWidth(w);
        connect(b, &QPushButton::clicked, this, slot); hdr->addWidget(b); return b;
    };
    hbtn(QStringLiteral("»"), [this]{ toggleSidebar(); }, 30);
    hbtn(QStringLiteral("－"), [this]{ m_screen->zoomOut(); }, 30);
    hbtn(QStringLiteral("＋"), [this]{ m_screen->zoomIn(); }, 30);
    hbtn(QStringLiteral("1:1"), [this]{ m_screen->resetZoom(); });
    col->addLayout(hdr);

    // 设备面板：独立的关联工具窗，展开时停靠在投屏窗口右侧
    m_devToggle = new QPushButton(QStringLiteral("展开设备列表"), m_side);
    m_devToggle->setProperty("role", "aux");
    m_devToggle->setFocusPolicy(Qt::NoFocus);
    m_devToggle->setCursor(Qt::PointingHandCursor);
    connect(m_devToggle, &QPushButton::clicked, this, [this]{
        if (m_devPanel->isVisible()) {
            m_devPanel->hide();
            m_devToggle->setText(QStringLiteral("展开设备列表"));
            return;
        }
        placeDevPanel();
        m_devPanel->show();
        m_devPanel->raise();
        m_devToggle->setText(QStringLiteral("收起设备列表"));
    });
    col->addWidget(m_devToggle);

    m_devPanel = new QWidget(this, Qt::Tool | Qt::WindowTitleHint | Qt::WindowCloseButtonHint | Qt::WindowSystemMenuHint);
    m_devPanel->setWindowTitle(QStringLiteral("设备列表"));
    Theme::applyDarkFrame(m_devPanel);
    m_devPanel->setFixedWidth(280);
    m_devPanel->hide();
    m_devPanel->installEventFilter(this);
    QVBoxLayout* devCol = new QVBoxLayout(m_devPanel);
    devCol->setContentsMargins(10, 10, 10, 10);
    devCol->setSpacing(6);

    // 连接方式过滤：全部 / USB / 无线
    m_connFilter = new QComboBox(m_devPanel);
    m_connFilter->addItems({QStringLiteral("全部连接"), QStringLiteral("USB 连接"), QStringLiteral("无线连接")});
    connect(m_connFilter, &QComboBox::currentIndexChanged, this, [this](int){ rebuildDeviceList(); });
    devCol->addWidget(m_connFilter);

    m_devTree = new QTreeWidget(m_devPanel);
    m_devTree->setHeaderHidden(true);
    m_devTree->setRootIsDecorated(true);
    connect(m_devTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* it, int){
        const QString s = it->data(0, Qt::UserRole).toString();
        if (!s.isEmpty() && s != m_serial) emit openRequested(s);
    });
    devCol->addWidget(m_devTree, 1);

    QCheckBox* autoBox = new QCheckBox(QStringLiteral("插入设备自动投屏"), m_devPanel);
    autoBox->setChecked(MainWindow::instance()->autoMirror());
    connect(autoBox, &QCheckBox::toggled, MainWindow::instance(), &MainWindow::setAutoMirror);
    devCol->addWidget(autoBox);

    QHBoxLayout* devBtns = new QHBoxLayout(); devBtns->setSpacing(4);
    auto refreshBtn = new QPushButton(QStringLiteral("刷新"), m_devPanel);
    refreshBtn->setProperty("role", "aux"); refreshBtn->setCursor(Qt::PointingHandCursor);
    refreshBtn->setFocusPolicy(Qt::NoFocus);
    connect(refreshBtn, &QPushButton::clicked, this, [this]{
        WirelessManager::instance()->reconnectNow();   // 刷新同时触发无线重连
        MainWindow::instance()->syncDevices();
    });
    devBtns->addWidget(refreshBtn);
    auto stopAllBtn = new QPushButton(QStringLiteral("全部断开"), m_devPanel);
    stopAllBtn->setProperty("role", "aux"); stopAllBtn->setCursor(Qt::PointingHandCursor);
    stopAllBtn->setFocusPolicy(Qt::NoFocus);
    connect(stopAllBtn, &QPushButton::clicked, MainWindow::instance(), &MainWindow::requestStopAll);
    devBtns->addWidget(stopAllBtn);
    devCol->addLayout(devBtns);

    // 无线投屏：USB 一键切换 / 手动 ip:port 连接
    auto wlanBtn = new QPushButton(QStringLiteral("📶 无线投屏"), m_devPanel);
    wlanBtn->setProperty("role", "aux"); wlanBtn->setCursor(Qt::PointingHandCursor);
    wlanBtn->setFocusPolicy(Qt::NoFocus);
    connect(wlanBtn, &QPushButton::clicked, this, [this]{
        WirelessDialog dlg(nullptr);
        dlg.exec();
        MainWindow::instance()->syncDevices();
    });
    devCol->addWidget(wlanBtn);

    m_devStatus = new QLabel(m_devPanel);
    m_devStatus->setProperty("role", "section");
    m_devStatus->setWordWrap(true);
    devCol->addWidget(m_devStatus);

    auto section = [col, this](const QString& t){
        QLabel* l = new QLabel(t, m_side); l->setProperty("role", "section"); col->addWidget(l);
    };
    auto addBtn = [this, col](const QString& name, auto slot, const char* role = "aux") {
        QPushButton* b = new QPushButton(name, m_side);
        b->setProperty("role", role);
        b->setCursor(Qt::PointingHandCursor);
        b->setFocusPolicy(Qt::NoFocus);   // 不抢键盘焦点，空格/回车始终映射到手机
        connect(b, &QPushButton::clicked, this, slot);
        col->addWidget(b);
        return b;
    };
    section(QStringLiteral("画面"));
    addBtn(QStringLiteral(" 截屏"), [this]{ takeScreenshot(); });
    addBtn(QStringLiteral("⏺ 录屏"), [this]{ toggleRecord(); });
    section(QStringLiteral("按键"));
    addBtn(QStringLiteral("◀ 返回"), [this]{ m_input->back(); });
    addBtn(QStringLiteral("⌂ 主页"), [this]{ m_input->home(); });
    addBtn(QStringLiteral("⧉ 任务台"), [this]{ m_input->recents(); });
    addBtn(QStringLiteral("🔊 音量+"), [this]{ m_input->volumeUp(); });
    addBtn(QStringLiteral("🔉 音量-"), [this]{ m_input->volumeDown(); });
    addBtn(QStringLiteral("⏻ 电源"), [this]{ m_input->power(); });
    section(QStringLiteral("窗口"));
    addBtn(QStringLiteral("📶 无线投屏"), [this]{
        WirelessDialog dlg(nullptr);
        dlg.exec();
    });
    addBtn(QStringLiteral("⛶ 全屏"), [this]{ isFullScreen() ? showNormal() : showFullScreen(); });
    addBtn(QStringLiteral("✕ 断开"), [this]{ emit disconnectRequested(m_serial); }, "danger");
    col->addStretch(1);
    root->addWidget(m_side);

    m_expandBtn = new QPushButton(QStringLiteral("«"), central);
    m_expandBtn->setProperty("role", "aux");
    m_expandBtn->setFixedWidth(22);
    m_expandBtn->hide();
    connect(m_expandBtn, &QPushButton::clicked, this, &MirrorWindow::toggleSidebar);
    root->addWidget(m_expandBtn);
    setCentralWidget(central);
    rebuildDeviceList();

    m_statusLabel = new QLabel(QStringLiteral("连接中…"), this);
    statusBar()->addWidget(m_statusLabel);
    trace(QStringLiteral("buildUi end"));
}

void MirrorWindow::startMirror() {
    if (m_connecting) return;
    m_connecting = true;
    trace(QStringLiteral("start %1 type=%2").arg(m_serial).arg((int)m_type));
    m_imageStream->stop();
    m_input->setSerial(m_serial);

    const DeviceInfo info = m_deviceManager->queryInfo(DeviceInfo{m_serial, m_type});
    if (info.width > 0 && info.height > 0) m_screen->setDeviceSize(info.width, info.height);

    if (!m_decoder->open()) { m_connecting = false; return; }
    if (m_type == DeviceType::Android) {
        m_androidStream->start(m_serial, 1280, DeviceManager::isWirelessSerial(m_serial));
        // 优先视频流；5 秒无画面则图片流兜底
        QTimer::singleShot(5000, this, [this]{
            if (m_type == DeviceType::Android && !m_haveOrientation && !m_imageStream->isRunning())
                startImageFallback();
        });
    } else {
        if (!m_stream->start(m_serial, 5000, DeviceManager::isWirelessSerial(m_serial))) { m_connecting = false; return; }
    }
    m_connecting = false;
    m_statusLabel->setText(QStringLiteral("已连接：%1　|　键盘输入已映射，可直接打字/回车/退格/方向键")
                               .arg(m_serial));
    DeviceHub::instance()->setActive(m_serial, true);
}

void MirrorWindow::startImageFallback() {
    if (m_serial.isEmpty() || m_imageStream->isRunning()) return;
    if (DeviceManager::isWirelessSerial(m_serial))
        m_statusLabel->setText(QStringLiteral("图片流模式：%1（无线较慢，首帧可能需 30~60 秒）").arg(m_serial));
    else
        m_statusLabel->setText(QStringLiteral("图片流模式：%1").arg(m_serial));
    m_imageStream->start(m_serial, m_type);
}

void MirrorWindow::onFrameShown(const QImage& frame) {
    m_recorder->feed(frame);
    if (frame.isNull()) return;
    // 坐标钳制跟随当前帧方向（横/竖屏），避免点击偏差
    m_input->setDeviceSize(frame.width(), frame.height());
    const bool land = frame.width() > frame.height();
    if (!m_haveOrientation || land != m_landscape) {
        m_landscape = land;
        m_haveOrientation = true;
        adaptToOrientation();
    }
}

void MirrorWindow::adaptToOrientation() {
    const QSize fs = m_screen->frameSize();
    if (fs.isEmpty()) return;
    const QRect avail = QGuiApplication::primaryScreen()->availableGeometry();
    // 高度固定为屏幕 3/5，宽度按画面宽高比等比得出（锁定比例，不铺满）
    const double h = qMin<double>(avail.height() - 40, avail.height() * 3 / 5);
    const int w = qRound(h * fs.width() / fs.height());
    const int ih = qRound(h) + 40;
    const QPoint center = geometry().center();
    resize(w + 190, ih);
    move(qBound(avail.x(), center.x() - width() / 2, avail.right() - width()),
         qBound(avail.y(), center.y() - height() / 2, avail.bottom() - height()));
    trace(QStringLiteral("adapt %1 %2 -> %3x%4").arg(m_serial, m_landscape ? "land" : "port").arg(w).arg(qRound(h)));
}

void MirrorWindow::stopMirror() {
    trace(QStringLiteral("stopMirror begin"));
    m_stream->stop();
    trace(QStringLiteral("stopMirror: harmony stream stopped"));
    m_imageStream->stop();
    trace(QStringLiteral("stopMirror: image stream stopped"));
    m_androidStream->stop();
    trace(QStringLiteral("stopMirror: android stream stopped"));
    m_recorder->stop();
    m_decoder->close();
    if (m_input) m_input->restoreIme();   // 若安卓被 ADBKeyboard 接管则还原原输入法
    trace(QStringLiteral("stopMirror: streams all stopped"));
    m_statusLabel->setText(QStringLiteral("已断开"));
    DeviceHub::instance()->setActive(m_serial, false);
    trace(QStringLiteral("stopMirror end"));
}

void MirrorWindow::rebuildDeviceList() {
    if (!m_devTree) return;
    m_devTree->clear();
    // 连接方式过滤：0=全部 1=USB 2=无线
    const int conn = m_connFilter ? m_connFilter->currentIndex() : 0;
    QList<DeviceInfo> devs;
    for (const DeviceInfo& d : DeviceHub::instance()->devices()) {
        if (conn == 1 && d.wireless) continue;
        if (conn == 2 && !d.wireless) continue;
        devs.append(d);
    }
    QTreeWidgetItem* ag = new QTreeWidgetItem(m_devTree, {QStringLiteral("安卓")});
    QTreeWidgetItem* hg = new QTreeWidgetItem(m_devTree, {QStringLiteral("鸿蒙")});
    for (const DeviceInfo& d : devs) {
        QTreeWidgetItem* parent = (d.type == DeviceType::Android) ? ag : hg;
        const bool active = DeviceHub::instance()->isActive(d.serial);
        const QString mark = (d.serial == m_serial) ? QStringLiteral("● ") : QString();
        auto* it = new QTreeWidgetItem(parent, {
            QStringLiteral("%1%2%3 [%4]").arg(mark, d.serial,
                d.wireless ? QStringLiteral(" 📶") : QString(),
                active ? QStringLiteral("投屏中") : QStringLiteral("未投屏"))});
        it->setData(0, Qt::UserRole, d.serial);
    }
    ag->setExpanded(true); hg->setExpanded(true);
    int na = 0, nh = 0;
    for (const DeviceInfo& d : devs)
        if (d.type == DeviceType::Android) ++na; else ++nh;
    if (devs.isEmpty() && conn != 0)
        m_devStatus->setText(QStringLiteral("当前连接方式下暂无设备"));
    else
        m_devStatus->setText(QStringLiteral("检测到 %1 台设备（安卓%2 / 鸿蒙%3）")
            .arg(devs.size()).arg(na).arg(nh));
}

void MirrorWindow::toggleSidebar() {
    const bool show = !m_side->isVisible();
    m_side->setVisible(show);
    m_expandBtn->setVisible(!show);
    adaptToOrientation();
}

// 设备面板窗口贴靠在投屏窗口正右侧，顶部与主窗口标题栏对齐
// 注意：move() 对顶层窗口以外框左上角定位，setGeometry() 是客户区坐标，会导致标题栏偏高
void MirrorWindow::placeDevPanel() {
    const QRect fg = frameGeometry();
    m_devPanel->move(fg.right() + 4, fg.top());
    // 高度按外框差值补偿（标题栏 + 底边框），使面板底边与主窗口对齐
    m_devPanel->resize(m_devPanel->width(),
                       fg.height() - (m_devPanel->frameGeometry().height() - m_devPanel->height()));
}

void MirrorWindow::moveEvent(QMoveEvent* event) {
    QMainWindow::moveEvent(event);
    if (m_devPanel && m_devPanel->isVisible()) placeDevPanel();
}

void MirrorWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    if (m_devPanel && m_devPanel->isVisible()) placeDevPanel();
}

// 用户点 X 关闭窗口：停止投屏流并通知管理器回收（避免隐藏窗口继续采集）
void MirrorWindow::closeEvent(QCloseEvent* event) {
    if (!m_stopping) {
        m_stopping = true;
        stopMirror();
        emit disconnectRequested(m_serial);
    }
    QMainWindow::closeEvent(event);
}

// 键盘输入映射：控制键直接注入，可打印字符缓冲后批量注入
void MirrorWindow::keyPressEvent(QKeyEvent* event) {
    handleKey(event);
    QMainWindow::keyPressEvent(event);
}

void MirrorWindow::handleKey(QKeyEvent* event) {
    if (m_input && !m_connecting && !m_stopping) {
        // Ctrl/Alt/Meta 组合键留给宿主，不映射到手机
        const int mods = event->modifiers();
        if (!(mods & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier))) {
            if (m_input->keyFromQt(event->key(), mods)) return;
            const QString t = event->text();
            if (!t.isEmpty() && t.at(0).isPrint()) {
                m_kbdBuf += t;
                m_kbdFlush->start(300);   // 静默 300ms 后一次注入
            }
        }
    }
}

// 设备面板被标题栏 X 关闭时，同步「展开/收起设备列表」按钮文字
bool MirrorWindow::eventFilter(QObject* obj, QEvent* event) {
    if (obj == m_devPanel && (event->type() == QEvent::Close || event->type() == QEvent::Hide)) {
        if (m_devToggle) m_devToggle->setText(QStringLiteral("展开设备列表"));
    }
    return QMainWindow::eventFilter(obj, event);
}

void MirrorWindow::takeScreenshot() {
    if (m_type == DeviceType::Android) {
        const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("保存截屏"),
            QStringLiteral("android_%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),
            QStringLiteral("PNG 图片 (*.png)"));
        if (path.isEmpty()) return;
        QProcess p; silenceConsole(&p);
        p.start(DeviceManager::adbPath(), {"-s", m_serial, "exec-out", "screencap", "-p"});
        p.waitForFinished(5000);
        QFile f(path);
        if (f.open(QIODevice::WriteOnly)) { f.write(p.readAllStandardOutput()); f.close(); }
        statusBar()->showMessage(QStringLiteral("截屏已保存"), 4000);
        return;
    }
    const QPixmap pm = m_screen->grab();
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("保存截图"),
        QStringLiteral("screenshot_%1.png").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),
        QStringLiteral("PNG 图片 (*.png)"));
    if (!path.isEmpty()) pm.save(path, "PNG");
}

void MirrorWindow::toggleRecord() {
    if (m_recorder->isRecording()) {
        m_recorder->stop();
        statusBar()->showMessage(QStringLiteral("录屏已保存"), 5000);
        return;
    }
    QSize sz = m_screen->frameSize();
    if (sz.isEmpty()) { statusBar()->showMessage(QStringLiteral("无画面，无法录屏"), 3000); return; }
    const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("保存录屏"),
        QStringLiteral("record_%1.h264").arg(QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")),
        QStringLiteral("H.264 视频 (*.h264 *.264)"));
    if (path.isEmpty()) return;
    if (m_recorder->start(path, sz.width(), sz.height()))
        statusBar()->showMessage(QStringLiteral("录屏中…再点「录屏」停止"), 5000);
}