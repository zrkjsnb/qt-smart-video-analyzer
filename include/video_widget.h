#pragma once

#include "detection_result.h"

#include <QImage>
#include <QWidget>

class QStackedLayout;
struct VideoRenderState;

class VideoWidget : public QWidget {
    Q_OBJECT

public:
    explicit VideoWidget(QWidget *parent = nullptr);
    ~VideoWidget() override;

    QImage currentFrame() const;
    bool hardwareAccelerationEnabled() const;
    bool hasFrame() const;
    bool isSelected() const;

signals:
    void clicked();

public slots:
    void setFrame(const QImage &image, qint64 serial, double fps);
    void setDetections(const DetectionResults &detections);
    void setHardwareAccelerationEnabled(bool enabled);
    void setSelected(bool selected);
    void setStatusText(const QString &status);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void refreshSurface();

    VideoRenderState *m_state = nullptr;
    QStackedLayout *m_stack = nullptr;
    QWidget *m_rasterSurface = nullptr;
    QWidget *m_openGLSurface = nullptr;
    bool m_hardwareAccelerationEnabled = false;
};
