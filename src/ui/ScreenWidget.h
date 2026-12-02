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
    QSize frameSize() const { return m_frame.size(); }

    // 设备物理分辨率（传给 InputController 做坐标钳制）
    void setDeviceSize(int width, int height);

    void zoomBy(double factor);
    void zoomIn() { zoomBy(1.2); }
    void zoomOut() { zoomBy(1.0 / 1.2); }
    void resetZoom() { m_zoom = 1.0; update(); }

signals:
    void frameShown(const QImage& frame);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    // 画面在控件内的实际渲染区域（等比缩放 * 用户缩放 + 居中）
    QRect frameRect() const;
    // 控件坐标 → 设备物理像素坐标
    QPoint toDevice(const QPoint& widgetPos) const;

    QImage m_frame;
    InputController* m_input = nullptr;
    double m_zoom = 1.0;

    // 按下位置与时间（用于区分点击与滑动、计算滑动时长）
    QPoint m_pressPos;
    QElapsedTimer m_pressTime;
    bool m_pressed = false;
};