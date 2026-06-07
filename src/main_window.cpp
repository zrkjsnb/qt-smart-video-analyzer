#include "main_window.h"

#include "detection_result.h"
#include "ffmpeg_info.h"
#include "source_paths.h"
#include "stream_worker.h"
#include "video_widget.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDoubleSpinBox>
#include <QDesktopServices>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMetaObject>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QStatusBar>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace {

constexpr auto kLocalCameraRtspUrl = "rtsp://127.0.0.1:8554/camera";
constexpr auto kDefaultCameraDeviceName = "Integrated Camera";
constexpr auto kDefaultCameraVideoSize = "640x360";
constexpr auto kDefaultCameraPixelFormat = "yuyv422";
constexpr int kDefaultCameraFramerate = 30;
constexpr int kMaxEventRows = 120;
constexpr qint64 kEventIntervalMs = 1000;

bool isRunning(const QProcess *process) {
    return process && process->state() != QProcess::NotRunning;
}

} // namespace

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent) {
    qRegisterMetaType<DetectionResults>("DetectionResults");
    setupUi();
    setWindowTitle(QStringLiteral("Qt 智能视频分析客户端"));
    resize(1280, 860);
    setStreamingUiState(isChannelStreaming(m_selectedChannel));
}

MainWindow::~MainWindow() {
    stopCameraStream();
    for (int i = 0; i < static_cast<int>(m_workers.size()); ++i) {
        stopChannel(i);
    }
}

