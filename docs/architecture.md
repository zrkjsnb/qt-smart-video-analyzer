# Architecture

## 1. 总体目标

本项目是一个智能视频流分析客户端。核心链路是：

```text
Video Source
  |
  | file / RTSP
  v
FFmpeg Decode
  |
  | VideoFrame
  v
Display Pipeline  +  Inference Pipeline
  |                    |
  v                    v
Qt Video UI       ONNX Detection
  |                    |
  +---------+----------+
            |
            v
      Overlay Results
```

设计重点：

- 播放显示要实时。
- 模型推理不能阻塞播放。
- 多路视频不能让 UI 线程卡死。
- 出错和断线要能恢复，而不是直接崩溃。

## 2. 模块划分

```text
MainWindow
  |
  +-- StreamPanel
  |     |
  |     +-- VideoWidget
  |     +-- StatusBar/FPS
  |
  +-- StreamController
        |
        +-- StreamWorker
        |     |
        |     +-- FFmpegDecoder
        |
        +-- FrameQueue
        |
        +-- InferenceWorker
              |
              +-- OnnxDetector
```

模块职责：

- `MainWindow`：主界面，负责创建视频窗口、菜单、工具栏、日志面板。
- `StreamPanel`：单路视频的 UI 容器，包含画面、状态、FPS、告警信息。
- `VideoWidget`：负责显示视频帧和检测框。
- `StreamController`：单路视频的控制器，负责启动、停止、状态切换。
- `StreamWorker`：工作线程对象，负责拉流、解封装、解码。
- `FFmpegDecoder`：封装 FFmpeg API，避免业务代码散落 FFmpeg 细节。
- `FrameQueue`：有界帧队列，用于线程间传递视频帧。
- `InferenceWorker`：推理线程对象，按策略取帧并调用模型。
- `OnnxDetector`：封装 ONNX Runtime 初始化、推理、后处理。

## 3. 线程模型

第一阶段线程模型：

```text
UI Thread
  |
  | start(url)
  v
StreamWorker Thread
  |
  | frameReady(VideoFrame)
  v
UI Thread Display
```

第二阶段线程模型：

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
  +--> UI Display Path
  |
  +--> InferenceWorker Thread
          |
          | DetectionResult
          v
      UI Overlay Path
```

第三阶段多路模型：

```text
MainWindow
  |
  +-- StreamController 1
  +-- StreamController 2
  +-- StreamController 3
  +-- StreamController 4
```

每一路视频拥有自己的：

- 解码 worker。
- 状态机。
- 帧队列。
- 推理任务节流策略。

可以共享：

- 模型文件。
- 日志系统。
- 配置系统。

## 4. 状态机

单路视频流状态：

```text
Idle
  |
  v
Connecting
  |
  v
Playing
  |
  +--> Reconnecting
  |       |
  |       v
  |    Playing
  |
  +--> Stopping
          |
          v
        Idle
```

状态说明：

- `Idle`：未启动。
- `Connecting`：正在打开文件或 RTSP。
- `Playing`：正常解码显示。
- `Reconnecting`：网络流读取失败后重试。
- `Stopping`：用户停止，释放资源。

设计要求：

- 用户停止时优先响应停止，不继续重连。
- 重连次数和间隔要可配置。
- 状态变化要通知 UI。

## 5. 数据流

### 解码显示流

```text
AVPacket
  |
  v
AVFrame
  |
  | sws_scale
  v
VideoFrame
  |
  v
VideoWidget
```

第一版 `VideoFrame` 可以存 `QImage`。

后续性能优化时，可以扩展为：

```text
Y plane
U plane
V plane
pts
width
height
lineSize
```

### 推理检测流

```text
VideoFrame
  |
  | convert to cv::Mat
  v
letterbox resize
  |
  v
ONNX Runtime inference
  |
  v
decode output
  |
  v
NMS
  |
  v
map boxes to original frame
  |
  v
DetectionResult
```

## 6. 帧队列策略

队列必须有上限。

推荐策略：

- 显示队列：保留最新帧，旧帧可丢弃。
- 推理队列：只保留最新待推理帧。
- 多路场景：每路限制最大缓存，避免单路异常拖垮整个进程。

伪代码：

```text
push(frame):
  if queue is full:
    drop oldest frame
  queue.push(frame)
```

原因：

- 视频分析更重视实时性，而不是每一帧都处理。
- 推理耗时不可控，旧帧堆积会导致画面和检测结果严重滞后。

## 7. 错误处理

需要处理的错误：

- 文件不存在。
- RTSP 地址无效。
- 网络超时。
- 解码器打开失败。
- 读取 packet 失败。
- ONNX 模型加载失败。
- 模型输入尺寸不匹配。

处理原则：

- 后台线程不直接弹窗。
- 错误通过信号传给 UI。
- UI 展示人能看懂的错误信息。
- 日志保留详细错误码。

## 8. 后续扩展点

- YUV GPU 渲染。
- ROI 检测区域。
- 录像和回放。
- 模型配置文件。
- 多模型切换。
- 延迟统计面板。
