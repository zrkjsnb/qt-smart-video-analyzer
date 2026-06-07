#include "stream_worker.h"

#include "inference_worker.h"
#include "source_paths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QRectF>
#include <QThread>
#include <QtMath>

namespace {

constexpr int kNetworkOpenTimeoutMs = 5000;
constexpr int kNetworkReadTimeoutMs = 500;
constexpr int kMaxReconnectAttempts = 3;

} // namespace

StreamWorker::StreamWorker(QString source, AnalysisOptions analysisOptions, QObject *parent)
    : QObject(parent),
      m_source(source.trimmed().isEmpty() ? defaultSampleVideoPath() : source.trimmed()),
      m_analysisOptions(analysisOptions) {
    m_analysisOptions.confidenceThreshold = qBound(0.05f, m_analysisOptions.confidenceThreshold, 0.95f);
    m_analysisOptions.inferenceIntervalMs = qBound(50, m_analysisOptions.inferenceIntervalMs, 5000);
}

void StreamWorker::start() {
    if (m_running) {
        return;
    }

    m_running = true;
    m_serial = 0;
    m_fps = 0.0;
    m_frameCountForFps = 0;
    m_reconnectAttempts = 0;
    m_lowLatencyMode = isNetworkSource();
    m_inferenceInFlight = false;
    m_lastDetections.clear();
    m_stopRequested.store(false, std::memory_order_relaxed);
    m_decoder.clearInterrupt();
    m_elapsed.restart();
    m_fpsTimer.restart();
    m_inferenceTimer.invalidate();
    startInferenceThread();

    if (!m_timer) {
        m_timer = new QTimer(this);
        connect(m_timer, &QTimer::timeout, this, &StreamWorker::produceFrame);
    }

    m_usingDecoder = openVideoSource();
    if (m_usingDecoder) {
        emit statusChanged(QStringLiteral("Playing %1 %2x%3 @ %4 FPS%5")
                               .arg(displayNameForVideoSource(m_source))
                               .arg(m_decoder.width())
                               .arg(m_decoder.height())
                               .arg(m_decoder.fps(), 0, 'f', 1)
                               .arg(m_lowLatencyMode ? QStringLiteral(" low-latency") : QString()));
        m_timer->start(playbackIntervalMs());
        return;
    }

    emit statusChanged(QStringLiteral("Playing synthetic stream"));
    m_timer->start(33);
}

void StreamWorker::requestStop() {
    m_stopRequested.store(true, std::memory_order_relaxed);
    m_decoder.requestInterrupt();
}

void StreamWorker::stop() {
    requestStop();

    if (!m_running) {
        emit finished();
        return;
    }

    m_running = false;

    if (m_timer) {
        m_timer->stop();
    }

    m_decoder.close();
    m_usingDecoder = false;
    stopInferenceThread();

    emit statusChanged(QStringLiteral("Stopped"));
    emit finished();
}

void StreamWorker::updateAnalysisOptions(const AnalysisOptions &analysisOptions) {
    m_analysisOptions.aiEnabled = analysisOptions.aiEnabled;
    m_analysisOptions.confidenceThreshold = qBound(0.05f, analysisOptions.confidenceThreshold, 0.95f);
    m_analysisOptions.inferenceIntervalMs = qBound(50, analysisOptions.inferenceIntervalMs, 5000);

    if (!m_analysisOptions.aiEnabled) {
        m_lastDetections.clear();
        emit detectionsReady({});
        emit inferenceStatsChanged(QStringLiteral("Disabled"), -1, 0, QStringLiteral("runtime off"));
        return;
    }

    emit inferenceStatsChanged(QStringLiteral("Ready"),
                               -1,
                               m_lastDetections.size(),
                               QStringLiteral("conf>%1 interval=%2ms")
                                   .arg(m_analysisOptions.confidenceThreshold, 0, 'f', 2)
                                   .arg(m_analysisOptions.inferenceIntervalMs));
}

void StreamWorker::produceFrame() {
    if (!m_running || m_stopRequested.load(std::memory_order_relaxed)) {
        return;
    }

    ++m_serial;
    ++m_frameCountForFps;

    if (m_fpsTimer.elapsed() >= 1000) {
        m_fps = m_frameCountForFps * 1000.0 / m_fpsTimer.elapsed();
        m_frameCountForFps = 0;
        m_fpsTimer.restart();
    }

    const QImage image = m_usingDecoder ? makeDecodedFrame() : makeSyntheticFrame();
    if (m_stopRequested.load(std::memory_order_relaxed)) {
        return;
    }
    emit frameReady(image, m_serial, m_fps);
    emit detectionsReady(analyzeFrame(image));
}

