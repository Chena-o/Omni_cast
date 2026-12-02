#include "ScreenWidget.h"

#include "core/InputController.h"

#include <QPainter>
#include <QMouseEvent>
#include <QWheelEvent>

ScreenWidget::ScreenWidget(QWidget* parent) : QWidget(parent) {
    setMouseTracking(true);
    setMinimumSize(320, 480);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    // 键盘输入：画面区可聚焦。IME 默认关闭（安卓直通），鸿蒙窗口显式开启
    setFocusPolicy(Qt::StrongFocus);
    setAttribute(Qt::WA_InputMethodEnabled, false);
}

void ScreenWidget::setInputController(InputController* input) {
    m_input = input;
}

void ScreenWidget::setDeviceSize(int width, int height) {
    if (m_input) {
        m_input->setDeviceSize(width, height);
    }
    update();
}

QRect ScreenWidget::frameRect() const {
    if (m_frame.isNull() || m_frame.width() <= 0 || m_frame.height() <= 0) {
        return QRect();
    }
    const double sx = static_cast<double>(width()) / m_frame.width();
    const double sy = static_cast<double>(height()) / m_frame.height();
    const double s = qMin(sx, sy) * m_zoom;
    const QSize target(qRound(m_frame.width() * s), qRound(m_frame.height() * s));
    return QRect((width() - target.width()) / 2,
                 (height() - target.height()) / 2,
                 target.width(), target.height());
}

void ScreenWidget::zoomBy(double factor) {
    m_zoom = qBound(0.2, m_zoom * factor, 6.0);
    update();
}

// 键盘与输入法：交给投屏窗口映射到手机
void ScreenWidget::keyPressEvent(QKeyEvent* event) {
    emit keyCaptured(event);
}

void ScreenWidget::inputMethodEvent(QInputMethodEvent* event) {
    // PC 输入法提交的文本（拼音整句/中文字符）
    if (!event->commitString().isEmpty())
        emit textCommitted(event->commitString());
    event->accept();
}

QVariant ScreenWidget::inputMethodQuery(Qt::InputMethodQuery query) const {
    // 仅鸿蒙接受输入法（中文注入）；安卓关闭 IME，恢复键盘直通行为
    if (query == Qt::ImEnabled) return m_imeEnabled;
    return QWidget::inputMethodQuery(query);
}

void ScreenWidget::setImeEnabled(bool on) {
    m_imeEnabled = on;
    setAttribute(Qt::WA_InputMethodEnabled, on);
    update();
}

void ScreenWidget::wheelEvent(QWheelEvent* event) {
    if (m_frame.isNull()) return;
    const double step = event->angleDelta().y() > 0 ? 1.15 : 1.0 / 1.15;
    zoomBy(step);
    event->accept();
}

QPoint ScreenWidget::toDevice(const QPoint& widgetPos) const {
    const QRect r = frameRect();
    if (r.isEmpty()) {
        return QPoint(-1, -1);
    }
    const double s = static_cast<double>(r.width()) / m_frame.width();
    const int x = qRound((widgetPos.x() - r.x()) / s);
    const int y = qRound((widgetPos.y() - r.y()) / s);
    return QPoint(qBound(0, x, m_frame.width() - 1),
                  qBound(0, y, m_frame.height() - 1));
}

void ScreenWidget::setFrame(const QImage& frame) {
    m_frame = frame;
    emit frameShown(frame);
    update();
}

void ScreenWidget::paintEvent(QPaintEvent* event) {
    Q_UNUSED(event);
    QPainter p(this);
    p.fillRect(rect(), Qt::black);

    if (m_frame.isNull()) {
        p.setPen(Qt::gray);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("等待设备连接…"));
        return;
    }

    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(frameRect(), m_frame);
}

void ScreenWidget::mousePressEvent(QMouseEvent* event) {
    if (!m_input || event->button() != Qt::LeftButton || m_frame.isNull()) {
        return;
    }
    m_pressed = true;
    m_pressPos = event->pos();
    m_pressTime.restart();
}

void ScreenWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (!m_input || event->button() != Qt::LeftButton || !m_pressed) {
        return;
    }
    m_pressed = false;

    const QPoint delta = event->pos() - m_pressPos;
    const int threshold = 8;   // 位移阈值（px），小于视为点击
    if (delta.manhattanLength() <= threshold) {
        m_input->tap(toDevice(event->pos()));
    } else {
        // 滑动时长按实际手势时长，映射更自然
        const int duration = static_cast<int>(m_pressTime.elapsed());
        m_input->swipe(toDevice(m_pressPos), toDevice(event->pos()), duration);
    }
}