void MainWindow::setupUi() {
    auto *central = new QWidget(this);
    central->setObjectName(QStringLiteral("appRoot"));
    auto *rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(12, 12, 12, 12);
    rootLayout->setSpacing(8);
    central->setStyleSheet(QStringLiteral(R"(
        QWidget#appRoot {
            background: #f5f7fb;
            color: #172033;
            font-family: "Microsoft YaHei UI", "Microsoft YaHei", "Segoe UI";
            font-size: 13px;
        }
        QPushButton {
            background: #ffffff;
            border: 1px solid #ccd5e3;
            border-radius: 6px;
            padding: 6px 12px;
            min-height: 24px;
        }
        QPushButton:hover {
            background: #eef4ff;
            border-color: #7aa7f7;
        }
        QPushButton:pressed {
            background: #dbeafe;
        }
        QPushButton:disabled {
            color: #94a3b8;
            background: #edf1f7;
            border-color: #d9e1ec;
        }
        QLineEdit, QComboBox, QDoubleSpinBox, QSpinBox {
            background: #ffffff;
            border: 1px solid #ccd5e3;
            border-radius: 6px;
            padding: 5px 8px;
            min-height: 24px;
            selection-background-color: #2563eb;
        }
        QLineEdit:focus, QComboBox:focus, QDoubleSpinBox:focus, QSpinBox:focus {
            border-color: #2563eb;
        }
        QCheckBox {
            spacing: 6px;
        }
        QCheckBox::indicator {
            width: 15px;
            height: 15px;
        }
        QListWidget {
            background: #ffffff;
            border: 1px solid #d6deeb;
            border-radius: 6px;
            padding: 4px;
        }
        QLabel {
            color: #172033;
        }
    )"));

    auto *toolbarLayout = new QHBoxLayout();
    toolbarLayout->setSpacing(8);

    m_startButton = new QPushButton(QStringLiteral("开始"), central);
    m_stopButton = new QPushButton(QStringLiteral("停止"), central);
    m_snapshotButton = new QPushButton(QStringLiteral("截图"), central);
    m_clearEventsButton = new QPushButton(QStringLiteral("清空告警"), central);
    m_openLogsButton = new QPushButton(QStringLiteral("打开日志"), central);
    m_singleViewButton = new QPushButton(QStringLiteral("单画面"), central);
    m_quadViewButton = new QPushButton(QStringLiteral("2x2"), central);
    m_statusLabel = new QLabel(QStringLiteral("空闲"), central);
    m_statusLabel->setMinimumWidth(220);
    m_metricsLabel = new QLabel(QStringLiteral("帧: 0 | FPS: 0.0 | 尺寸: -"), central);
    m_metricsLabel->setMinimumWidth(260);
    m_inferenceLabel = new QLabel(QStringLiteral("AI: 空闲"), central);
    m_inferenceLabel->setMinimumWidth(260);
    m_dependencyLabel = new QLabel(ffmpegVersionSummary(), central);
    m_dependencyLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_dependencyLabel->setWordWrap(true);
    m_dependencyLabel->setStyleSheet(QStringLiteral("color: #52627a;"));

    toolbarLayout->addWidget(m_startButton);
    toolbarLayout->addWidget(m_stopButton);
    toolbarLayout->addWidget(m_snapshotButton);
    toolbarLayout->addWidget(m_clearEventsButton);
    toolbarLayout->addWidget(m_openLogsButton);
    toolbarLayout->addWidget(m_singleViewButton);
    toolbarLayout->addWidget(m_quadViewButton);
    toolbarLayout->addStretch(1);
    toolbarLayout->addWidget(m_metricsLabel);
    toolbarLayout->addWidget(m_inferenceLabel);
    toolbarLayout->addWidget(new QLabel(QStringLiteral("状态:"), central));
    toolbarLayout->addWidget(m_statusLabel);

    auto *sourceLayout = new QHBoxLayout();
    sourceLayout->setSpacing(8);
    m_channelCombo = new QComboBox(central);
    for (int i = 0; i < static_cast<int>(m_videoWidgets.size()); ++i) {
        m_channelCombo->addItem(QStringLiteral("通道 %1").arg(i + 1), i);
        m_channelSources[static_cast<size_t>(i)] = defaultSampleVideoPath();
        m_channelInferenceStats[static_cast<size_t>(i)] = QStringLiteral("AI: 空闲");
        m_channelInferenceModes[static_cast<size_t>(i)] = QStringLiteral("空闲");
        m_channelAiEnabled[static_cast<size_t>(i)] = true;
        m_channelConfidenceThresholds[static_cast<size_t>(i)] = 0.25;
        m_channelInferenceIntervalsMs[static_cast<size_t>(i)] = 200;
        m_channelLastEventMs[static_cast<size_t>(i)] = 0;
        resetChannelStats(i);
    }

    m_sourceEdit = new QLineEdit(defaultSampleVideoPath(), central);
    m_sourceEdit->setPlaceholderText(QStringLiteral("本地视频路径，或 rtsp://... / http://..."));
    m_aiEnabledCheckBox = new QCheckBox(QStringLiteral("AI"), central);
    m_aiEnabledCheckBox->setChecked(true);
    m_hardwareAccelerationCheckBox = new QCheckBox(QStringLiteral("OpenGL渲染"), central);
    m_hardwareAccelerationCheckBox->setChecked(false);
    m_confidenceSpinBox = new QDoubleSpinBox(central);
    m_confidenceSpinBox->setRange(0.05, 0.95);
    m_confidenceSpinBox->setSingleStep(0.05);
    m_confidenceSpinBox->setDecimals(2);
    m_confidenceSpinBox->setValue(0.25);
    m_confidenceSpinBox->setPrefix(QStringLiteral("置信度 "));
    m_confidenceSpinBox->setFixedWidth(110);
    m_inferenceIntervalSpinBox = new QSpinBox(central);
    m_inferenceIntervalSpinBox->setRange(50, 5000);
    m_inferenceIntervalSpinBox->setSingleStep(50);
    m_inferenceIntervalSpinBox->setValue(200);
    m_inferenceIntervalSpinBox->setSuffix(QStringLiteral(" ms"));
    m_inferenceIntervalSpinBox->setFixedWidth(95);
    m_browseButton = new QPushButton(QStringLiteral("浏览"), central);
    m_cameraButton = new QPushButton(QStringLiteral("使用摄像头流"), central);
    m_startCameraStreamButton = new QPushButton(QStringLiteral("开启摄像头推流"), central);
    m_stopCameraStreamButton = new QPushButton(QStringLiteral("停止摄像头推流"), central);

    sourceLayout->addWidget(new QLabel(QStringLiteral("通道:"), central));
    sourceLayout->addWidget(m_channelCombo);
    sourceLayout->addWidget(new QLabel(QStringLiteral("视频源:"), central));
    sourceLayout->addWidget(m_sourceEdit, 1);
    sourceLayout->addWidget(m_aiEnabledCheckBox);
    sourceLayout->addWidget(m_hardwareAccelerationCheckBox);
    sourceLayout->addWidget(m_confidenceSpinBox);
    sourceLayout->addWidget(new QLabel(QStringLiteral("推理间隔:"), central));
    sourceLayout->addWidget(m_inferenceIntervalSpinBox);
    sourceLayout->addWidget(m_cameraButton);
    sourceLayout->addWidget(m_startCameraStreamButton);
    sourceLayout->addWidget(m_stopCameraStreamButton);
    sourceLayout->addWidget(m_browseButton);

    auto *cameraSettingsLayout = new QHBoxLayout();
    cameraSettingsLayout->setSpacing(8);
    m_cameraDeviceEdit = new QLineEdit(QString::fromLatin1(kDefaultCameraDeviceName), central);
    m_cameraDeviceEdit->setMinimumWidth(180);
    m_cameraDeviceEdit->setPlaceholderText(QStringLiteral("DirectShow 摄像头名称"));
    m_cameraSizeCombo = new QComboBox(central);
    m_cameraSizeCombo->addItems({QStringLiteral("640x360"),
                                 QStringLiteral("640x480"),
                                 QStringLiteral("848x480"),
                                 QStringLiteral("960x540"),
                                 QStringLiteral("1280x720"),
                                 QStringLiteral("320x180"),
                                 QStringLiteral("320x240")});
    m_cameraSizeCombo->setCurrentText(QString::fromLatin1(kDefaultCameraVideoSize));
    m_cameraFramerateCombo = new QComboBox(central);
    m_cameraFramerateCombo->addItems({QStringLiteral("30"), QStringLiteral("25"), QStringLiteral("20"), QStringLiteral("15"), QStringLiteral("10")});
    m_cameraFramerateCombo->setCurrentText(QString::number(kDefaultCameraFramerate));
    m_cameraPixelFormatCombo = new QComboBox(central);
    m_cameraPixelFormatCombo->addItems({QStringLiteral("yuyv422"), QStringLiteral("nv12")});
    m_cameraPixelFormatCombo->setCurrentText(QString::fromLatin1(kDefaultCameraPixelFormat));

    cameraSettingsLayout->addWidget(new QLabel(QStringLiteral("摄像头:"), central));
    cameraSettingsLayout->addWidget(m_cameraDeviceEdit, 1);
    cameraSettingsLayout->addWidget(new QLabel(QStringLiteral("分辨率:"), central));
    cameraSettingsLayout->addWidget(m_cameraSizeCombo);
    cameraSettingsLayout->addWidget(new QLabel(QStringLiteral("帧率:"), central));
    cameraSettingsLayout->addWidget(m_cameraFramerateCombo);
    cameraSettingsLayout->addWidget(new QLabel(QStringLiteral("格式:"), central));
    cameraSettingsLayout->addWidget(m_cameraPixelFormatCombo);

    m_cameraDiagnosticsLabel = new QLabel(QStringLiteral("摄像头诊断: 空闲"), central);
    m_cameraDiagnosticsLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_cameraDiagnosticsLabel->setWordWrap(true);
    m_cameraDiagnosticsLabel->setStyleSheet(QStringLiteral("color: #52627a;"));

    m_videoGridLayout = new QGridLayout();
    m_videoGridLayout->setContentsMargins(0, 0, 0, 0);
    m_videoGridLayout->setSpacing(8);

    for (int i = 0; i < static_cast<int>(m_videoWidgets.size()); ++i) {
        m_videoWidgets[static_cast<size_t>(i)] = new VideoWidget(central);
        m_videoWidgets[static_cast<size_t>(i)]->setStatusText(QStringLiteral("通道 %1 空闲").arg(i + 1));
        m_videoWidgets[static_cast<size_t>(i)]->setSelected(i == m_selectedChannel);
        connect(m_videoWidgets[static_cast<size_t>(i)], &VideoWidget::clicked, this, [this, i]() {
            if (m_channelCombo && m_channelCombo->currentIndex() != i) {
                m_channelCombo->setCurrentIndex(i);
            } else {
                selectChannel(i);
            }
        });
    }
    applyViewMode();

    m_eventList = new QListWidget(central);
    m_eventList->setMinimumHeight(110);
    m_eventList->setMaximumHeight(150);
    m_eventList->addItem(QStringLiteral("检测告警会显示在这里"));

    auto *monitorTitle = new QLabel(QStringLiteral("运行监控"), central);
    monitorTitle->setStyleSheet(QStringLiteral("font-weight: 600;"));
    m_monitorGridLayout = new QGridLayout();
    m_monitorGridLayout->setContentsMargins(0, 0, 0, 0);
    m_monitorGridLayout->setHorizontalSpacing(8);
    m_monitorGridLayout->setVerticalSpacing(4);
    for (int i = 0; i < static_cast<int>(m_monitorLabels.size()); ++i) {
        auto *label = new QLabel(central);
        label->setTextInteractionFlags(Qt::TextSelectableByMouse);
        label->setWordWrap(true);
        label->setMinimumHeight(22);
        m_monitorLabels[static_cast<size_t>(i)] = label;
        m_monitorGridLayout->addWidget(label, i, 0);
    }
    updateAllMonitorRows();

    rootLayout->addLayout(toolbarLayout);
    rootLayout->addLayout(sourceLayout);
    rootLayout->addLayout(cameraSettingsLayout);
    rootLayout->addWidget(m_cameraDiagnosticsLabel);
    rootLayout->addWidget(m_dependencyLabel);
    rootLayout->addLayout(m_videoGridLayout, 1);
    rootLayout->addWidget(monitorTitle);
    rootLayout->addLayout(m_monitorGridLayout);
    rootLayout->addWidget(new QLabel(QStringLiteral("检测告警"), central));
    rootLayout->addWidget(m_eventList);
    setCentralWidget(central);

    statusBar()->showMessage(QStringLiteral("就绪"));

    connect(m_browseButton, &QPushButton::clicked, this, &MainWindow::browseSource);
    connect(m_clearEventsButton, &QPushButton::clicked, this, &MainWindow::clearEvents);
    connect(m_openLogsButton, &QPushButton::clicked, this, &MainWindow::openLogsDirectory);
    connect(m_startCameraStreamButton, &QPushButton::clicked, this, &MainWindow::startCameraStream);
    connect(m_stopCameraStreamButton, &QPushButton::clicked, this, &MainWindow::stopCameraStream);
    connect(m_cameraButton, &QPushButton::clicked, this, &MainWindow::useCameraRtspSource);
    connect(m_snapshotButton, &QPushButton::clicked, this, &MainWindow::saveSnapshot);
    connect(m_channelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &MainWindow::selectChannel);
    connect(m_sourceEdit, &QLineEdit::textChanged, this, [this](const QString &text) {
        m_channelSources[static_cast<size_t>(m_selectedChannel)] = text;
    });
    connect(m_aiEnabledCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        m_channelAiEnabled[static_cast<size_t>(m_selectedChannel)] = checked;
        m_confidenceSpinBox->setEnabled(checked);
        m_inferenceIntervalSpinBox->setEnabled(checked);
        applyCurrentAnalysisOptionsToWorker();
    });
    connect(m_hardwareAccelerationCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        for (VideoWidget *widget : m_videoWidgets) {
            if (widget) {
                widget->setHardwareAccelerationEnabled(checked);
            }
        }
        updateStatus(checked ? QStringLiteral("已启用 OpenGL 渲染加速") : QStringLiteral("已切回软件渲染"));
    });
    connect(m_confidenceSpinBox, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double value) {
        m_channelConfidenceThresholds[static_cast<size_t>(m_selectedChannel)] = value;
        applyCurrentAnalysisOptionsToWorker();
    });
    connect(m_inferenceIntervalSpinBox, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int value) {
        m_channelInferenceIntervalsMs[static_cast<size_t>(m_selectedChannel)] = value;
        applyCurrentAnalysisOptionsToWorker();
    });
    connect(m_singleViewButton, &QPushButton::clicked, this, &MainWindow::switchToSingleView);
    connect(m_quadViewButton, &QPushButton::clicked, this, &MainWindow::switchToQuadView);
    connect(m_startButton, &QPushButton::clicked, this, &MainWindow::startStream);
    connect(m_stopButton, &QPushButton::clicked, this, &MainWindow::stopStream);
}