void StreamWorker::handleInferenceFinished(const DetectionResults &detections,
                                           const QString &mode,
                                           qint64 elapsedMs,
                                           int detectionCount,
                                           const QString &detail,
                                           const QString &status,
                                           bool hasDetections) {
    m_inferenceInFlight = false;

    if (!status.isEmpty()) {
        emit statusChanged(status);
    }

    if (hasDetections) {
        m_lastDetections = detections;
        emit detectionsReady(m_lastDetections);
    }

    emit inferenceStatsChanged(mode, elapsedMs, detectionCount, detail);
}

FfmpegDecoder::OpenOptions StreamWorker::decoderOptions() const {
    FfmpegDecoder::OpenOptions options;
    if (isNetworkSource()) {
        options.enableNetworkTuning = true;
        options.openTimeoutMs = kNetworkOpenTimeoutMs;
        options.readTimeoutMs = kNetworkReadTimeoutMs;
        options.analyzeDurationUs = 0;
        options.probeSizeBytes = 32768;
        options.maxDelayUs = 100000;
        options.socketBufferSizeBytes = 1048576;
        options.rtspTransport = QStringLiteral("tcp");
    }
    return options;
}

bool StreamWorker::isNetworkSource() const {
    return isNetworkVideoSource(m_source);
}

int StreamWorker::playbackIntervalMs() const {
    if (m_lowLatencyMode) {
        return 0;
    }

    if (m_decoder.fps() > 1.0) {
        return qBound(15, static_cast<int>(1000.0 / m_decoder.fps()), 100);
    }

    return 40;
}

void StreamWorker::startInferenceThread() {
    if (m_inferenceThread) {
        return;
    }

    m_inferenceThread = new QThread(this);
    m_inferenceWorker = new InferenceWorker();
    m_inferenceWorker->moveToThread(m_inferenceThread);

    connect(this, &StreamWorker::inferenceRequested,
            m_inferenceWorker, &InferenceWorker::runInference,
            Qt::QueuedConnection);
    connect(m_inferenceWorker, &InferenceWorker::inferenceFinished,
            this, &StreamWorker::handleInferenceFinished,
            Qt::QueuedConnection);
    connect(m_inferenceThread, &QThread::finished,
            m_inferenceWorker, &QObject::deleteLater);

    m_inferenceThread->start();
}

void StreamWorker::stopInferenceThread() {
    if (!m_inferenceThread) {
        m_inferenceWorker = nullptr;
        return;
    }

    m_inferenceThread->quit();
    if (!m_inferenceThread->wait(1500)) {
        m_inferenceThread->terminate();
        m_inferenceThread->wait(500);
    }

    m_inferenceThread->deleteLater();
    m_inferenceThread = nullptr;
    m_inferenceWorker = nullptr;
    m_inferenceInFlight = false;
}

bool StreamWorker::openVideoSource() {
    if (!isNetworkSource() && !QFileInfo::exists(m_source)) {
        emit statusChanged(QStringLiteral("Source not found, fallback synthetic"));
        return false;
    }

    if (isNetworkSource()) {
        emit statusChanged(QStringLiteral("Opening network stream via TCP, low-latency mode"));
    }

    QString error;
    if (!m_decoder.open(m_source, decoderOptions(), &error)) {
        emit statusChanged(QStringLiteral("Open source failed: %1").arg(error));
        return false;
    }

    return true;
}

QImage StreamWorker::makeDecodedFrame() {
    QImage image;
    QString error;
    if (m_decoder.readFrame(&image, &error)) {
        return image;
    }

    if (m_decoder.isEndOfStream()) {
        if (m_decoder.open(m_source, decoderOptions(), &error) && m_decoder.readFrame(&image, &error)) {
            return image;
        }
    }

    if (isNetworkSource() && tryReconnect(&error) && m_decoder.readFrame(&image, &error)) {
        return image;
    }

    m_usingDecoder = false;
    emit statusChanged(QStringLiteral("Decode failed, fallback synthetic: %1").arg(error));
    return makeSyntheticFrame();
}

bool StreamWorker::tryReconnect(QString *errorMessage) {
    if (m_stopRequested.load(std::memory_order_relaxed)) {
        return false;
    }

    while (m_reconnectAttempts < kMaxReconnectAttempts &&
           !m_stopRequested.load(std::memory_order_relaxed)) {
        ++m_reconnectAttempts;
        emit statusChanged(QStringLiteral("Network stream lost, reconnecting %1/%2")
                               .arg(m_reconnectAttempts)
                               .arg(kMaxReconnectAttempts));

        m_decoder.close();
        m_decoder.clearInterrupt();

        QString error;
        if (m_decoder.open(m_source, decoderOptions(), &error)) {
            emit statusChanged(QStringLiteral("Reconnected %1 %2x%3 @ %4 FPS")
                                   .arg(displayNameForVideoSource(m_source))
                                   .arg(m_decoder.width())
                                   .arg(m_decoder.height())
                                   .arg(m_decoder.fps(), 0, 'f', 1));
            if (errorMessage) {
                errorMessage->clear();
            }
            return true;
        }

        if (errorMessage) {
            *errorMessage = error;
        }
    }

    return false;
}

