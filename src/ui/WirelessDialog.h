#pragma once

#include <QDialog>

class QComboBox;
class QSpinBox;
class QLineEdit;
class QListWidget;
class QLabel;
class QPushButton;

// 鸿蒙无线投屏对话框：USB 一键切无线 / 手动 ip:port 连接 / 管理已保存目标
class WirelessDialog : public QDialog {
    Q_OBJECT
public:
    explicit WirelessDialog(QWidget* parent = nullptr);

private:
    void refreshUsbList();
    void refreshSavedList();
    void setBusy(bool busy);
    void doSwitch();
    void doManualConnect();
    void doForget();

    QComboBox* m_usbBox = nullptr;
    QSpinBox* m_portBox = nullptr;
    QPushButton* m_switchBtn = nullptr;
    QLineEdit* m_manualEdit = nullptr;
    QPushButton* m_manualBtn = nullptr;
    QListWidget* m_savedList = nullptr;
    QPushButton* m_forgetBtn = nullptr;
    QLabel* m_status = nullptr;
};