# Stability Strategy

## 1. 最稳定路线

```text
FFmpeg C API
  -> sws_scale RGB
  -> QImage
  -> QWidget paintEvent
  -> ONNX Runtime CPU async inference
```

第一版不使用：

- QMediaPlayer 主播放链路。
- QOpenGLWidget。
- 硬件解码。
- CUDA / TensorRT。
- 每帧推理。
- 音频播放。

## 2. 为什么直接使用 FFmpeg

Qt Multimedia 更适合普通媒体播放。当前项目需要拿到原始视频帧做分析，所以直接使用 FFmpeg 更稳定、更可控，也更适合面试讲清楚。

直接 FFmpeg 能控制：

- RTSP transport。
- 读写 timeout。
- packet/frame 生命周期。
- 解码线程退出。
- 有界帧队列。
- 丢帧策略。
- 推理限频。

## 3. 显示策略

MVP：

```text
AVFrame -> sws_scale -> QImage -> VideoWidget
```

注意：

- 跨线程传递 QImage 时按值传递。
- UI 线程只保存自己的图像副本。
- 不跨线程共享同一个可变 QImage 实例。
- `VideoWidget` 负责缩放、居中、检测框 overlay。

后续优化：

```text
YUV420P -> QOpenGLWidget -> shader YUV to RGB
```

这只作为 P2，不作为第一阶段目标。

## 4. RTSP 稳定策略

FFmpeg options：

```text
rtsp_transport=tcp
rw_timeout=5000000
timeout=5000000
```

本地测试：

```text
MediaMTX + FFmpeg loop publish
```

推荐测试命令：

```text
ffmpeg -re -stream_loop -1 -i file.mp4 -c copy -f rtsp rtsp://localhost:8554/mystream
```

客户端测试地址：

```text
rtsp://localhost:8554/mystream
```

## 5. 线程退出策略

每个 worker 必须具备：

- `start()`
- `stop()`
- `requestStop` 标志
- 资源释放
- 状态信号

退出顺序：

```text
UI stop
  -> request stop
  -> interrupt/read loop exits
  -> release packet/frame/codec/format/sws
  -> thread quit
  -> thread wait
```

不能删除仍在运行的 QThread。

## 6. 推理策略

主方案：

```text
ONNX Runtime CPU + OpenCV preprocess/postprocess
```

模型：

```text
YOLOv8n ONNX
```

限制：

- 不追最新 YOLO。
- 不训练模型。
- 不 GPU 推理。
- 推理线程只取最新帧。
- 推理结果用 frame serial 或 timestamp 关联。

## 7. 开发顺序

```text
1. 本地视频解码显示
2. worker 线程解码
3. 本地 MediaMTX RTSP
4. RTSP 超时和重连
5. ONNX Runtime 单图推理
6. 视频帧异步推理
7. 检测框 overlay
8. 多路显示
9. QOpenGLWidget 优化
```

## 8. 简历可写边界

- 没跑通 RTSP，不写 RTSP。
- 没接 ONNX Runtime，不写 ONNX Runtime。
- 没做异步推理，不写推理线程。
- 没做多路，不写多路。
- 没做 OpenGL，不写 GPU 渲染。
