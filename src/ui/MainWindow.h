#pragma once

#include <QObject>
#include <QMap>
#include <QSet>
#include <QString>

class MirrorWindow;
class QTreeWidget;
class QComboBox;
class QCheckBox;
class QLabel;
class QWidget;
struct DeviceInfo;

// 多设备投屏控制器（后台单例）：热插拔自动投屏、投屏窗口生命周期管理。
// 界面已集成到 MirrorWindow 侧栏；无设备连接时显示兜底窗口。
class MainWindow : public QObject {
    Q_OBJECT
public:
    static MainWindow* instance();
    explicit MainWindow(QObject* parent = nullptr);
    ~MainWindow() override;

    bool autoMirror() const { return m_autoMirror; }
    void setAutoMirror(bool on) { m_autoMirror = on; }

    void openDevice(const DeviceInfo& info);
    void closeDevice(const QString& serial);
    void requestStopAll();
    void syncDevices();

private:
    void buildFallbackUi();
    void updateFallback(const QList<DeviceInfo>& devs);
    void showFallback(bool show);

protected:
    bool eventFilter(QObject* obj, QEvent* event) override;

    bool m_autoMirror = false;   // 默认不自动投屏，由设备列表点击打开
    bool m_startup = true;       // 启动阶段：仅记录已有设备，不自动投屏
    QMap<QString, MirrorWindow*> m_mirrors;
    QSet<QString> m_known;

    QWidget* m_fallback = nullptr;
    QTreeWidget* m_tree = nullptr;
    QComboBox* m_connFilter = nullptr;
    QCheckBox* m_auto = nullptr;
    QLabel* m_status = nullptr;
    class QSystemTrayIcon* m_tray = nullptr;
};