void MainWindow::browseSource() {
    const QString currentSource = m_sourceEdit->text().trimmed();
    const QString startDir = QFileInfo(currentSource).exists()
                                 ? QFileInfo(currentSource).absolutePath()
                                 : QFileInfo(defaultSampleVideoPath()).absolutePath();

    const QString fileName = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("打开视频源"),
        startDir,
        QStringLiteral("视频文件 (*.mp4 *.mkv *.avi *.mov *.flv *.h264);;所有文件 (*.*)"));

    if (!fileName.isEmpty()) {
        m_sourceEdit->setText(QDir::toNativeSeparators(fileName));
    }
}

void MainWindow::clearEvents() {
    if (m_eventList) {
        m_eventList->clear();
        m_eventList->addItem(QStringLiteral("检测告警已清空"));
    }
    for (int i = 0; i < static_cast<int>(m_channelEventCounts.size()); ++i) {
        m_channelEventCounts[static_cast<size_t>(i)] = 0;
        updateMonitorRow(i);
    }
    updateStatus(QStringLiteral("检测告警已清空"));
}

void MainWindow::openLogsDirectory() {
    QDir dir(logsDir());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        updateStatus(QStringLiteral("打开日志失败: 无法创建日志目录"));
        return;
    }

    QDesktopServices::openUrl(QUrl::fromLocalFile(dir.absolutePath()));
    updateStatus(QStringLiteral("日志目录已打开: %1").arg(QDir::toNativeSeparators(dir.absolutePath())));
}

void MainWindow::startCameraStream() {
    useCameraRtspSource();

    if (isRunning(m_cameraPushProcess)) {
        updateStatus(QStringLiteral("摄像头流已在推送: %1").arg(QString::fromLatin1(kLocalCameraRtspUrl)));
        updateCameraStreamUi();
        return;
    }

    m_rtspServerLastMessage = QStringLiteral("启动中");
    m_cameraPushLastMessage = QStringLiteral("等待 RTSP 服务");
    startRtspServerProcess();
    updateStatus(QStringLiteral("正在启动本地摄像头推流"));
    updateCameraStreamUi();

    QTimer::singleShot(800, this, [this]() {
        startCameraPushProcess();
    });
}

void MainWindow::stopCameraStream() {
    const bool hadProcess = isRunning(m_cameraPushProcess) || isRunning(m_rtspServerProcess);
    stopProcess(m_cameraPushProcess, 1500);
    stopProcess(m_rtspServerProcess, 1500);
    if (hadProcess) {
        m_rtspServerLastMessage = QStringLiteral("已停止");
        m_cameraPushLastMessage = QStringLiteral("已停止");
    }
    updateCameraStreamUi();

    if (hadProcess && m_statusLabel) {
        updateStatus(QStringLiteral("摄像头推流已停止"));
    }
}

