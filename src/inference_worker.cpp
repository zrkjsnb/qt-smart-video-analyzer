#include "inference_worker.h"

#include <QRectF>

InferenceWorker::InferenceWorker(QObject *parent)
    : QObject(parent) {}

void InferenceWorker::runInference(const QImage &frame,
                                   const QString &modelPath,
                                   float confidenceThreshold,
                                   int inferenceIntervalMs) {
    if (frame.isNull()) {
        emit inferenceFinished({}, QStringLiteral("ONNX"), -1, 0, QStringLiteral("empty frame"), QString(), false);
        return;
    }

    QString status;
    if (!m_detector.isReady()) {
        QString error;
        if (!m_detector.open(modelPath, &error)) {
            const DetectionResults fallback = fallbackDetections();
            emit inferenceFinished(fallback,
                                   QStringLiteral("Fallback"),
                                   -1,
                                   fallback.size(),
                                   QStringLiteral("model unavailable"),
                                   QStringLiteral("ONNX unavailable, fallback ROI: %1").arg(error),
                                   true);
            return;
        }
        status = m_detector.modelSummary();
    }

    qint64 elapsedMs = 0;
    QString error;
    const DetectionResults detections = m_detector.detect(frame, confidenceThreshold, &elapsedMs, &error);
    if (error.isEmpty()) {
        emit inferenceFinished(detections,
                               QStringLiteral("ONNX"),
                               elapsedMs,
                               detections.size(),
                               QStringLiteral("async yolov8n conf>%1 interval=%2ms")
                                   .arg(confidenceThreshold, 0, 'f', 2)
                                   .arg(inferenceIntervalMs),
                               status,
                               true);
        return;
    }

    const DetectionResults fallback = fallbackDetections();
    emit inferenceFinished(fallback,
                           QStringLiteral("Fallback"),
                           elapsedMs,
                           fallback.size(),
                           QStringLiteral("inference failed"),
                           QStringLiteral("ONNX inference failed, fallback ROI: %1").arg(error),
                           true);
}

DetectionResults InferenceWorker::fallbackDetections() const {
    DetectionResult roi;
    roi.normalizedBox = QRectF(0.35, 0.30, 0.30, 0.35);
    roi.label = QStringLiteral("ROI");
    roi.confidence = 0.62f;
    return {roi};
}
