#pragma once

#include "detection_result.h"

#include <QImage>
#include <QString>

#include <memory>

class OnnxDetector {
public:
    OnnxDetector();
    ~OnnxDetector();

    OnnxDetector(const OnnxDetector &) = delete;
    OnnxDetector &operator=(const OnnxDetector &) = delete;

    bool open(const QString &modelPath, QString *errorMessage = nullptr);
    bool isReady() const;
    QString modelSummary() const;

    DetectionResults detect(const QImage &image,
                            float confidenceThreshold,
                            qint64 *elapsedMs = nullptr,
                            QString *errorMessage = nullptr);

private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};