void MainWindow::useCameraRtspSource() {
    m_sourceEdit->setText(QString::fromLatin1(kLocalCameraRtspUrl));
}

void MainWindow::saveSnapshot() {
    VideoWidget *videoWidget = selectedVideoWidget();
    if (!videoWidget || !videoWidget->hasFrame()) {
        updateStatus(QStringLiteral("截图跳过: 当前没有视频帧"));
        return;
    }

    QDir dir(capturesDir());
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        updateStatus(QStringLiteral("截图失败: 无法创建截图目录"));
        return;
    }

    const QString fileName = QStringLiteral("snapshot_%1.png")
                                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")));
    const QString filePath = dir.absoluteFilePath(fileName);

    if (!videoWidget->currentFrame().save(filePath)) {
        updateStatus(QStringLiteral("截图失败: 保存错误"));
        return;
    }

    updateStatus(QStringLiteral("截图已保存: %1").arg(QDir::toNativeSeparators(filePath)));
}

void MainWindow::selectChannel(int channelIndex) {
    if (channelIndex < 0 || channelIndex >= static_cast<int>(m_videoWidgets.size())) {
        return;
    }

    m_selectedChannel = channelIndex;
    for (int i = 0; i < static_cast<int>(m_videoWidgets.size()); ++i) {
        m_videoWidgets[static_cast<size_t>(i)]->setSelected(i == m_selectedChannel);
    }

    m_sourceEdit->setText(m_channelSources[static_cast<size_t>(m_selectedChannel)]);
    m_inferenceLabel->setText(m_channelInferenceStats[static_cast<size_t>(m_selectedChannel)]);
    m_aiEnabledCheckBox->setChecked(m_channelAiEnabled[static_cast<size_t>(m_selectedChannel)]);
    m_confidenceSpinBox->setValue(m_channelConfidenceThresholds[static_cast<size_t>(m_selectedChannel)]);
    m_inferenceIntervalSpinBox->setValue(m_channelInferenceIntervalsMs[static_cast<size_t>(m_selectedChannel)]);
    if (m_viewMode == ViewMode::Single) {
        applyViewMode();
    }

    const QString state = isChannelStreaming(m_selectedChannel)
                              ? QStringLiteral("通道 %1 播放中").arg(m_selectedChannel + 1)
                              : QStringLiteral("通道 %1 空闲").arg(m_selectedChannel + 1);
    updateStatus(state);
    setStreamingUiState(isChannelStreaming(m_selectedChannel));
}

void MainWindow::switchToSingleView() {
    m_viewMode = ViewMode::Single;
    applyViewMode();
}

void MainWindow::switchToQuadView() {
    m_viewMode = ViewMode::Quad;
    applyViewMode();
}

void MainWindow::startStream() {
    const int channelIndex = m_selectedChannel;
    if (isChannelStreaming(channelIndex)) {
        return;
    }

    auto *thread = new QThread(this);
    const QString source = m_sourceEdit->text().trimmed();
    m_channelSources[static_cast<size_t>(channelIndex)] = source;

    StreamWorker::AnalysisOptions analysisOptions;
    analysisOptions.aiEnabled = m_channelAiEnabled[static_cast<size_t>(channelIndex)];
    analysisOptions.confidenceThreshold = static_cast<float>(m_channelConfidenceThresholds[static_cast<size_t>(channelIndex)]);
    analysisOptions.inferenceIntervalMs = m_channelInferenceIntervalsMs[static_cast<size_t>(channelIndex)];

    auto *worker = new StreamWorker(source, analysisOptions);
    worker->moveToThread(thread);

    m_streamThreads[static_cast<size_t>(channelIndex)] = thread;
    m_workers[static_cast<size_t>(channelIndex)] = worker;

    connect(thread, &QThread::started, worker, &StreamWorker::start);
    connect(worker, &StreamWorker::frameReady, m_videoWidgets[static_cast<size_t>(channelIndex)], &VideoWidget::setFrame);
    connect(worker, &StreamWorker::detectionsReady, m_videoWidgets[static_cast<size_t>(channelIndex)], &VideoWidget::setDetections);
    connect(worker, &StreamWorker::detectionsReady, this, [this, channelIndex](const DetectionResults &detections) {
        appendDetectionEvents(channelIndex, detections);
    });
    connect(worker, &StreamWorker::inferenceStatsChanged, this,
            [this, channelIndex](const QString &mode, qint64 elapsedMs, int detectionCount, const QString &detail) {
                const QString elapsed = elapsedMs >= 0 ? QStringLiteral("%1 ms").arg(elapsedMs) : QStringLiteral("-");
                const QString text = QStringLiteral("AI: %1 | %2 | 目标: %3 | %4")
                                         .arg(mode)
                                         .arg(elapsed)
                                         .arg(detectionCount)
                                         .arg(detail);
                m_channelInferenceStats[static_cast<size_t>(channelIndex)] = text;
                m_channelInferenceModes[static_cast<size_t>(channelIndex)] = mode;
                m_channelInferenceElapsedMs[static_cast<size_t>(channelIndex)] = elapsedMs;
                m_channelDetectionCounts[static_cast<size_t>(channelIndex)] = detectionCount;
                if (channelIndex == m_selectedChannel) {
                    m_inferenceLabel->setText(text);
                }
                updateMonitorRow(channelIndex);
            });
    connect(worker, &StreamWorker::frameReady, this, [this, channelIndex](const QImage &image, qint64 serial, double fps) {
        m_channelFrameSerials[static_cast<size_t>(channelIndex)] = serial;
        m_channelFps[static_cast<size_t>(channelIndex)] = fps;
        m_channelFrameSizes[static_cast<size_t>(channelIndex)] = image.size();
        if (channelIndex == m_selectedChannel) {
            m_metricsLabel->setText(QStringLiteral("通道 %1 | 帧: %2 | FPS: %3 | 尺寸: %4x%5")
                                        .arg(channelIndex + 1)
                                        .arg(serial)
                                        .arg(fps, 0, 'f', 1)
                                        .arg(image.width())
                                        .arg(image.height()));
        }
        updateMonitorRow(channelIndex);
    });
    connect(worker, &StreamWorker::statusChanged, this, [this, channelIndex](const QString &status) {
        if (channelIndex == m_selectedChannel) {
            updateStatus(QStringLiteral("通道 %1: %2").arg(channelIndex + 1).arg(status));
        }
    });
    connect(worker, &StreamWorker::statusChanged, m_videoWidgets[static_cast<size_t>(channelIndex)], &VideoWidget::setStatusText);
    connect(worker, &StreamWorker::finished, thread, &QThread::quit);
    connect(worker, &StreamWorker::finished, worker, &QObject::deleteLater);
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    connect(thread, &QThread::finished, this, [this, channelIndex]() {
        handleWorkerFinished(channelIndex);
    });

    setStreamingUiState(true);
    resetChannelStats(channelIndex);
    m_metricsLabel->setText(QStringLiteral("通道 %1 | 帧: 0 | FPS: 0.0 | 尺寸: -").arg(channelIndex + 1));
    m_channelInferenceStats[static_cast<size_t>(channelIndex)] = QStringLiteral("AI: 启动中");
    m_channelInferenceModes[static_cast<size_t>(channelIndex)] = QStringLiteral("启动中");
    if (!analysisOptions.aiEnabled) {
        m_channelInferenceStats[static_cast<size_t>(channelIndex)] = QStringLiteral("AI: 已关闭");
        m_channelInferenceModes[static_cast<size_t>(channelIndex)] = QStringLiteral("已关闭");
    }
    m_inferenceLabel->setText(m_channelInferenceStats[static_cast<size_t>(channelIndex)]);
    updateMonitorRow(channelIndex);
    updateStatus(QStringLiteral("通道 %1 启动中").arg(channelIndex + 1));
    thread->start();
}

