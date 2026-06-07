#include "video_widget.h"

#include <QEvent>
#include <QFontMetrics>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPaintEvent>
#include <QStackedLayout>

struct VideoRenderState {
    QImage frame;
    DetectionResults detections;
    qint64 serial = 0;
    double fps = 0.0;
    bool selected = false;
    QString statusText = QStringLiteral("空闲");
};

namespace {

QRect targetRectForImage(const QRect &bounds, const QImage &frame) {
    if (frame.isNull()) {
        return {};
    }

    const QSize scaled = frame.size().scaled(bounds.size(), Qt::KeepAspectRatio);
    const QPoint topLeft(bounds.left() + (bounds.width() - scaled.width()) / 2,
                         bounds.top() + (bounds.height() - scaled.height()) / 2);
    return QRect(topLeft, scaled);
}

void paintVideoSurface(QPainter &painter, const QRect &bounds, const VideoRenderState &state, const QString &backendName) {
    painter.fillRect(bounds, QColor(16, 20, 28));

    if (!state.frame.isNull()) {
        const QRect imageRect = targetRectForImage(bounds, state.frame);
        painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
        painter.drawImage(imageRect, state.frame);

        painter.setRenderHint(QPainter::Antialiasing, true);
        for (const DetectionResult &detection : state.detections) {
            const QRectF normalized = detection.normalizedBox.normalized().intersected(QRectF(0.0, 0.0, 1.0, 1.0));
            if (normalized.isEmpty()) {
                continue;
            }

            const QRectF box(imageRect.left() + normalized.left() * imageRect.width(),
                             imageRect.top() + normalized.top() * imageRect.height(),
                             normalized.width() * imageRect.width(),
                             normalized.height() * imageRect.height());

            painter.setPen(QPen(QColor(37, 220, 130), 3));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(box, 4, 4);

            const QString label = QStringLiteral("%1 %2%")
                                      .arg(detection.label)
                                      .arg(static_cast<int>(detection.confidence * 100.0f));
            const QRect labelRect = painter.fontMetrics().boundingRect(label).adjusted(-8, -4, 8, 4);
            const QRectF labelBackground(box.left(),
                                         qMax(0.0, box.top() - labelRect.height() - 2.0),
                                         labelRect.width(),
                                         labelRect.height());

            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(37, 220, 130, 210));
            painter.drawRoundedRect(labelBackground, 4, 4);
            painter.setPen(QColor(8, 18, 14));
            painter.drawText(labelBackground.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
        }
    } else {
        painter.setPen(QColor(180, 190, 205));
        painter.drawText(bounds, Qt::AlignCenter, QStringLiteral("暂无视频帧"));
    }

    const QString overlay = QStringLiteral("状态: %1   帧: %2   FPS: %3   渲染: %4")
                                .arg(state.statusText)
                                .arg(state.serial)
                                .arg(state.fps, 0, 'f', 1)
                                .arg(backendName);

    const QRect overlayRect(bounds.left() + 12, bounds.top() + 12, bounds.width() - 24, 30);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 150));
    painter.drawRoundedRect(overlayRect, 4, 4);

    painter.setPen(QColor(240, 245, 255));
    const QRect textRect = overlayRect.adjusted(10, 0, -10, 0);
    const QString displayText = painter.fontMetrics().elidedText(overlay, Qt::ElideRight, textRect.width());
    painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, displayText);

    const QColor borderColor = state.selected ? QColor(38, 132, 255) : QColor(47, 55, 68);
    const int borderWidth = state.selected ? 4 : 1;
    painter.setPen(QPen(borderColor, borderWidth));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(bounds.adjusted(borderWidth / 2, borderWidth / 2, -borderWidth / 2 - 1, -borderWidth / 2 - 1));
}

class RasterVideoSurface final : public QWidget {
public:
    explicit RasterVideoSurface(VideoRenderState *state, QWidget *parent = nullptr)
        : QWidget(parent), m_state(state) {
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        Q_UNUSED(event);
        QPainter painter(this);
        paintVideoSurface(painter, rect(), *m_state, QStringLiteral("软件"));
    }

private:
    VideoRenderState *m_state = nullptr;
};

class OpenGLVideoSurface final : public QOpenGLWidget {
public:
    explicit OpenGLVideoSurface(VideoRenderState *state, QWidget *parent = nullptr)
        : QOpenGLWidget(parent), m_state(state) {
        setUpdateBehavior(QOpenGLWidget::PartialUpdate);
    }

protected:
    void paintGL() override {
        QPainter painter(this);
        paintVideoSurface(painter, rect(), *m_state, QStringLiteral("OpenGL"));
    }

private:
    VideoRenderState *m_state = nullptr;
};

} // namespace

VideoWidget::VideoWidget(QWidget *parent)
    : QWidget(parent), m_state(new VideoRenderState) {
    setMinimumSize(320, 180);
    setCursor(Qt::PointingHandCursor);

    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(0, 0, 0, 0);
    m_stack->setStackingMode(QStackedLayout::StackOne);

    m_rasterSurface = new RasterVideoSurface(m_state, this);
    m_openGLSurface = new OpenGLVideoSurface(m_state, this);
    m_rasterSurface->setCursor(Qt::PointingHandCursor);
    m_openGLSurface->setCursor(Qt::PointingHandCursor);
    m_rasterSurface->installEventFilter(this);
    m_openGLSurface->installEventFilter(this);

    m_stack->addWidget(m_rasterSurface);
    m_stack->addWidget(m_openGLSurface);
    refreshSurface();
}

VideoWidget::~VideoWidget() {
    delete m_state;
}

QImage VideoWidget::currentFrame() const {
    return m_state ? m_state->frame : QImage();
}

bool VideoWidget::hardwareAccelerationEnabled() const {
    return m_hardwareAccelerationEnabled;
}

bool VideoWidget::hasFrame() const {
    return m_state && !m_state->frame.isNull();
}

bool VideoWidget::isSelected() const {
    return m_state && m_state->selected;
}

void VideoWidget::setFrame(const QImage &image, qint64 serial, double fps) {
    m_state->frame = image;
    m_state->serial = serial;
    m_state->fps = fps;
    refreshSurface();
}

void VideoWidget::setDetections(const DetectionResults &detections) {
    m_state->detections = detections;
    refreshSurface();
}

void VideoWidget::setHardwareAccelerationEnabled(bool enabled) {
    if (m_hardwareAccelerationEnabled == enabled) {
        return;
    }

    m_hardwareAccelerationEnabled = enabled;
    refreshSurface();
}

void VideoWidget::setSelected(bool selected) {
    if (m_state->selected == selected) {
        return;
    }

    m_state->selected = selected;
    refreshSurface();
}

void VideoWidget::setStatusText(const QString &status) {
    m_state->statusText = status;
    refreshSurface();
}

bool VideoWidget::eventFilter(QObject *watched, QEvent *event) {
    if ((watched == m_rasterSurface || watched == m_openGLSurface) && event->type() == QEvent::MouseButtonPress) {
        auto *mouseEvent = static_cast<QMouseEvent *>(event);
        if (mouseEvent->button() == Qt::LeftButton) {
            emit clicked();
        }
    }
    return QWidget::eventFilter(watched, event);
}

void VideoWidget::refreshSurface() {
    if (!m_stack || !m_rasterSurface || !m_openGLSurface) {
        return;
    }

    QWidget *activeSurface = m_hardwareAccelerationEnabled ? m_openGLSurface : m_rasterSurface;
    if (m_stack->currentWidget() != activeSurface) {
        m_stack->setCurrentWidget(activeSurface);
    }

    activeSurface->update();
}
