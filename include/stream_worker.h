#pragma once

#include "detection_result.h"
#include "ffmpeg_decoder.h"

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QTimer>

#include <atomic>

class InferenceWorker;
class QThread;

class StreamWorker : public QObject {
    Q_OBJECT

public:
    struct AnalysisOptions {
        AnalysisOptions()
            : aiEnabled(true),
              confidenceThreshold(0.25f),
              inferenceIntervalMs(200) {}

        bool aiEnabled;
        float confidenceThreshold;
        int inferenceIntervalMs;
    };

    explicit StreamWorker(QString source = QString(),
                          AnalysisOptions analysisOptions = AnalysisOptions(),
                          QObject *parent = nullptr);

public slots:
    void requestStop();
    void start();
    void stop();
    void updateAnalysisOptions(const AnalysisOptions &analysisOptions);

signals:
    void frameReady(const QImage &image, qint64 serial, double fps);
    void detectionsReady(const DetectionResults &detections);
    void inferenceStatsChanged(const QString &mode, qint64 elapsedMs, int detectionCount, const QString &detail);
    void inferenceRequested(const QImage &frame, const QString &modelPath, float confidenceThreshold, int inferenceIntervalMs);
    void statusChanged(const QString &status);
    void finished();

private slots:
    void produceFrame();
    void handleInferenceFinished(const DetectionResults &detections,
                                 const QString &mode,
                                 qint64 elapsedMs,
                                 int detectionCount,
                                 const QString &detail,
                                 const QString &status,
                                 bool hasDetections);

private:
    FfmpegDecoder::OpenOptions decoderOptions() const;
    bool isNetworkSource() const;
    int playbackIntervalMs() const;
    void startInferenceThread();
    void stopInferenceThread();
    bool openVideoSource();
    bool tryReconnect(QString *errorMessage);
    QImage makeDecodedFrame();
    QImage makeSyntheticFrame() const;
    DetectionResults analyzeFrame(const QImage &image);
    void startAsyncInference(const QImage &image);
    DetectionResults syntheticDetections() const;
    QString defaultModelPath() const;
    QColor colorForPosition(int x, int y) const;

    FfmpegDecoder m_decoder;
    QTimer *m_timer = nullptr;
    QString m_source;
    AnalysisOptions m_analysisOptions;
    QElapsedTimer m_elapsed;
    QElapsedTimer m_fpsTimer;
    QElapsedTimer m_inferenceTimer;
    QThread *m_inferenceThread = nullptr;
    InferenceWorker *m_inferenceWorker = nullptr;
    DetectionResults m_lastDetections;
    int m_frameCountForFps = 0;
    int m_reconnectAttempts = 0;
    qint64 m_serial = 0;
    double m_fps = 0.0;
    std::atomic_bool m_stopRequested{false};
    bool m_running = false;
    bool m_usingDecoder = false;
    bool m_lowLatencyMode = false;
    bool m_inferenceInFlight = false;
};
