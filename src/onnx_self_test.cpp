#include "ffmpeg_decoder.h"
#include "onnx_detector.h"
#include "source_paths.h"

#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QPainter>

#include <iostream>

namespace {

QString defaultModelPath() {
    QDir appDir(QCoreApplication::applicationDirPath());
    return QDir::cleanPath(appDir.absoluteFilePath(QStringLiteral("../resources/models/yolov8n.onnx")));
}

bool loadImageOrFirstVideoFrame(const QString &source, QImage *image, QString *errorMessage) {
    QImageReader reader(source);
    if (reader.canRead()) {
        *image = reader.read();
        if (!image->isNull()) {
            return true;
        }
    }

    FfmpegDecoder decoder;
    if (!decoder.open(source, {}, errorMessage)) {
        return false;
    }

    if (!decoder.readFrame(image, errorMessage)) {
        return false;
    }

    return !image->isNull();
}

QString defaultOutputPath() {
    QDir appDir(QCoreApplication::applicationDirPath());
    QDir outputDir(QDir::cleanPath(appDir.absoluteFilePath(QStringLiteral("../captures"))));
    if (!outputDir.exists()) {
        outputDir.mkpath(QStringLiteral("."));
    }
    return outputDir.absoluteFilePath(QStringLiteral("onnx_self_test_result.png"));
}

bool saveVisualization(const QImage &source, const DetectionResults &detections, const QString &outputPath) {
    QImage canvas = source.convertToFormat(QImage::Format_RGB32);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setFont(QFont(QStringLiteral("Consolas"), 16, QFont::Bold));

    for (const DetectionResult &detection : detections) {
        const QRectF n = detection.normalizedBox.normalized().intersected(QRectF(0.0, 0.0, 1.0, 1.0));
        const QRectF box(n.left() * canvas.width(),
                         n.top() * canvas.height(),
                         n.width() * canvas.width(),
                         n.height() * canvas.height());
        painter.setPen(QPen(QColor(37, 220, 130), 4));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box, 6, 6);

        const QString label = QStringLiteral("%1 %2%")
                                  .arg(detection.label)
                                  .arg(static_cast<int>(detection.confidence * 100.0f));
        const QRect textBounds = painter.fontMetrics().boundingRect(label).adjusted(-8, -4, 8, 4);
        const double labelX = qBound(0.0, box.left(), static_cast<double>(canvas.width() - textBounds.width()));
        const double labelY = qMax(0.0, box.top() - textBounds.height() - 2.0);
        const QRectF background(labelX, labelY, textBounds.width(), textBounds.height());
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(37, 220, 130, 220));
        painter.drawRoundedRect(background, 4, 4);
        painter.setPen(QColor(8, 18, 14));
        painter.drawText(background.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft, label);
    }

    return canvas.save(outputPath);
}

} // namespace

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);

    const QString source = argc >= 2 ? QString::fromLocal8Bit(argv[1]) : defaultSampleVideoPath();
    const QString modelPath = argc >= 3 ? QString::fromLocal8Bit(argv[2]) : defaultModelPath();
    const QString outputPath = argc >= 4 ? QString::fromLocal8Bit(argv[3]) : defaultOutputPath();

    QImage image;
    QString error;
    if (!loadImageOrFirstVideoFrame(source, &image, &error)) {
        std::cerr << "Load source failed: " << error.toLocal8Bit().constData() << "\n";
        return 1;
    }

    OnnxDetector detector;
    if (!detector.open(modelPath, &error)) {
        std::cerr << "Open ONNX model failed: " << error.toLocal8Bit().constData() << "\n";
        return 2;
    }

    qint64 elapsedMs = 0;
    const DetectionResults detections = detector.detect(image, 0.25f, &elapsedMs, &error);
    if (!error.isEmpty()) {
        std::cerr << "ONNX inference failed: " << error.toLocal8Bit().constData() << "\n";
        return 3;
    }

    std::cout << "ONNX self-test OK\n";
    std::cout << "Source frame: " << image.width() << "x" << image.height() << "\n";
    std::cout << detector.modelSummary().toLocal8Bit().constData() << "\n";
    std::cout << "Inference elapsed: " << elapsedMs << " ms\n";
    std::cout << "Detections: " << detections.size() << "\n";
    for (int i = 0; i < detections.size(); ++i) {
        const DetectionResult &d = detections[i];
        std::cout << "  [" << i << "] "
                  << d.label.toLocal8Bit().constData()
                  << " score=" << d.confidence
                  << " box=(" << d.normalizedBox.x()
                  << "," << d.normalizedBox.y()
                  << "," << d.normalizedBox.width()
                  << "," << d.normalizedBox.height()
                  << ")\n";
    }

    if (saveVisualization(image, detections, outputPath)) {
        std::cout << "Visualization saved: " << outputPath.toLocal8Bit().constData() << "\n";
    } else {
        std::cerr << "Visualization save failed: " << outputPath.toLocal8Bit().constData() << "\n";
    }

    return 0;
}
