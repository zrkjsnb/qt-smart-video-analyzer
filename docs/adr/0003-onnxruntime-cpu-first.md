# ADR 0003: ONNX Runtime 第一版只使用 CPU 推理

## 状态

Accepted

## 背景

智能视频分析需要接入目标检测模型。可选方案包括 ONNX Runtime CPU、ONNX Runtime GPU、TensorRT、OpenCV DNN。

GPU 方案性能更强，但依赖复杂，跨机器复现困难。

## 决策

第一版使用：

```text
ONNX Runtime CPU Execution Provider
```

模型优先选择 YOLOv8n ONNX。

## 后果

优点：

- 依赖最少。
- Windows/Linux 复现更容易。
- 更适合作为实习项目第一版。

代价：

- 推理速度有限。
- 需要通过限频和丢帧保证实时性。

GPU/TensorRT 作为后续优化，不进入第一阶段。