void MainWindow::stopStream() {
    stopChannel(m_selectedChannel);
}

void MainWindow::updateStatus(const QString &status) {
    m_statusLabel->setText(status);
    statusBar()->showMessage(status);
}

QString MainWindow::capturesDir() const {
    QDir appDir(QCoreApplication::applicationDirPath());
    const QString projectRelative = appDir.absoluteFilePath(QStringLiteral("../captures"));
    return QDir::cleanPath(projectRelative);
}

QString MainWindow::logsDir() const {
    QDir appDir(QCoreApplication::applicationDirPath());
    const QString projectRelative = appDir.absoluteFilePath(QStringLiteral("../logs"));
    return QDir::cleanPath(projectRelative);
}

QString MainWindow::detectionLogPath() const {
    QDir dir(logsDir());
    return dir.absoluteFilePath(QStringLiteral("detection_events.csv"));
}

QString MainWindow::projectRootDir() const {
    QDir dir(QCoreApplication::applicationDirPath());
    if (dir.dirName().compare(QStringLiteral("build"), Qt::CaseInsensitive) == 0) {
        dir.cdUp();
    }
    return QDir::cleanPath(dir.absolutePath());
}

QString MainWindow::ffmpegExePath() const {
    const QDir root(projectRootDir());
    const QStringList candidates = {
        root.absoluteFilePath(QStringLiteral("tools/ffmpeg/bin/ffmpeg.exe")),
        root.absoluteFilePath(QStringLiteral("third_party/ffmpeg/bin/ffmpeg.exe")),
        QStringLiteral("D:/ffmpeg-exe/ffmpeg-8.0.1-essentials_build/bin/ffmpeg.exe"),
        QStringLiteral("ffmpeg.exe"),
    };

    for (const QString &candidate : candidates) {
        if (candidate == QStringLiteral("ffmpeg.exe") || QFileInfo::exists(candidate)) {
            return QDir::toNativeSeparators(candidate);
        }
    }
    return {};
}

QString MainWindow::mediamtxExePath() const {
    return QDir(projectRootDir()).absoluteFilePath(QStringLiteral("tools/mediamtx/mediamtx.exe"));
}

QString MainWindow::mediamtxConfigPath() const {
    return QDir(projectRootDir()).absoluteFilePath(QStringLiteral("tools/mediamtx/mediamtx.yml"));
}

QString MainWindow::cameraDeviceName() const {
    if (!m_cameraDeviceEdit) {
        return QString::fromLatin1(kDefaultCameraDeviceName);
    }

    const QString value = m_cameraDeviceEdit->text().trimmed();
    return value.isEmpty() ? QString::fromLatin1(kDefaultCameraDeviceName) : value;
}

QString MainWindow::cameraVideoSize() const {
    if (!m_cameraSizeCombo || m_cameraSizeCombo->currentText().trimmed().isEmpty()) {
        return QString::fromLatin1(kDefaultCameraVideoSize);
    }
    return m_cameraSizeCombo->currentText().trimmed();
}

QString MainWindow::cameraPixelFormat() const {
    if (!m_cameraPixelFormatCombo || m_cameraPixelFormatCombo->currentText().trimmed().isEmpty()) {
        return QString::fromLatin1(kDefaultCameraPixelFormat);
    }
    return m_cameraPixelFormatCombo->currentText().trimmed();
}

int MainWindow::cameraFramerate() const {
    if (!m_cameraFramerateCombo) {
        return kDefaultCameraFramerate;
    }

    bool ok = false;
    const int value = m_cameraFramerateCombo->currentText().trimmed().toInt(&ok);
    return ok ? qBound(1, value, 120) : kDefaultCameraFramerate;
}

VideoWidget *MainWindow::selectedVideoWidget() const {
    return m_videoWidgets[static_cast<size_t>(m_selectedChannel)];
}

void MainWindow::applyViewMode() {
    if (!m_videoGridLayout) {
        return;
    }

    for (VideoWidget *widget : m_videoWidgets) {
        if (widget) {
            m_videoGridLayout->removeWidget(widget);
            widget->hide();
        }
    }

    if (m_viewMode == ViewMode::Single) {
        selectedVideoWidget()->show();
        m_videoGridLayout->addWidget(selectedVideoWidget(), 0, 0, 2, 2);
    } else {
        for (int i = 0; i < static_cast<int>(m_videoWidgets.size()); ++i) {
            VideoWidget *widget = m_videoWidgets[static_cast<size_t>(i)];
            widget->show();
            m_videoGridLayout->addWidget(widget, i / 2, i % 2);
        }
    }

    const bool single = m_viewMode == ViewMode::Single;
    if (m_singleViewButton && m_quadViewButton) {
        m_singleViewButton->setEnabled(!single);
        m_quadViewButton->setEnabled(single);
    }
}