QImage StreamWorker::makeSyntheticFrame() const {
    constexpr int width = 960;
    constexpr int height = 540;
    QImage image(width, height, QImage::Format_RGB888);

    for (int y = 0; y < height; ++y) {
        auto *line = reinterpret_cast<uchar *>(image.scanLine(y));
        for (int x = 0; x < width; ++x) {
            const QColor c = colorForPosition(x, y);
            line[x * 3 + 0] = static_cast<uchar>(c.red());
            line[x * 3 + 1] = static_cast<uchar>(c.green());
            line[x * 3 + 2] = static_cast<uchar>(c.blue());
        }
    }

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const int t = static_cast<int>((m_elapsed.elapsed() / 8) % width);
    const QRect objectRect((t + 120) % width, height / 2 - 70, 160, 120);

    painter.setPen(QPen(QColor(42, 220, 130), 4));
    painter.setBrush(QColor(42, 220, 130, 50));
    painter.drawRoundedRect(objectRect, 8, 8);

    painter.setPen(QColor(255, 255, 255));
    painter.setFont(QFont(QStringLiteral("Consolas"), 20, QFont::Bold));
    painter.drawText(32, 48, QStringLiteral("Synthetic camera feed"));
    painter.setFont(QFont(QStringLiteral("Consolas"), 16));
    painter.drawText(32, 82, QStringLiteral("Frame %1").arg(m_serial));

    return image;
}

DetectionResults StreamWorker::analyzeFrame(const QImage &image) {
    if (image.isNull()) {
        return {};
    }

    if (!m_usingDecoder) {
        const DetectionResults detections = syntheticDetections();
        if (m_serial % 30 == 0) {
            emit inferenceStatsChanged(QStringLiteral("Synthetic"), 0, detections.size(), QStringLiteral("rule"));
        }
        return detections;
    }

    if (!m_analysisOptions.aiEnabled) {
        m_lastDetections.clear();
        if (m_serial % 30 == 0) {
            emit inferenceStatsChanged(QStringLiteral("Disabled"), -1, 0, QStringLiteral("manual off"));
        }
        return {};
    }

    const bool shouldRunInference = m_lastDetections.isEmpty() ||
                                    !m_inferenceTimer.isValid() ||
                                    m_inferenceTimer.elapsed() >= m_analysisOptions.inferenceIntervalMs;

    if (shouldRunInference && !m_inferenceInFlight) {
        startAsyncInference(image);
    }

    return m_lastDetections;
}

void StreamWorker::startAsyncInference(const QImage &image) {
    if (!m_inferenceThread) {
        startInferenceThread();
    }

    m_inferenceInFlight = true;
    m_inferenceTimer.restart();
    emit inferenceRequested(image.copy(),
                            defaultModelPath(),
                            m_analysisOptions.confidenceThreshold,
                            m_analysisOptions.inferenceIntervalMs);
}

DetectionResults StreamWorker::syntheticDetections() const {
    constexpr double width = 960.0;
    constexpr double height = 540.0;
    const double t = static_cast<double>((m_elapsed.elapsed() / 8) % static_cast<int>(width));
    const double x = std::fmod(t + 120.0, width);

    DetectionResult target;
    target.normalizedBox = QRectF(x / width, (height / 2.0 - 70.0) / height, 160.0 / width, 120.0 / height);
    target.label = QStringLiteral("moving-target");
    target.confidence = 0.91f;
    return {target};
}

QString StreamWorker::defaultModelPath() const {
    QDir appDir(QCoreApplication::applicationDirPath());
    return QDir::cleanPath(appDir.absoluteFilePath(QStringLiteral("../resources/models/yolov8n.onnx")));
}

QColor StreamWorker::colorForPosition(int x, int y) const {
    const double t = m_elapsed.elapsed() / 1000.0;
    const int r = static_cast<int>(90 + 70 * qSin((x * 0.010) + t));
    const int g = static_cast<int>(95 + 80 * qSin((y * 0.012) + t * 0.8));
    const int b = static_cast<int>(120 + 70 * qSin(((x + y) * 0.006) + t * 1.2));
    return QColor(qBound(0, r, 255), qBound(0, g, 255), qBound(0, b, 255));
}
