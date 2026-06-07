#pragma once

#include "detection_result.h"

#include <array>

#include <QMainWindow>
#include <QPointer>
#include <QSize>

class QGridLayout;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QProcess;
class QPushButton;
class QComboBox;
class QSpinBox;
class QThread;
class VideoWidget;
class StreamWorker;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void browseSource();
    void clearEvents();
    void openLogsDirectory();
    void startCameraStream();
    void stopCameraStream();
    void useCameraRtspSource();
    void saveSnapshot();
    void selectChannel(int channelIndex);
    void switchToSingleView();
    void switchToQuadView();
    void startStream();
    void stopStream();
    void updateStatus(const QString &status);

private:
    enum class ViewMode {
        Single,
        Quad
    };

    void setupUi();
    QString capturesDir() const;
    QString logsDir() const;
    QString detectionLogPath() const;
    QString projectRootDir() const;
    QString ffmpegExePath() const;
    QString mediamtxExePath() const;
    QString mediamtxConfigPath() const;
    QString cameraDeviceName() const;
    QString cameraVideoSize() const;
    QString cameraPixelFormat() const;
    int cameraFramerate() const;
    VideoWidget *selectedVideoWidget() const;
    void applyViewMode();
    void handleWorkerFinished(int channelIndex);
    void appendDetectionEvents(int channelIndex, const DetectionResults &detections);
    void resetChannelStats(int channelIndex);
    void updateMonitorRow(int channelIndex);
    void updateAllMonitorRows();
    void startRtspServerProcess();
    void startCameraPushProcess();
    void consumeProcessOutput(QProcess *process, const QString &sourceName);
    void stopProcess(QProcess *&process, int timeoutMs);
    void updateCameraStreamUi();
    void updateCameraDiagnosticsLabel();
    bool isChannelStreaming(int channelIndex) const;
    void stopChannel(int channelIndex);
    void setStreamingUiState(bool streaming);
    void applyCurrentAnalysisOptionsToWorker();

    std::array<VideoWidget *, 4> m_videoWidgets{};
    std::array<QString, 4> m_channelSources{};
    std::array<QString, 4> m_channelInferenceStats{};
    std::array<QString, 4> m_channelInferenceModes{};
    std::array<bool, 4> m_channelAiEnabled{};
    std::array<double, 4> m_channelConfidenceThresholds{};
    std::array<int, 4> m_channelInferenceIntervalsMs{};
    std::array<qint64, 4> m_channelLastEventMs{};
    std::array<qint64, 4> m_channelFrameSerials{};
    std::array<qint64, 4> m_channelInferenceElapsedMs{};
    std::array<int, 4> m_channelDetectionCounts{};
    std::array<int, 4> m_channelEventCounts{};
    std::array<double, 4> m_channelFps{};
    std::array<QSize, 4> m_channelFrameSizes{};
    std::array<QPointer<QThread>, 4> m_streamThreads{};
    std::array<QPointer<StreamWorker>, 4> m_workers{};
    QGridLayout *m_videoGridLayout = nullptr;
    QGridLayout *m_monitorGridLayout = nullptr;
    std::array<QLabel *, 4> m_monitorLabels{};
    QLabel *m_statusLabel = nullptr;
    QLabel *m_metricsLabel = nullptr;
    QLabel *m_inferenceLabel = nullptr;
    QLabel *m_dependencyLabel = nullptr;
    QLabel *m_cameraDiagnosticsLabel = nullptr;
    QListWidget *m_eventList = nullptr;
    QLineEdit *m_sourceEdit = nullptr;
    QCheckBox *m_aiEnabledCheckBox = nullptr;
    QCheckBox *m_hardwareAccelerationCheckBox = nullptr;
    QDoubleSpinBox *m_confidenceSpinBox = nullptr;
    QSpinBox *m_inferenceIntervalSpinBox = nullptr;
    QComboBox *m_channelCombo = nullptr;
    QComboBox *m_cameraSizeCombo = nullptr;
    QComboBox *m_cameraPixelFormatCombo = nullptr;
    QComboBox *m_cameraFramerateCombo = nullptr;
    QLineEdit *m_cameraDeviceEdit = nullptr;
    QPushButton *m_browseButton = nullptr;
    QPushButton *m_cameraButton = nullptr;
    QPushButton *m_startCameraStreamButton = nullptr;
    QPushButton *m_stopCameraStreamButton = nullptr;
    QPushButton *m_snapshotButton = nullptr;
    QPushButton *m_clearEventsButton = nullptr;
    QPushButton *m_openLogsButton = nullptr;
    QPushButton *m_singleViewButton = nullptr;
    QPushButton *m_quadViewButton = nullptr;
    QPushButton *m_startButton = nullptr;
    QPushButton *m_stopButton = nullptr;
    QProcess *m_rtspServerProcess = nullptr;
    QProcess *m_cameraPushProcess = nullptr;
    QString m_rtspServerLastMessage;
    QString m_cameraPushLastMessage;
    ViewMode m_viewMode = ViewMode::Single;
    int m_selectedChannel = 0;
};
