# Feasibility Review

## 1. 结论

本项目可行，但必须分阶段推进。

推荐路线：

```text
MVP：FFmpeg 解码 + QImage 显示 + 单路 RTSP
增强：线程队列 + 断线重连 + 截图 + FPS
智能：ONNX Runtime + YOLO 检测 + 异步推理
优化：多路显示 + 推理限频 + QOpenGLWidget YUV 渲染
```

不要一开始就做 GPU 渲染、硬件解码和多路 ONNX 推理。那会把依赖、线程、性能问题同时引爆。

## 2. 开源与官方参考

参考项目：

- OBS Studio：大型 C/C++、Qt、实时视频软件，证明方向成熟，但范围远超个人项目。
- QtAV：Qt + FFmpeg 播放框架，证明 Qt/FFmpeg 播放路线可行，也提示 OpenGL/硬件加速应作为后期优化。
- ONNX Runtime examples：官方 C/C++ 推理示例来源。

官方文档：

- FFmpeg demuxing/decoding。
- Qt QThread。
- Qt QOpenGLWidget。
- ONNX Runtime C++ API。
- Ultralytics YOLO export。
- OpenCV YOLO DNN tutorial。

## 3. 可行技术路线

### 视频解码

第一阶段使用 FFmpeg C API：

```text
avformat_open_input
avformat_find_stream_info
av_find_best_stream
avcodec_send_packet
avcodec_receive_frame
sws_scale
```

第一版只处理视频流，不处理音频。这样可以降低复杂度，并且项目定位是视频分析客户端，不是完整播放器。

### 视频显示

第一阶段：

```text
AVFrame -> sws_scale RGB -> QImage -> QWidget paintEvent
```

优点：

- 实现简单。
- 调试方便。
- 适合先验证链路。

第二阶段可选：

```text
AVFrame YUV420P -> QOpenGLWidget -> shader YUV to RGB
```

注意：

- QOpenGLWidget 涉及 OpenGL 上下文。
- 多窗口、多线程、纹理共享容易踩坑。
- 没完成前不写进简历。

### 线程模型

采用 Qt 官方推荐的 worker object 思路：

```text
QObject worker -> moveToThread(QThread)
```

不要在 `MainWindow` 里直接解码。

不要优先选择继承 `QThread` 写全部业务逻辑。

### ONNX 推理

第一版只做 CPU 推理。

推理策略：

- 不每帧推理。
- 推理线程只取最新帧。
- 推理结果用 frame serial 或 timestamp 关联画面。
- 推理慢时丢弃旧帧，保证实时性。

### 模型选择

优先：

- YOLOv8n ONNX
- YOLO11n ONNX

不优先：

- 大模型。
- 自己训练模型。
- TensorRT。
- CUDA。

## 4. 稳定性设计

### 有界队列

所有帧队列必须有上限。

队列满时：

```text
drop oldest frame
push newest frame
```

理由：

- 视频分析更看重实时性。
- 旧帧堆积会造成延迟越来越大。
- 内存不能无限增长。

### 线程退出

每个 worker 必须支持：

- start。
- stop。
- interruption request。
- resource cleanup。

退出流程：

```text
UI stop
  |
  v
requestInterruption
  |
  v
decoder loop exits
  |
  v
release FFmpeg resources
  |
  v
thread quit + wait
```

### RTSP 重连

状态机：

```text
Idle -> Connecting -> Playing -> Reconnecting -> Playing
```

要求：

- 用户主动停止时不重连。
- 重连次数有限制。
- 重连间隔可配置。
- UI 显示当前状态。

## 5. 风险与应对

| 风险 | 影响 | 应对 |
| --- | --- | --- |
| Windows 依赖配置复杂 | 开发启动慢 | 先用预编译包或 vcpkg，不源码编译 |
| RTSP 不稳定 | 调试困难 | 准备本地视频作为兜底 |
| ONNX CPU 推理慢 | 显示卡顿 | 推理限频，推理线程只取最新帧 |
| 多路视频 CPU 高 | 掉帧 | 先单路，后四路；多路时降低推理频率 |
| QImage 拷贝开销 | 性能下降 | MVP 接受，后期再做 YUV/OpenGL |
| 线程释放不干净 | 崩溃/卡死 | 每个 worker 明确 stop 和 cleanup |

## 6. 决策记录

### 决策 1：第一版不用 QOpenGLWidget

原因：

- QImage 显示足够验证业务链路。
- OpenGL 会引入额外上下文问题。
- 后续做成优化项更适合面试讲“迭代和取舍”。

### 决策 2：第一版不用音频

原因：

- 项目目标是智能视频分析。
- 音频播放和音视频同步会拉大范围。
- 如果后面投音视频岗，再补充音视频同步专题。

### 决策 3：第一版 ONNX 只做 CPU

原因：

- 依赖最稳定。
- 跨 Windows/Linux 更简单。
- GPU/TensorRT 可以作为未来优化，不影响实习投递。

## 7. 进入开发前的检查清单

- [ ] Qt Widgets 空工程能编译。
- [ ] CMake 能找到 Qt。
- [ ] FFmpeg 头文件和库能链接。
- [ ] 本地视频样例准备好。
- [ ] RTSP 测试源准备好。
- [ ] 日志输出准备好。
- [ ] 所有 worker 有停止方案。