void MainWindow::handleWorkerFinished(int channelIndex) {
    m_workers[static_cast<size_t>(channelIndex)] = nullptr;
    m_streamThreads[static_cast<size_t>(channelIndex)] = nullptr;

    if (m_videoWidgets[static_cast<size_t>(channelIndex)]) {
        m_videoWidgets[static_cast<size_t>(channelIndex)]->setStatusText(QStringLiteral("通道 %1 空闲").arg(channelIndex + 1));
    }

    if (channelIndex == m_selectedChannel) {
        setStreamingUiState(false);
        updateStatus(QStringLiteral("通道 %1 空闲").arg(channelIndex + 1));
        m_channelInferenceStats[static_cast<size_t>(channelIndex)] = QStringLiteral("AI: 空闲");
        m_channelInferenceModes[static_cast<size_t>(channelIndex)] = QStringLiteral("空闲");
        m_inferenceLabel->setText(m_channelInferenceStats[static_cast<size_t>(channelIndex)]);
    }
    updateMonitorRow(channelIndex);
}

void MainWindow::appendDetectionEvents(int channelIndex, const DetectionResults &detections) {
    if (!m_eventList || detections.isEmpty()) {
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qint64 &lastEventMs = m_channelLastEventMs[static_cast<size_t>(channelIndex)];
    if (now - lastEventMs < kEventIntervalMs) {
        return;
    }
    lastEventMs = now;

    DetectionResults sorted = detections;
    std::sort(sorted.begin(), sorted.end(), [](const DetectionResult &a, const DetectionResult &b) {
        return a.confidence > b.confidence;
    });

    const int count = qMin(sorted.size(), 3);
    for (int i = 0; i < count; ++i) {
        const DetectionResult &detection = sorted[i];
        ++m_channelEventCounts[static_cast<size_t>(channelIndex)];
        const QString itemText = QStringLiteral("[%1] 通道%2  %3  %4%  框=(%5,%6,%7,%8)")
                                     .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss")))
                                     .arg(channelIndex + 1)
                                     .arg(detection.label)
                                     .arg(static_cast<int>(detection.confidence * 100.0f))
                                     .arg(detection.normalizedBox.x(), 0, 'f', 2)
                                     .arg(detection.normalizedBox.y(), 0, 'f', 2)
                                     .arg(detection.normalizedBox.width(), 0, 'f', 2)
                                     .arg(detection.normalizedBox.height(), 0, 'f', 2);
        m_eventList->insertItem(0, itemText);

        QDir dir(logsDir());
        if (dir.exists() || dir.mkpath(QStringLiteral("."))) {
            const QString path = detectionLogPath();
            const bool newFile = !QFileInfo::exists(path);
            QFile file(path);
            if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
                QTextStream out(&file);
                if (newFile) {
                    out << "timestamp,channel,label,confidence,x,y,width,height\n";
                }
                out << QDateTime::currentDateTime().toString(Qt::ISODate) << ','
                    << (channelIndex + 1) << ','
                    << detection.label << ','
                    << QString::number(detection.confidence, 'f', 4) << ','
                    << QString::number(detection.normalizedBox.x(), 'f', 4) << ','
                    << QString::number(detection.normalizedBox.y(), 'f', 4) << ','
                    << QString::number(detection.normalizedBox.width(), 'f', 4) << ','
                    << QString::number(detection.normalizedBox.height(), 'f', 4) << '\n';
            }
        }
    }

    while (m_eventList->count() > kMaxEventRows) {
        delete m_eventList->takeItem(m_eventList->count() - 1);
    }
    updateMonitorRow(channelIndex);
}

void MainWindow::resetChannelStats(int channelIndex) {
    if (channelIndex < 0 || channelIndex >= static_cast<int>(m_channelFrameSerials.size())) {
        return;
    }

    const size_t index = static_cast<size_t>(channelIndex);
    m_channelFrameSerials[index] = 0;
    m_channelInferenceElapsedMs[index] = -1;
    m_channelDetectionCounts[index] = 0;
    m_channelEventCounts[index] = 0;
    m_channelFps[index] = 0.0;
    m_channelFrameSizes[index] = QSize();
}

void MainWindow::updateMonitorRow(int channelIndex) {
    if (channelIndex < 0 || channelIndex >= static_cast<int>(m_monitorLabels.size())) {
        return;
    }

    QLabel *label = m_monitorLabels[static_cast<size_t>(channelIndex)];
    if (!label) {
        return;
    }

    const size_t index = static_cast<size_t>(channelIndex);
    const QSize size = m_channelFrameSizes[index];
    const QString sizeText = size.isValid()
                                 ? QStringLiteral("%1x%2").arg(size.width()).arg(size.height())
                                 : QStringLiteral("-");
    const QString inferenceText = m_channelInferenceElapsedMs[index] >= 0
                                      ? QStringLiteral("%1ms").arg(m_channelInferenceElapsedMs[index])
                                      : QStringLiteral("-");
    const QString stateText = isChannelStreaming(channelIndex) ? QStringLiteral("播放中") : QStringLiteral("空闲");

    label->setText(QStringLiteral("通道%1 %2 | 帧 %3 | FPS %4 | %5 | AI %6/%7 | 目标 %8 | 告警 %9")
                       .arg(channelIndex + 1)
                       .arg(stateText)
                       .arg(m_channelFrameSerials[index])
                       .arg(m_channelFps[index], 0, 'f', 1)
                       .arg(sizeText)
                       .arg(m_channelInferenceModes[index])
                       .arg(inferenceText)
                       .arg(m_channelDetectionCounts[index])
                       .arg(m_channelEventCounts[index]));
}

void MainWindow::updateAllMonitorRows() {
    for (int i = 0; i < static_cast<int>(m_monitorLabels.size()); ++i) {
        updateMonitorRow(i);
    }
}

