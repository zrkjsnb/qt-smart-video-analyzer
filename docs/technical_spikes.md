# Technical Spikes

## 1. Spike 目标

技术 spike 是小实验，不追求架构完整，只验证某个高风险点能否跑通。

每个 spike 控制在 0.5-2 天内。

如果超过 2 天没有结果，需要降级或换方案。

## 2. Spike 列表

### Spike 1：Qt + CMake 空窗口

目标：

- 验证 Qt Widgets 工程能编译运行。

验收：

- 出现一个 MainWindow。

### Spike 2：FFmpeg 打印版本

目标：

- 验证 FFmpeg include/lib/dll 配置。

验收：

- 程序能打印 `av_version_info()`。

### Spike 3：解码本地视频第一帧

目标：

- 验证 FFmpeg 解封装、解码、sws_scale。

验收：

- 从 MP4 中保存或显示第一帧 RGB 图像。

### Spike 4：QWidget 显示连续帧

目标：

- 验证 QImage + paintEvent 播放路线。

验收：

- 本地视频能连续显示。
- UI 不明显卡死。

### Spike 5：worker 线程解码

目标：

- 验证 QObject + moveToThread。

验收：

- 解码发生在 worker 线程。
- UI 线程只显示。
- stop 后线程退出。

### Spike 6：MediaMTX 本地 RTSP

目标：

- 验证本地 RTSP 测试链路。

验收：

- ffplay 能播放 `rtsp://localhost:8554/mystream`。
- 客户端能打开该流。

### Spike 7：ONNX Runtime 单图推理

目标：

- 验证 ONNX Runtime CPU 配置。

验收：

- 对单张图片跑出检测结果。

### Spike 8：检测框坐标映射

目标：

- 验证 letterbox 后坐标能映射回原图。

验收：

- 检测框位置和原图目标基本对齐。

### Spike 9：异步推理不阻塞显示

目标：

- 验证推理线程和显示线程解耦。

验收：

- 推理开启后，视频仍持续刷新。
- 推理慢时丢弃旧帧。

## 3. Spike 记录模板

```text
Spike:
Date:
Goal:
Approach:
Result:
Decision:
Follow-up:
```

## 4. 降级方案

如果 FFmpeg 配置卡住：

- 先用命令行 ffmpeg/ffplay 验证视频源。
- 再做 C++ 链接。

如果 RTSP 卡住：

- 退回本地视频。
- 再用 MediaMTX 本地流。
- 最后再尝试外部流。

如果 ONNX Runtime 卡住：

- 先用官方 C++ demo。
- 再接入本项目。
- 必要时用 OpenCV DNN 做临时验证。
