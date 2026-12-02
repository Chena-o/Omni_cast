#pragma once

#include <QMainWindow>
#include <QCloseEvent>
#include <QString>
#include "core/DeviceManager.h"

class ScreenStream;
class ImageStream;
class AndroidStream;
class VideoDecoder;
class InputController;
class ScreenWidget;
class ScreenRecorder;
class QLabel;
class QVBoxLayout;
class QTimer;
class QProcess;
class QTreeWidget;
class QComboBox;
class QPushButton;

// 单设备投屏窗口：鸿蒙/安卓通用，右侧竖排操作按钮，随手机旋转自适应
class MirrorWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MirrorWindow(const QString& serial, DeviceType type, QWidget* parent = nullptr);
    ~MirrorWindow() override;

    QString serial() const { return m_serial; }
    void startMirror();
    void stopMirror();

signals:
    void disconnectRequested(const QString& serial);
    void openRequested(const QString& serial);

private:
    void buildUi();
    void startImageFallback();
    void takeScreenshot();
    void toggleRecord();
    void onFrameShown(const QImage& frame);
    void adaptToOrientation();
    void rebuildDeviceList();
    void toggleSidebar();
    void placeDevPanel();

protected:
    void moveEvent(QMoveEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* obj, QEvent* event) override;

    QString m_serial;
    DeviceType m_type;
    DeviceManager* m_deviceManager = nullptr;
    ScreenStream* m_stream = nullptr;
    ImageStream* m_imageStream = nullptr;
    AndroidStream* m_androidStream = nullptr;
    VideoDecoder* m_decoder = nullptr;
    InputController* m_input = nullptr;
    ScreenWidget* m_screen = nullptr;
    ScreenRecorder* m_recorder = nullptr;
    QLabel* m_statusLabel = nullptr;
    bool m_connecting = false;
    bool m_stopping = false;
    bool m_landscape = false;
    bool m_haveOrientation = false;
    QWidget* m_side = nullptr;
    QPushButton* m_expandBtn = nullptr;
    QPushButton* m_devToggle = nullptr;
    QWidget* m_devPanel = nullptr;
    QTreeWidget* m_devTree = nullptr;
    QComboBox* m_connFilter = nullptr;
    QLabel* m_devStatus = nullptr;
};