void MainWindow::startRtspServerProcess() {
    if (isRunning(m_rtspServerProcess)) {
        return;
    }

    const QString exePath = mediamtxExePath();
    const QString configPath = mediamtxConfigPath();
    if (!QFileInfo::exists(exePath) || !QFileInfo::exists(configPath)) {
        updateStatus(QStringLiteral("RTSP 服务缺失: tools/mediamtx 下未找到 mediamtx.exe"));
        return;
    }

    if (m_rtspServerProcess) {
        m_rtspServerProcess->deleteLater();
        m_rtspServerProcess = nullptr;
    }

    auto *process = new QProcess(this);
    m_rtspServerProcess = process;
    process->setWorkingDirectory(QFileInfo(exePath).absolutePath());
    process->setProcessChannelMode(QProcess::MergedChannels);

    connect(process, &QProcess::readyRead, this, [this, process]() {
        consumeProcessOutput(process, QStringLiteral("RTSP"));
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError) {
        if (m_rtspServerProcess == process) {
            m_rtspServerLastMessage = process->errorString();
            updateStatus(QStringLiteral("RTSP 服务错误: %1").arg(process->errorString()));
            updateCameraStreamUi();
        }
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, process](int exitCode, QProcess::ExitStatus) {
                if (m_rtspServerProcess == process) {
                    m_rtspServerProcess = nullptr;
                    m_rtspServerLastMessage = QStringLiteral("退出码 %1").arg(exitCode);
                    updateCameraStreamUi();
                    if (!isRunning(m_cameraPushProcess) && exitCode != 0) {
                        updateStatus(QStringLiteral("RTSP 服务已退出: 退出码 %1").arg(exitCode));
                    }
                }
                process->deleteLater();
            });

    process->start(exePath, QStringList{configPath});
    if (!process->waitForStarted(1000)) {
        m_rtspServerLastMessage = process->errorString();
        updateStatus(QStringLiteral("RTSP 服务启动失败: %1").arg(process->errorString()));
        m_rtspServerProcess = nullptr;
        process->deleteLater();
    }
}

void MainWindow::startCameraPushProcess() {
    if (isRunning(m_cameraPushProcess)) {
        updateCameraStreamUi();
        return;
    }

    const QString ffmpegPath = ffmpegExePath();
    if (ffmpegPath.isEmpty()) {
        updateStatus(QStringLiteral("摄像头推流失败: 未找到 ffmpeg.exe"));
        updateCameraStreamUi();
        return;
    }

    if (m_cameraPushProcess) {
        m_cameraPushProcess->deleteLater();
        m_cameraPushProcess = nullptr;
    }

    const QString deviceName = cameraDeviceName();
    const QString videoSize = cameraVideoSize();
    const QString pixelFormat = cameraPixelFormat();
    const int framerate = cameraFramerate();

    QStringList args;
    args << QStringLiteral("-hide_banner")
         << QStringLiteral("-fflags") << QStringLiteral("nobuffer")
         << QStringLiteral("-flags") << QStringLiteral("low_delay")
         << QStringLiteral("-f") << QStringLiteral("dshow")
         << QStringLiteral("-rtbufsize") << QStringLiteral("16M")
         << QStringLiteral("-framerate") << QString::number(framerate)
         << QStringLiteral("-video_size") << videoSize
         << QStringLiteral("-pixel_format") << pixelFormat
         << QStringLiteral("-i") << QStringLiteral("video=%1").arg(deviceName)
         << QStringLiteral("-an")
         << QStringLiteral("-c:v") << QStringLiteral("libx264")
         << QStringLiteral("-preset") << QStringLiteral("ultrafast")
         << QStringLiteral("-tune") << QStringLiteral("zerolatency")
         << QStringLiteral("-profile:v") << QStringLiteral("baseline")
         << QStringLiteral("-x264-params")
         << QStringLiteral("bframes=0:sync-lookahead=0:rc-lookahead=0:keyint=%1:min-keyint=%1:scenecut=0")
                .arg(framerate)
         << QStringLiteral("-pix_fmt") << QStringLiteral("yuv420p")
         << QStringLiteral("-g") << QString::number(framerate)
         << QStringLiteral("-keyint_min") << QString::number(framerate)
         << QStringLiteral("-bf") << QStringLiteral("0")
         << QStringLiteral("-refs") << QStringLiteral("1")
         << QStringLiteral("-f") << QStringLiteral("rtsp")
         << QStringLiteral("-muxdelay") << QStringLiteral("0")
         << QStringLiteral("-muxpreload") << QStringLiteral("0")
         << QStringLiteral("-flush_packets") << QStringLiteral("1")
         << QStringLiteral("-rtsp_transport") << QStringLiteral("tcp")
         << QString::fromLatin1(kLocalCameraRtspUrl);

    auto *process = new QProcess(this);
    m_cameraPushProcess = process;
    process->setWorkingDirectory(QDir(projectRootDir()).absoluteFilePath(QStringLiteral("tools/mediamtx")));
    process->setProcessChannelMode(QProcess::MergedChannels);

    connect(process, &QProcess::readyRead, this, [this, process]() {
        consumeProcessOutput(process, QStringLiteral("FFmpeg"));
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError) {
        if (m_cameraPushProcess == process) {
            m_cameraPushLastMessage = process->errorString();
            updateStatus(QStringLiteral("摄像头推流错误: %1").arg(process->errorString()));
            updateCameraStreamUi();
        }
    });
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished), this,
            [this, process](int exitCode, QProcess::ExitStatus) {
                if (m_cameraPushProcess == process) {
                    m_cameraPushProcess = nullptr;
                    m_cameraPushLastMessage = QStringLiteral("退出码 %1").arg(exitCode);
                    updateCameraStreamUi();
                    if (exitCode == 0) {
                        updateStatus(QStringLiteral("摄像头推流已停止"));
                    } else {
                        updateStatus(QStringLiteral("摄像头推流已退出: 退出码 %1").arg(exitCode));
                    }
                }
                process->deleteLater();
            });

    process->start(ffmpegPath, args);
    if (!process->waitForStarted(1500)) {
        m_cameraPushLastMessage = process->errorString();
        updateStatus(QStringLiteral("摄像头推流启动失败: %1").arg(process->errorString()));
        m_cameraPushProcess = nullptr;
        process->deleteLater();
        updateCameraStreamUi();
        return;
    }

    m_cameraPushLastMessage = QStringLiteral("推流中 %1 | %2 %3 %4fps %5")
                                  .arg(QString::fromLatin1(kLocalCameraRtspUrl))
                                  .arg(deviceName)
                                  .arg(videoSize)
                                  .arg(framerate)
                                  .arg(pixelFormat);
    updateStatus(QStringLiteral("摄像头流推送中: %1").arg(QString::fromLatin1(kLocalCameraRtspUrl)));
    updateCameraStreamUi();
}

