#pragma once

#include <QWidget>
#include <QImage>
#include <QElapsedTimer>

class InputController;

// 视频渲染控件：显示解码后的帧，并把鼠标事件换算为设备坐标转发给 InputController
class ScreenWidget : public QWidget {
    Q_OBJECT
public:
    explicit ScreenWidget(QWidget* parent = nullptr);

    void setInputController(InputController* input);
    void setFrame(const QImage& frame);
    // 是否接受电脑输入法（IME）：鸿蒙开（中文注入支持），安卓关（恢复键盘直通）
    void setImeEnabled(bool on);
    QSize frameSize() const { return m_frame.size(); }

    // 设备物理分辨率（传给 InputController 做坐标钳制）
    void setDeviceSize(int width, int height);

    void zoomBy(double factor);
    void zoomIn() { zoomBy(1.2); }
    void zoomOut() { zoomBy(1.0 / 1.2); }
    void resetZoom() { m_zoom = 1.0; update(); }

signals:
    void frameShown(const QImage& frame);
    void keyCaptured(QKeyEvent* event);        // 键盘事件 → 投屏窗口映射到手机
    void textCommitted(const QString& text);   // 输入法（IME）提交的文本（中文等）

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

private:
    // 画面在控件内的实际渲染区域（等比缩放 * 用户缩放 + 居中）
    QRect frameRect() const;
    // 控件坐标 → 设备物理像素坐标
    QPoint toDevice(const QPoint& widgetPos) const;

    QImage m_frame;
    InputController* m_input = nullptr;
    double m_zoom = 1.0;
    bool m_imeEnabled = false;

    // 按下位置与时间（用于区分点击与滑动、计算滑动时长）
    QPoint m_pressPos;
    QElapsedTimer m_pressTime;
    bool m_pressed = false;
};