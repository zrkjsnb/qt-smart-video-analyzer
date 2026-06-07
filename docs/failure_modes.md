# Failure Modes

## 1. 启动类

| 问题 | 可能原因 | 快速判断 | 处理 |
| --- | --- | --- | --- |
| 程序启动即崩 | DLL 缺失或 ABI 不一致 | 检查运行目录和 PATH | 复制 DLL 或修正架构 |
| 空窗口打不开 | Qt Kit 配置错误 | 跑 Qt 空工程 | 固定 Qt 版本 |
| Release 能跑 Debug 不能跑 | 运行库/库版本不一致 | 检查 MSVC runtime | 统一工具链 |

## 2. FFmpeg 类

| 问题 | 可能原因 | 快速判断 | 处理 |
| --- | --- | --- | --- |
| 打不开视频 | 路径、格式、协议问题 | ffprobe/ffplay 验证 | 先用 H.264 MP4 |
| 找不到视频流 | 文件无视频或流信息异常 | 打印 stream info | 换样例 |
| 解码失败 | codec 不支持或 API 调用顺序错 | 打印 FFmpeg error | 用 send/receive 标准流程 |
| 画面颜色异常 | RGB/BGR 或 linesize 错 | 保存第一帧检查 | 修正 sws_scale 输出 |
| 播放速度异常 | 未按 pts 控制节奏 | 打印 pts/time_base | MVP 可先按 timer 显示 |

## 3. RTSP 类

| 问题 | 可能原因 | 快速判断 | 处理 |
| --- | --- | --- | --- |
| 打不开 RTSP | 流不存在或网络问题 | ffplay 验证 | 用 MediaMTX 本地流 |
| 读取卡死 | 无 timeout | 停止无响应 | 加 rw_timeout/interrupt |
| 延迟大 | 缓冲、B 帧、网络 | 打印首帧时间 | 第一版只记录不优化 |
| 断线崩溃 | 资源释放顺序错误 | 停推流测试 | 状态机重连 |

## 4. Qt 线程类

| 问题 | 可能原因 | 快速判断 | 处理 |
| --- | --- | --- | --- |
| UI 卡顿 | 解码或推理在 UI 线程 | 打印线程 ID | moveToThread |
| 停止崩溃 | 线程未退出就析构 | 关闭时复现 | quit + wait |
| 信号不触发 | 对象线程归属错误 | 打印 QObject thread | 检查 moveToThread 时机 |
| 图像偶发花屏 | 跨线程共享可变 buffer | 深拷贝测试 | QImage 按值传递 |

## 5. ONNX 类

| 问题 | 可能原因 | 快速判断 | 处理 |
| --- | --- | --- | --- |
| 模型加载失败 | 路径或 runtime 配置 | 单图 demo | 先跑官方示例 |
| 推理崩溃 | 输入 shape 错 | 打印 input shape | 固定 640x640 |
| 没检测结果 | 阈值/预处理错 | 换官方样例图 | 检查 RGB/normalize |
| 框位置错 | letterbox 映射错 | 画原图结果 | 修正 padding/scale |
| 视频卡顿 | 推理阻塞显示 | 关闭推理对比 | 异步 + 限频 |

## 6. 资源释放类

| 资源 | 必须释放 |
| --- | --- |
| AVFormatContext | `avformat_close_input` |
| AVCodecContext | `avcodec_free_context` |
| AVPacket | `av_packet_unref` / `av_packet_free` |
| AVFrame | `av_frame_unref` / `av_frame_free` |
| SwsContext | `sws_freeContext` |
| QThread | `quit` + `wait` |
| ONNX Session | RAII 自动释放 |

## 7. 复现记录模板

```text
Failure:
Date:
Environment:
Input:
Steps:
Expected:
Actual:
Logs:
Decision:
```
