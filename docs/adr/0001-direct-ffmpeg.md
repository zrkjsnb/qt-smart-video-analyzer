# ADR 0001: 直接使用 FFmpeg 作为主视频链路

## 状态

Accepted

## 背景

项目需要支持 RTSP、本地视频、解码帧获取、异步推理、丢帧策略和后续检测框叠加。Qt Multimedia 可以做普通播放，但抽象层较高，不利于控制 packet/frame、线程、timeout 和重连。

## 决策

主链路直接使用 FFmpeg C API：

```text
avformat -> avcodec -> swscale -> VideoFrame
```

Qt Multimedia 不作为主播放链路。

## 后果

优点：

- 能直接展示 FFmpeg 解封装和解码能力。
- 线程、队列、丢帧、重连更可控。
- 适合后续接入 ONNX 推理。

代价：

- 依赖配置更复杂。
- 需要自己管理 FFmpeg 资源生命周期。
- 需要自己做错误处理和状态机。
