# Development Guide

## 1. 项目目标

项目名称：

> 基于 Qt + FFmpeg + ONNX Runtime 的智能视频流分析客户端

目标不是简单做播放器，而是做一个可以用于实习投递的智能视频客户端原型。它必须同时体现：

- Qt 客户端工程能力。
- FFmpeg 音视频流处理能力。
- 多线程实时处理能力。
- ONNX Runtime 模型部署能力。
- OpenCV 图像预处理和可视化能力。

## 2. 功能分级

### P0：必须完成

这些功能完成后，项目可以作为简历主项目。

- CMake + Qt Widgets 工程。
- 本地视频文件解码显示。
- RTSP 拉流解码显示。
- UI 线程和解码线程分离。
- 有界帧队列。
- FPS 显示。
- 截图保存。
- 基础断线重连。
- README 运行说明和架构说明。

### P1：竞争力增强

这些功能完成后，项目可以从普通视频客户端升级为智能分析客户端。

- ONNX Runtime 接入。
- YOLOv8n/YOLO11n 或其他轻量检测模型推理。
- 图像预处理、NMS 后处理。
- 检测框绘制。
- 推理限频和丢帧策略。
- 告警日志。
- 单路/四路切换。

### P2：高级加分

这些功能可以放在后期，不影响先投实习。

- QOpenGLWidget + YUV420P GPU 渲染。
- 端到端延迟统计。
- 录像片段保存。
- 多路流配置文件。
- 模型热切换。
- 检测区域 ROI 配置。

## 3. 推荐模块划分

```text
src/
  main.cpp
  mainwindow.cpp
  stream_worker.cpp
  frame_queue.cpp
  video_frame.cpp
  video_widget.cpp
  inference_worker.cpp
  onnx_detector.cpp
  detection_result.cpp
  stream_config.cpp
  app_logger.cpp

include/
  mainwindow.h
  stream_worker.h
  frame_queue.h
  video_frame.h
  video_widget.h
  inference_worker.h
  onnx_detector.h
  detection_result.h
  stream_config.h
  app_logger.h
```

第一周只需要实现：

- `main.cpp`
- `mainwindow`
- `stream_worker`
- `video_frame`
- `video_widget`

不要一开始就把所有类写满。先跑通视频链路，再逐步拆分。

## 4. 线程模型

第一版：

```text
UI Thread
  |
  | start/stop
  v
StreamWorker Thread
  |
  | decoded VideoFrame
  v
UI Display
```

第二版：

```text
UI Thread
  |
  | start/stop/config
  v
StreamWorker Thread
  |
  | decoded VideoFrame
  v
FrameQueue
  |
  +--> VideoWidget
  |
  +--> InferenceWorker Thread
          |
          v
      DetectionResult
          |
          v
      UI Overlay
```

设计要求：

- UI 线程只处理界面刷新和用户交互。
- FFmpeg 拉流、解封装、解码放在工作线程。
- ONNX 推理放在独立工作线程。
- 线程之间通过 Qt signal/slot 或有界队列传递数据。
- 队列达到上限时丢弃旧帧，优先保证实时性。

## 5. 关键数据结构

### VideoFrame

建议字段：

```text
width
height
format
pts
serial
timestampMs
image or raw buffer
```

注意：

- 第一版可以用 `QImage` 传递 RGB 帧，方便显示。
- 后续如果做 GPU 渲染，再保留 YUV420P 三平面数据。
- 不要跨线程传递指向 FFmpeg 内部缓冲区的裸指针。

### DetectionResult

建议字段：

```text
frameSerial
timestampMs
classId
className
score
x
y
width
height
```

注意：

- 检测框坐标统一使用原始视频坐标。
- UI 绘制时再按显示控件尺寸缩放。
- 用 `frameSerial` 或 `timestampMs` 关联检测结果和视频帧。

## 6. FFmpeg 实现要点

第一版流程：

```text
avformat_open_input
avformat_find_stream_info
find video stream
avcodec_find_decoder
avcodec_alloc_context3
avcodec_parameters_to_context
avcodec_open2
av_read_frame
avcodec_send_packet
avcodec_receive_frame
sws_scale to RGB
emit frameReady
```

必须理解：

- `AVFormatContext` 负责封装格式和流信息。
- `AVCodecContext` 负责解码。
- `AVPacket` 是压缩后的编码数据。
- `AVFrame` 是解码后的原始帧。
- `pts` 和 `time_base` 用于时间戳换算。
- RTSP 不是文件，读取失败和超时要单独处理。

## 7. ONNX 推理实现要点

第一版可以只做 CPU 推理。

流程：

```text
QImage / cv::Mat
resize + letterbox
BGR/RGB convert
normalize
HWC to CHW
ONNX Runtime inference
decode boxes
NMS
map boxes back to original frame
emit detectionReady
```

必须理解：

- 模型输入尺寸通常固定，如 640x640。
- 原视频宽高比例不同，需要 letterbox。
- 检测框映射回原图时要减去 padding，再除以缩放比例。
- 推理慢时不能阻塞视频显示。

## 8. 里程碑

### M1：本地视频显示

验收：

- 能选择一个视频文件。
- 能显示画面。
- 能看到 FPS。

### M2：RTSP 显示

验收：

- 能输入 RTSP URL。
- 能显示网络流。
- 网络断开后不会导致程序崩溃。

### M3：线程解耦

验收：

- UI 操作不卡顿。
- 停止播放能够释放线程和 FFmpeg 资源。
- 能画出线程模型图。

### M4：ONNX 检测

验收：

- 能在视频上看到检测框。
- 能解释前处理、后处理、坐标映射。
- 推理慢时视频仍能正常播放。

### M5：多路显示

验收：

- 支持 1/4 分屏。
- 每一路可以独立启动和停止。
- 每一路显示自己的 FPS 和状态。

## 9. 代码规范

- 类名使用 PascalCase，如 `StreamWorker`。
- 函数名使用 camelCase，如 `startStream`。
- 成员变量建议使用 `m_` 前缀，如 `m_running`。
- 资源释放使用 RAII，避免手动散落释放。
- FFmpeg 指针优先用自定义 deleter 包装。
- UI 和业务逻辑分离，避免在 `MainWindow` 里堆满所有逻辑。
- 日志中记录流地址时注意隐藏账号密码。

## 10. 风险清单

- Windows 下 FFmpeg/OpenCV/ONNX Runtime 依赖配置复杂。
- RTSP 流不稳定，先准备本地视频作为兜底演示。
- ONNX 模型输出格式可能和教程不同，需要单独适配。
- QImage 跨线程传递要注意深拷贝和生命周期。
- 多路视频会迅速增加 CPU 压力，必须限频推理。

## 11. 简历素材草稿

完成 P0 后可写：

```text
- 基于 Qt Widgets 与 FFmpeg 实现视频流客户端，支持本地视频和 RTSP 网络流接入，完成解封装、解码、格式转换与界面显示。
- 设计解码线程与 UI 线程分离的播放架构，通过有界帧队列传递视频帧，避免 UI 阻塞并限制内存增长。
```

完成 P1 后可写：

```text
- 集成 ONNX Runtime 部署轻量目标检测模型，完成视频帧预处理、异步推理、NMS 后处理和检测框坐标映射，实现实时视频智能分析。
- 针对推理耗时高于视频帧间隔的场景设计限频和丢帧策略，保证视频显示实时性。
```
