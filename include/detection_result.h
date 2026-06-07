#pragma once

#include <QMetaType>
#include <QRectF>
#include <QString>
#include <QVector>

struct DetectionResult {
    QRectF normalizedBox;
    QString label;
    float confidence = 0.0f;
};

using DetectionResults = QVector<DetectionResult>;

Q_DECLARE_METATYPE(DetectionResult)
Q_DECLARE_METATYPE(DetectionResults)
