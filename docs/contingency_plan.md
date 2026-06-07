# Contingency Plan

## 1. 项目一应急目标

项目一的底线是：

> 即使 ONNX、多路、OpenGL 都延期，也必须保住 Qt + FFmpeg 视频客户端 MVP。

优先保住：

- 本地视频解码显示。
- RTSP 或本地 RTSP 测试。
- UI 与解码线程分离。
- FPS 和基础状态显示。
- README 和演示截图。

## 2. 降级层级

### Level A：完整目标

```text
RTSP + FFmpeg + Qt 多线程 + ONNX Runtime + 检测框 + 多路显示
```

### Level B：稳定目标

```text
RTSP + FFmpeg + Qt 多线程 + FPS + 截图 + 基础重连
```

### Level C：保底目标

```text
本地视频 + FFmpeg 解码 + QImage 显示 + UI 不阻塞
```

### Level D：最小证据

```text
FFmpeg 解码第一帧 + Qt 显示 + 文档化解码流程
```

## 3. 依赖失败

### FFmpeg 链接失败

症状：

- 找不到头文件。
- 链接 unresolved external。
- 运行时找不到 DLL。

处理：

1. 固定 x64。
2. 打印 include/lib/bin 路径。
3. 先写最小程序打印 `av_version_info()`。
4. 不接 Qt，不接 UI。
5. 预编译包优先，vcpkg 后置。

超过 2 天：

- 暂时切到 WSL/Linux 验证 FFmpeg API。
- Windows 工程后续再修。

### OpenCV 失败

处理：

- ONNX 预处理暂时手写基础 resize/normalize。
- 或先不做 ONNX。
- 不阻塞视频客户端 MVP。

### ONNX Runtime 失败

处理：

1. 先跑官方 C++ 示例。
2. 再做单图推理。
3. 最后接入视频帧。

超过 2 天：

- 暂时用 OpenCV DNN 验证 ONNX 模型。
- 简历不写 ONNX Runtime。

## 4. RTSP 失败

### 外部 RTSP 流打不开

处理：

- 不用公网流。
- 使用 MediaMTX 本地 RTSP。
- 先用 ffplay 验证流。

### MediaMTX 也失败

处理：

- 退回本地 MP4。
- 项目接口保留 `VideoSource` 抽象。
- README 标注 RTSP 是下一阶段。

### RTSP 卡住无法退出

处理：

- 添加超时参数。
- 添加 interrupt callback。
- 停止时设置 stop flag。
- 不能直接强杀线程作为常规方案。

## 5. 线程问题

### UI 卡死

检查：

- `av_read_frame` 是否在 UI 线程。
- `sws_scale` 是否在 UI 线程。
- 推理是否在 UI 线程。

处理：

- 所有耗时工作进入 worker。
- UI 只接收 frameReady。

### 停止播放崩溃

常见原因：

- worker 还在使用 FFmpeg 资源，UI 已释放。
- QThread 未退出就析构。
- 跨线程对象生命周期混乱。

处理：

```text
requestStop
wait loop exit
release FFmpeg resources inside worker thread
emit finished
thread quit
thread wait
deleteLater
```

### 检测框和画面对不上

处理：

- 每帧分配 `serial`。
- 检测结果带 `frameSerial`。
- UI 只叠加最近匹配结果。
- 如果不同步严重，允许显示“最近一次检测结果”，但 README 说明策略。

## 6. 性能问题

### FPS 低

降级顺序：

1. 降低视频分辨率。
2. 降低显示刷新频率。
3. ONNX 每 N 帧推理。
4. 推理只取最新帧。
5. 暂停多路。
6. 后续再做 OpenGL。

### CPU 占用高

处理：

- 单路优先。
- 模型使用 YOLOv8n。
- 限制推理频率。
- 不每帧 sws_scale 多份拷贝。

### 内存增长

检查：

- `av_packet_unref`。
- `av_frame_unref`。
- `sws_freeContext`。
- 队列是否有上限。
- QImage 是否无限缓存。

## 7. ONNX 结果问题

### 没有检测框

检查：

- 输入通道顺序 RGB/BGR。
- 归一化是否正确。
- 模型输入尺寸。
- 输出解析格式。
- confidence 阈值是否过高。

### 框位置错

检查：

- letterbox padding。
- scale ratio。
- x/y/w/h 格式。
- 原图和显示控件缩放比例。

## 8. 演示故障

演示前准备：

- 本地 MP4。
- MediaMTX 流。
- 截图。
- 录屏。
- README 架构图。

如果现场 RTSP 不工作：

- 切本地 MP4。
- 讲明 RTSP 使用 MediaMTX 本地测试过。

如果 ONNX 不工作：

- 关闭推理。
- 演示视频链路。
- 展示单图推理截图或文档。

## 9. 简历降级表

| 实际完成 | 简历写法 |
| --- | --- |
| 本地视频显示 | FFmpeg 本地视频解码显示 |
| RTSP 稳定 | 支持 RTSP 网络流接入 |
| worker 线程 | 解码线程与 UI 线程解耦 |
| ONNX 单图 | 完成 ONNX Runtime 单图推理验证 |
| ONNX 视频 | 实现视频帧异步推理和检测框展示 |
| 多路稳定 | 支持多路视频源独立启动和显示 |

没完成的行不写。
