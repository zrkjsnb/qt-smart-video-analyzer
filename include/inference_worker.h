#pragma once

#include "detection_result.h"
#include "onnx_detector.h"

#include <QImage>
#include <QObject>

class InferenceWorker : public QObject {
    Q_OBJECT

public:
    explicit InferenceWorker(QObject *parent = nullptr);

public slots:
    void runInference(const QImage &frame,
                      const QString &modelPath,
                      float confidenceThreshold,
                      int inferenceIntervalMs);

signals:
    void inferenceFinished(const DetectionResults &detections,
                           const QString &mode,
                           qint64 elapsedMs,
                           int detectionCount,
                           const QString &detail,
                           const QString &status,
                           bool hasDetections);

private:
    DetectionResults fallbackDetections() const;

    OnnxDetector m_detector;
};