void MainWindow::consumeProcessOutput(QProcess *process, const QString &sourceName) {
    if (!process) {
        return;
    }

    const QString text = QString::fromLocal8Bit(process->readAll());
    if (text.trimmed().isEmpty()) {
        return;
    }

    QString normalized = text;
    normalized.replace('\r', '\n');
    QString lastUsefulLine;
    for (const QString &rawLine : normalized.split('\n')) {
        QString line = rawLine.trimmed();
        if (line.isEmpty()) {
            continue;
        }

        const QString lower = line.toLower();
        const bool important = lower.contains(QStringLiteral("error")) ||
                               lower.contains(QStringLiteral("failed")) ||
                               lower.contains(QStringLiteral("denied")) ||
                               lower.contains(QStringLiteral("i/o")) ||
                               lower.contains(QStringLiteral("input")) ||
                               lower.contains(QStringLiteral("output")) ||
                               lower.contains(QStringLiteral("listening")) ||
                               lower.contains(QStringLiteral("publishing")) ||
                               lower.contains(QStringLiteral("rtsp"));
        if (!important && line.startsWith(QStringLiteral("frame="))) {
            continue;
        }
        if (!important && line.startsWith(QStringLiteral("[libx264"))) {
            continue;
        }
        if (!important && line.startsWith(QStringLiteral("Press [q]"))) {
            continue;
        }

        if (line.size() > 180) {
            line = line.left(177) + QStringLiteral("...");
        }
        lastUsefulLine = line;
    }

    if (lastUsefulLine.isEmpty()) {
        return;
    }

    if (sourceName == QStringLiteral("RTSP")) {
        m_rtspServerLastMessage = lastUsefulLine;
    } else {
        m_cameraPushLastMessage = lastUsefulLine;
    }
    updateCameraDiagnosticsLabel();
}

void MainWindow::stopProcess(QProcess *&process, int timeoutMs) {
    QProcess *target = process;
    if (!target) {
        return;
    }

    process = nullptr;
    target->blockSignals(true);
    if (target->state() != QProcess::NotRunning) {
        target->terminate();
        if (!target->waitForFinished(timeoutMs)) {
            target->kill();
            target->waitForFinished(1000);
        }
    }
    target->deleteLater();
}

void MainWindow::updateCameraStreamUi() {
    const bool serverRunning = isRunning(m_rtspServerProcess);
    const bool cameraRunning = isRunning(m_cameraPushProcess);
    if (m_startCameraStreamButton) {
        m_startCameraStreamButton->setEnabled(!cameraRunning);
    }
    if (m_stopCameraStreamButton) {
        m_stopCameraStreamButton->setEnabled(serverRunning || cameraRunning);
    }
    if (m_cameraDeviceEdit) {
        m_cameraDeviceEdit->setEnabled(!cameraRunning);
    }
    if (m_cameraSizeCombo) {
        m_cameraSizeCombo->setEnabled(!cameraRunning);
    }
    if (m_cameraFramerateCombo) {
        m_cameraFramerateCombo->setEnabled(!cameraRunning);
    }
    if (m_cameraPixelFormatCombo) {
        m_cameraPixelFormatCombo->setEnabled(!cameraRunning);
    }
    updateCameraDiagnosticsLabel();
}

void MainWindow::updateCameraDiagnosticsLabel() {
    if (!m_cameraDiagnosticsLabel) {
        return;
    }

    const QString serverState = isRunning(m_rtspServerProcess) ? QStringLiteral("运行中") : QStringLiteral("空闲");
    const QString pushState = isRunning(m_cameraPushProcess) ? QStringLiteral("运行中") : QStringLiteral("空闲");
    const QString serverMessage = m_rtspServerLastMessage.isEmpty() ? QStringLiteral("-") : m_rtspServerLastMessage;
    const QString pushMessage = m_cameraPushLastMessage.isEmpty() ? QStringLiteral("-") : m_cameraPushLastMessage;

    m_cameraDiagnosticsLabel->setText(QStringLiteral("摄像头诊断: RTSP %1 [%2] | FFmpeg %3 [%4]")
                                          .arg(serverState)
                                          .arg(serverMessage)
                                          .arg(pushState)
                                          .arg(pushMessage));
}

bool MainWindow::isChannelStreaming(int channelIndex) const {
    return m_workers[static_cast<size_t>(channelIndex)] || m_streamThreads[static_cast<size_t>(channelIndex)];
}

void MainWindow::stopChannel(int channelIndex) {
    StreamWorker *worker = m_workers[static_cast<size_t>(channelIndex)];
    QThread *thread = m_streamThreads[static_cast<size_t>(channelIndex)];

    if (channelIndex == m_selectedChannel) {
        setStreamingUiState(false);
        updateStatus(QStringLiteral("通道 %1 停止中").arg(channelIndex + 1));
    }

    if (worker) {
        QMetaObject::invokeMethod(worker, "requestStop", Qt::DirectConnection);
        QMetaObject::invokeMethod(worker, "stop", Qt::QueuedConnection);
    }

    if (thread) {
        if (!thread->wait(2000)) {
            thread->quit();
            thread->wait(1000);
        }
    }
}

void MainWindow::setStreamingUiState(bool streaming) {
    m_startButton->setEnabled(!streaming);
    m_stopButton->setEnabled(streaming);
    m_snapshotButton->setEnabled(true);
    m_sourceEdit->setEnabled(!streaming);
    m_aiEnabledCheckBox->setEnabled(true);
    m_confidenceSpinBox->setEnabled(m_channelAiEnabled[static_cast<size_t>(m_selectedChannel)]);
    m_inferenceIntervalSpinBox->setEnabled(m_channelAiEnabled[static_cast<size_t>(m_selectedChannel)]);
    m_browseButton->setEnabled(!streaming);
    m_cameraButton->setEnabled(!streaming);
    updateCameraStreamUi();
}

void MainWindow::applyCurrentAnalysisOptionsToWorker() {
    StreamWorker *worker = m_workers[static_cast<size_t>(m_selectedChannel)];
    if (!worker) {
        return;
    }

    StreamWorker::AnalysisOptions options;
    options.aiEnabled = m_channelAiEnabled[static_cast<size_t>(m_selectedChannel)];
    options.confidenceThreshold = static_cast<float>(m_channelConfidenceThresholds[static_cast<size_t>(m_selectedChannel)]);
    options.inferenceIntervalMs = m_channelInferenceIntervalsMs[static_cast<size_t>(m_selectedChannel)];

    QPointer<StreamWorker> guardedWorker(worker);
    QMetaObject::invokeMethod(worker, [guardedWorker, options]() {
        if (guardedWorker) {
            guardedWorker->updateAnalysisOptions(options);
        }
    }, Qt::QueuedConnection);
}
