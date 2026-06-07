# Development Log

## 2026-06-05: Qt 工程骨架与模拟视频流

### 已完成

- 搭建 `CMake + Qt Widgets` 工程。
- 使用 Qt 5.15.2 MinGW 8.1 工具链完成编译。
- 实现 `MainWindow` 主窗口。
- 实现 `VideoWidget` 自定义视频显示控件。
- 实现 `StreamWorker` 模拟视频流 worker。
- 使用 `QThread + QObject::moveToThread` 将视频帧生成逻辑放到 worker 线程。
- 使用 `QTimer` 在 worker 线程中定时生成模拟视频帧，避免阻塞线程事件循环。
- 使用 `windeployqt` 部署运行依赖。

### 验证结果

- CMake configure 成功。
- CMake build 成功。
- 程序可启动。
- 点击 `Start synthetic stream` 后可显示模拟视频流、帧号和 FPS。

### 当前可执行文件

```text
build/QtSmartVideoAnalyzer.exe
```

### 当前构建命令

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' -S . -B build -G 'MinGW Makefiles' -DCMAKE_PREFIX_PATH=D:/QT/5.15.2/mingw81_64 -DCMAKE_CXX_COMPILER=D:/QT/Tools/mingw810_64/bin/g++.exe -DCMAKE_MAKE_PROGRAM=D:/QT/Tools/mingw810_64/bin/mingw32-make.exe
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
& 'D:\QT\5.15.2\mingw81_64\bin\windeployqt.exe' 'build\QtSmartVideoAnalyzer.exe'
```

## 面试复盘

### 为什么 UI 线程不能直接处理视频流？

Qt 的 UI 线程负责事件循环、绘制和用户交互。如果在 UI 线程里做拉流、解码或 AI 推理，网络阻塞或计算耗时会导致窗口卡死。当前版本先用 `StreamWorker` 模拟视频流，后续 FFmpeg 解码也会放在 worker 线程中。

### 为什么 worker 里使用 QTimer，而不是 while 死循环？

如果 worker 的 slot 里写死循环，线程事件循环会被占住，`stop()` 这类 queued signal 可能无法及时执行。当前设计使用 `QTimer` 定时触发 `produceFrame()`，worker 线程的事件循环保持可响应，停止和资源释放更稳定。

### 为什么先使用 QImage 作为视频帧载体？

第一阶段目标是验证 `worker -> UI` 的跨线程显示链路。`QImage` 是 Qt 常用图像类型，按值传递时生命周期清晰，适合先跑通 MVP。后续接入 FFmpeg 后，可以先使用 `sws_scale` 转 RGB，再封装为 `QImage` 显示；性能优化阶段再考虑 YUV + OpenGL。

### 后续替换点

当前：

```text
StreamWorker::makeSyntheticFrame()
```

后续替换为：

```text
FFmpeg av_read_frame
  -> avcodec_send_packet
  -> avcodec_receive_frame
  -> sws_scale
  -> QImage
  -> frameReady
```

这样主窗口和显示控件不需要大改。

## 下一步

1. 增加 `FfmpegDecoder` 类。
2. 先链接 FFmpeg 并打印版本。
3. 再读取本地 MP4 的第一帧。
4. 最后将本地视频帧接入 `VideoWidget`。

## 2026-06-05: FFmpeg 最小接入

### 已完成

- 将本机已有的 MinGW 兼容 FFmpeg 开发包复制到 `third_party/ffmpeg`，保证项目依赖尽量自包含。
- CMake 接入 `third_party/ffmpeg/include` 与 `third_party/ffmpeg/lib`。
- 链接 `avformat`、`avcodec`、`avutil`、`swscale` 四个最小视频链路库。
- 新增 `ffmpeg_info` 模块，在主窗口显示 `av_version_info()` 和各库版本号。
- Windows 构建后自动复制 FFmpeg 运行时 DLL 到 `build` 目录。

### 验证结果

- CMake configure 成功。
- CMake build 成功。
- 程序启动成功，主窗口能显示 FFmpeg/avformat/avcodec/avutil/swscale 版本信息。

### 面试复盘

`ffmpeg.exe` 是命令行工具，不等于 C++ 开发包。C++ 项目需要头文件完成编译，需要 import library 完成链接，还需要 DLL 完成运行期加载。

第一步先验证 `av_version_info()`，是为了把环境问题和解码逻辑问题拆开。版本验证通过后，后续如果本地视频解码失败，就可以优先排查输入流、解码器、像素格式转换和线程退出，而不是怀疑基础依赖链路。

## 2026-06-05: 本地 MP4 解码显示

### 已完成

- 使用 FFmpeg 命令行在 `resources/samples/test_pattern.mp4` 生成稳定的本地 H.264/YUV420P 测试视频。
- 新增 `FfmpegDecoder`，封装 FFmpeg 解封装、解码、像素格式转换和资源释放。
- 实现 `av_read_frame -> avcodec_send_packet -> avcodec_receive_frame -> sws_scale -> QImage` 链路。
- `StreamWorker` 启动时优先打开项目内样例视频；如果打开或解码失败，自动回退到 synthetic stream。
- 将按钮文案从 `Start synthetic stream` 调整为 `Start sample video`。

### 验证结果

- CMake configure 成功。
- CMake build 成功。
- GUI 验证通过：点击 Start 后显示彩条测试视频，状态显示 `Playing FFmpeg sample 640x360 @ 25.0 FPS`。

### 面试复盘

这一阶段已经不只是环境验证，而是真正跑通了最小视频解码显示链路。可重点讲清楚三件事：

1. `AVFormatContext` 负责输入和解封装，`AVCodecContext` 负责解码。
2. `AVPacket` 是压缩数据，`AVFrame` 是解码后的原始图像数据。
3. `sws_scale` 将 YUV420P 转成 RGB24，是为了先用 Qt 的 `QImage/QPainter` 稳定显示；后续性能优化再考虑 YUV + OpenGL。

## 2026-06-05: 视频源输入与解码自检

### 已完成

- 主窗口新增 Source 输入框和 Browse 按钮。
- `StreamWorker` 改为接收外部 source，不再硬编码样例视频路径。
- 新增 `source_paths` 模块，统一处理默认样例路径、网络流判断和 source 展示名。
- 新增 `DecodeSelfTest` 目标，用于命令行验证本地视频第一帧解码。

### 验证结果

- CMake configure 成功。
- CMake build 成功。
- `DecodeSelfTest.exe` 运行成功，输出 `Decode self-test OK: frame=640x360`。
- GUI 可启动，窗口增加 Source 输入框，默认填入项目内样例视频路径。

### 面试复盘

Source 输入框不是简单 UI 改动，而是把项目从固定 demo 推进到真实视频客户端形态。面试时可以强调：本地文件、RTSP、HTTP 流在 FFmpeg 侧都可以被视为输入 source，差别主要在网络超时、重连、缓冲和错误恢复策略。

`DecodeSelfTest` 的意义是排障分层：先证明 FFmpeg 解码链路，再验证 Qt 线程和显示链路。这样回答问题时会显得有工程方法，而不是只说“我调试一下”。

## 2026-06-05: RTSP/网络流超时与中断

### 已完成

- `FfmpegDecoder` 增加 `OpenOptions`，支持网络调优、打开超时、读帧超时和 RTSP TCP 传输配置。
- 接入 FFmpeg `interrupt_callback`，用于打断 `avformat_open_input`、`avformat_find_stream_info`、`av_read_frame` 等可能阻塞的调用。
- `StreamWorker` 增加 `requestStop()`，UI 停止时先通过 DirectConnection 设置原子中断标志，再通过 queued stop 在 worker 线程释放资源。
- 网络流打开时默认启用 `rtsp_transport=tcp`、`fflags=nobuffer`、`flags=low_delay`、`max_delay=500000`。
- 网络读帧失败时最多重连 3 次，失败后回退 synthetic stream。
- `DecodeSelfTest` 支持传入网络源参数。

### 验证结果

```powershell
.\build\DecodeSelfTest.exe
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/not_exist
```

- 本地 MP4 自检成功，输出 `frame=640x360`。
- 未开启的本地 RTSP 地址在超时后返回 `Open input failed: interrupted or timed out`，没有长期卡死。

### 面试复盘

这一阶段的核心不是“支持 RTSP 字符串”，而是“网络异常可控”。只把拉流放到 worker 线程并不能解决所有问题，因为 worker 线程也可能被 FFmpeg 阻塞。`interrupt_callback + atomic stop flag` 是这个阶段最值得讲的技术点。

## 2026-06-05: 本地 RTSP 闭环演示

### 已完成

- 下载 MediaMTX 到 `tools/mediamtx`。
- 新增 `tools/start_rtsp_server.ps1` 启动本地 RTSP 服务。
- 新增 `tools/push_sample_rtsp.ps1` 将项目内样例视频推送到 `rtsp://127.0.0.1:8554/sample`。
- 新增 `docs/rtsp_demo.md` 记录演示流程和排错方法。
- 使用 `DecodeSelfTest` 成功拉取本地 RTSP 流并解码第一帧。

### 验证结果

```powershell
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/sample
```

输出：

```text
Decode self-test OK: frame=640x360 source=rtsp://127.0.0.1:8554/sample
```

### 面试复盘

本地 RTSP 闭环让项目具备可复现的演示环境。没有真实摄像头时，也能证明客户端具备 RTSP 拉流、H.264 解码和显示链路能力。这个方案比随便找公网 RTSP 地址更稳定，也更容易解释工程排障方法。

## 2026-06-05: 电脑摄像头 RTSP 推流

### 已完成

- 使用 FFmpeg DirectShow 枚举本机视频设备，确认 `Integrated Camera` 可用。
- 查询摄像头支持的采集格式，选择 `640x360 @ 30 FPS` 作为默认演示配置。
- 新增 `tools/list_dshow_devices.ps1`。
- 新增 `tools/push_camera_rtsp.ps1`，将摄像头编码为 H.264 并推送到 `rtsp://127.0.0.1:8554/camera`。
- GUI 新增 `Camera RTSP` 快捷按钮。
- `stop_rtsp_demo.ps1` 支持清理摄像头推流进程。

### 验证结果

```powershell
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/camera
```

输出：

```text
Decode self-test OK: frame=640x360 source=rtsp://127.0.0.1:8554/camera
```

### 面试复盘

摄像头没有直接绕过项目链路，而是被转成 RTSP 后再由客户端拉取。这样可以复用已有的 source 输入、FFmpeg 解码、网络超时、中断和重连策略，也更贴近真实监控客户端的工作方式。

## 2026-06-05: 摄像头 RTSP 低延迟优化

### 问题

- 摄像头 RTSP 首版演示延迟约 4-5 秒。
- MediaMTX 日志出现 `reader is too slow, discarding ... frames`。

### 调整

- `tools/push_camera_rtsp.ps1`：
  - 降低 DirectShow `rtbufsize`。
  - x264 改为 `ultrafast + zerolatency`。
  - 关闭 B 帧、lookahead。
  - 设置 `muxdelay=0`、`muxpreload=0`、`flush_packets=1`。
- `FfmpegDecoder::OpenOptions`：
  - 增加 `analyzeDurationUs`、`probeSizeBytes`、`maxDelayUs`、`socketBufferSizeBytes`。
  - 网络源降低 probe/analyze/reorder 延迟，保留 1MB socket buffer 应对短时抖动。
- `StreamWorker`：
  - 本地文件仍按 FPS 定时播放。
  - 网络源进入 low-latency mode，使用 `QTimer(0)` 连续读取 RTSP 数据，避免 reader 落后。

### 验证结果

- 构建通过。
- 本地 MP4 自检通过。
- 摄像头 RTSP 复测后主观延迟明显下降，用户反馈“几乎可以做到实时”。

### 面试复盘

这个优化说明项目不是只停留在“能拉流”，而是能根据日志定位实时流延迟问题。核心判断是：服务端报 reader too slow，说明客户端消费链路慢；对 RTSP 实时流不能像本地文件一样按 FPS 慢慢读，而要持续读取并追最新帧。

## 2026-06-05: 运行统计与截图保存

### 已完成

- GUI 顶部增加 `Frame/FPS/Size` 运行统计。
- `Start sample video` 改为 `Start`。
- `VideoWidget` 增加 `currentFrame()` 和 `hasFrame()`。
- GUI 增加 `Snapshot` 按钮。
- 当前帧保存到项目内 `captures/` 目录。

### 面试复盘

运行统计让项目从“主观感觉流畅”变成“可观测”。截图保存则能作为演示、复盘和后续 AI 检测效果对比的证据。后续可在这一栏继续扩展解码耗时、渲染耗时、丢帧数和端到端延迟。

## 2026-06-05: 单路/四宫格视频墙布局

### 已完成

- `MainWindow` 从单个 `VideoWidget` 扩展为 4 个视频通道。
- GUI 增加 `Single` / `2x2` 按钮，支持单路大画面和四宫格布局切换。
- 当前播放链路连接到主通道，其余 3 个通道作为多路显示占位。
- `Snapshot` 和 `Frame/FPS/Size` 统计继续跟随主通道，保证原有功能不被破坏。
- `VideoWidget` 最小尺寸调整为 `320x180`，四宫格布局下更适合普通窗口尺寸。
- 状态栏 overlay 使用省略显示，避免四宫格小窗口中文本溢出。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
```

- 构建通过。
- 本地 MP4 解码自测通过，输出 `frame=640x360`。

### 面试复盘

这一阶段的重点不是“已经接入 4 路 RTSP”，而是先把视频墙显示矩阵稳定下来。多路视频客户端可以拆成两层：显示层负责通道布局、帧绘制和状态展示；数据层负责每一路 source 的拉流、解码、超时、重连和丢帧策略。先完成显示层，可以降低后续接多 worker 时的耦合风险。

## 2026-06-05: 多通道 source 绑定与独立 worker

### 已完成

- GUI 增加 `Channel 1-4` 下拉框。
- 每个通道保存自己的 Source，切换通道时 Source 输入框同步切换。
- `Start` / `Stop` 作用于当前选中通道。
- 每个通道拥有独立 `QThread + StreamWorker`，不同通道可以分别启动不同视频源。
- `Single` 模式显示当前选中通道，`2x2` 模式显示全部通道。
- `Snapshot` 保存当前选中通道的画面。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
```

- 构建通过。
- 本地 MP4 解码自测通过。

### 面试复盘

这一阶段把“四宫格占位”推进到了真正的多通道模型。核心点是：UI 不直接关心 FFmpeg，MainWindow 只维护通道索引、source、worker/thread 和 VideoWidget 的绑定关系。每一路 source 都有独立生命周期，某一路卡住、停止或重连，不应该直接影响其他通道。

## 2026-06-05: 通道点击选择与高亮反馈

### 已完成

- `VideoWidget` 增加 `clicked` 信号。
- 点击四宫格中的任意画面，可以同步选中对应 `Channel`。
- 当前选中通道显示蓝色高亮边框。
- 选中通道会同步影响 Source 输入框、Start/Stop 状态和 Snapshot 目标。

### 面试复盘

多路客户端的交互重点是“当前操作对象必须明确”。如果只靠下拉框，用户很容易误以为正在操作某个画面，实际控制的是另一个通道。当前实现让 `VideoWidget` 只负责发出点击信号和绘制选中态，通道索引、source 和 worker 生命周期仍然由 `MainWindow` 管理，避免显示控件和业务调度强耦合。

## 2026-06-05: 检测结果叠加层

### 已完成

- 新增 `DetectionResult` / `DetectionResults` 数据结构。
- 检测框使用归一化坐标，避免和原始分辨率、单路/四宫格显示尺寸强绑定。
- `StreamWorker` 增加 `detectionsReady` 信号，随帧输出检测结果。
- `VideoWidget` 支持在视频画面上绘制检测框、标签和置信度。
- 当前版本用轻量规则结果验证通路：合成视频跟踪移动目标，真实视频显示中心 ROI 示例。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
```

- 构建通过。
- 本地 MP4 解码自测通过。

### 面试复盘

这一步不是为了冒充已经完成 ONNX 推理，而是先把 AI 结果的工程通路搭好。后续接入 YOLOv8n 或其他 ONNX 模型时，只要推理模块输出同样的 `DetectionResults`，UI 叠加层、多通道绑定和截图保存逻辑都可以复用。

## 2026-06-05: ONNX Runtime + YOLOv8n CPU 推理接入

### 已完成

- 下载 ONNX Runtime CPU Windows x64 到 `third_party/onnxruntime`。
- 下载 YOLOv8n ONNX 模型到 `resources/models/yolov8n.onnx`。
- 新增 `OnnxDetector`，负责动态加载 `onnxruntime.dll`、初始化 session、执行推理和 YOLO 后处理。
- 使用 `QImage` 实现 letterbox、归一化、CHW 输入组装，不引入 OpenCV 依赖。
- 实现 YOLOv8n 输出解析、置信度过滤、NMS 和坐标映射。
- 新增 `OnnxSelfTest`，用于命令行验证模型加载和单张图推理。
- `StreamWorker` 限频调用 ONNX 推理，失败时回退到规则 ROI，避免视频播放崩溃。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
.\build\OnnxSelfTest.exe resources\samples\bus.jpg resources\models\missing.onnx
```

- 构建通过，自动复制 `onnxruntime.dll` 到 `build`。
- 本地 MP4 解码自测通过。
- ONNX 自测通过，模型输入输出为 `[1,3,640,640] -> [1,84,8400]`。
- 彩条样例无目标时检测数量为 0，程序稳定。
- bus 示例图可完成推理并输出检测结果，单次 CPU 推理约 150-170ms。
- `OnnxSelfTest` 会生成 `captures/onnx_self_test_result.png`，用于展示检测框可视化结果。
- 模型文件缺失时命令行明确报错，GUI 路径会回退到规则 ROI。

### 面试复盘

本机 Qt 使用 MinGW，而官方 ONNX Runtime Windows 包主要面向 MSVC import library。为了避免 `.lib` 链接兼容问题，项目采用 `QLibrary` 动态加载 `onnxruntime.dll`，再用 `ORT_API_MANUAL_INIT` 初始化 ONNX Runtime C++ API。这个实现能讲出真实工程取舍：先保证可运行和可演示，再逐步整理更标准的依赖方案。

补充记录：`OnnxSelfTest` 在加入可视化输出后从 `QCoreApplication` 改为 `QGuiApplication`。原因是命令行工具虽然不显示窗口，但绘制检测结果图时会使用 `QPainter` 和字体资源，Windows/Qt 下需要 GUI application 初始化图形相关资源，否则可能出现空指针崩溃。

## 2026-06-05: 每通道 AI 开关与置信度阈值

### 已完成

- `OnnxDetector::detect` 支持外部传入置信度阈值，不再写死过滤条件。
- `StreamWorker` 增加 `AnalysisOptions`，启动时固定本通道的 AI 开关和阈值。
- GUI 增加 `AI` 复选框和 `Conf` 数值框。
- 每个 Channel 独立保存 AI 配置，切换通道时同步显示对应配置。
- 播放中锁定 Source、AI 开关和阈值，避免 UI 配置和 worker 实际配置不一致。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 解码自测通过。
- ONNX 自测通过，并生成检测可视化图。

### 面试复盘

这一阶段把“能推理”推进到“可配置推理”。真实客户端不能只写死一个阈值，因为不同场景对误检和漏检的容忍度不同。当前实现把 AI 配置作为通道启动参数传给 worker，播放过程中锁定配置，保证 UI 状态和后台线程使用的参数一致。

## 2026-06-05: 检测事件日志面板

### 已完成

- GUI 底部增加 `Detection Events` 日志列表。
- 每个通道的检测结果会转换为事件记录，包含时间、通道、类别、置信度和归一化框位置。
- 事件记录按通道做 1 秒限频，避免每帧检测结果刷爆 UI。
- 日志最多保留 120 行，防止长时间运行造成内存增长。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 解码自测通过。
- ONNX 自测通过。

### 面试复盘

检测事件日志让项目从“画框 demo”更接近真实智能视频客户端。真实系统不仅要把框画出来，还要把检测结果沉淀成事件，方便查询、告警、截图联动和后续持久化。当前版本先做内存日志和 UI 限频，后续可以自然扩展到文件日志、数据库或告警规则。

## 2026-06-05: 检测事件 CSV 落盘

### 已完成

- 检测事件同步追加写入 `logs/detection_events.csv`。
- CSV 字段包含 `timestamp,channel,label,confidence,x,y,width,height`。
- GUI 增加 `Clear Events` 按钮，用于清空界面事件列表。
- GUI 增加 `Open Logs` 按钮，用于打开项目内日志目录。
- 日志目录仍位于项目内，符合依赖和产物不散落系统目录的要求。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 解码自测通过。
- ONNX 自测通过。

### 面试复盘

这一步把检测事件从 UI 内存列表扩展到可保存的日志文件。面试时可以解释为：当前先使用 CSV 作为轻量持久化方案，便于调试、演示和复盘；如果进入真实生产系统，可以把同样的事件结构写入 SQLite、消息队列或平台 API。

## 2026-06-06: 客户端封装摄像头 RTSP 推流

### 已完成
- GUI 新增 `Start Camera Stream` 和 `Stop Camera Stream` 按钮。
- 使用 `QProcess` 在客户端内启动和停止 MediaMTX 与 FFmpeg，不再依赖手动 PowerShell 推流。
- 将 FFmpeg 命令行可执行文件复制到 `tools/ffmpeg/bin/ffmpeg.exe`，客户端优先使用项目内依赖，减少对外部 D 盘路径的依赖。
- 摄像头采集参数固定为当前机器实测稳定的 `Integrated Camera / 640x360 / 30 FPS / yuyv422`。
- 启动摄像头流时自动填入 `rtsp://127.0.0.1:8554/camera`，后续仍由当前 Channel 的 `Start` 控制拉流播放。
- 客户端会读取并丢弃 FFmpeg/MediaMTX 进程输出，避免长时间运行时进程输出缓冲区堆积。
- 程序析构时会自动停止由客户端启动的摄像头推流和本地 RTSP 服务进程。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 本地 FFmpeg 解码自测通过。
- ONNX Runtime + YOLOv8n 自测通过，`bus.jpg` 检测到 2 个 person，单次 CPU 推理约 191ms。

### 面试复盘

命令行脚本适合开发排障，但真实客户端不应该要求用户手动启动多个外部工具。这个版本把本地摄像头发布链路收进 GUI：Qt 负责交互和进程生命周期，MediaMTX 负责 RTSP 服务端，FFmpeg 负责 DirectShow 采集、H.264 编码和 RTSP 发布，主播放链路仍然通过既有 FFmpeg 解码模块拉取 `rtsp://127.0.0.1:8554/camera`。

面试时可以强调这里不是“简单调脚本”，而是做了客户端工程化封装：进程路径解析、启动失败提示、重复启动保护、停止时 terminate/kill 兜底、输出缓冲区消费，以及关闭窗口时资源回收。这样既保留了命令行脚本作为排障工具，又让正式演示流程回到客户端内部。

## 2026-06-06: Runtime Monitor 运行状态面板

### 已完成
- GUI 新增 `Runtime Monitor` 区域，每个 Channel 一行显示运行状态。
- 每路展示 `Playing/Idle`、当前帧号、视频 FPS、帧尺寸、AI 模式、推理耗时、检测数量和事件数量。
- 复用 `frameReady`、`inferenceStatsChanged`、检测事件日志三条已有信号链路，不改动解码和推理核心模块。
- `Clear Events` 会同步清零每路事件数量，避免 UI 事件列表和监控面板状态不一致。
- 停止通道后刷新对应监控行，能清楚看到该路已回到 Idle。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 本地 FFmpeg 解码自测通过。
- ONNX Runtime + YOLOv8n 自测通过，`bus.jpg` 检测到 2 个 person，单次 CPU 推理约 220ms。

### 面试复盘

真实音视频/智能视觉客户端不能只依赖“肉眼看起来流畅”。Runtime Monitor 把每路视频的播放状态、帧率、分辨率、推理耗时、检测数量和事件数量直接暴露出来，方便定位问题：如果 FPS 下降，优先看解码或 UI 刷新；如果推理耗时升高，优先看模型和限频策略；如果检测数量有但事件数量不增长，说明问题可能在事件限频或日志链路。

这一阶段的价值是增强可观测性。面试时可以讲：项目不是只做了画面展示和检测框叠加，还为实时系统准备了运行指标面板，用来支撑性能调优、排障和演示验收。

## 2026-06-07: Camera Diagnostics 摄像头链路诊断

### 已完成
- GUI 新增 `Camera Diagnostics` 状态行，展示 RTSP 服务端和 FFmpeg 推流进程的 Running/Idle 状态。
- 不再完全吞掉 MediaMTX/FFmpeg 输出，而是提取最后一条关键日志显示在客户端里。
- 对 FFmpeg 高频 `frame=` 进度行、x264 普通统计行做过滤，避免 UI 被日志刷屏。
- 启动失败、运行错误、进程退出时会更新诊断摘要，方便定位摄像头占用、端口占用、设备参数错误等问题。
- 诊断层只在 MainWindow 汇总外部进程状态，不侵入 FFmpeg 解码器、StreamWorker 和 ONNX 推理模块。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 本地 FFmpeg 解码自测通过。
- ONNX Runtime + YOLOv8n 自测通过，`bus.jpg` 检测到 2 个 person，单次 CPU 推理约 202ms。

### 面试复盘

摄像头推流链路涉及多个外部状态：DirectShow 设备是否可用、FFmpeg 是否采到帧、H.264 编码是否启动、MediaMTX 是否监听端口、RTSP 发布是否成功。只把外部进程启动起来还不够，如果失败时没有日志摘要，用户只能猜问题在哪里。

这一阶段把外部进程输出做了轻量诊断：保留关键错误和状态，过滤高频进度行。面试时可以强调这是客户端工程化的一部分：功能能跑是一层，能解释失败原因、能辅助排障，才更接近真实项目。

## 2026-06-07: 摄像头采集参数 GUI 配置

### 已完成
- GUI 新增 `Camera` 设置行，可配置 DirectShow 设备名、分辨率、FPS 和像素格式。
- 默认配置仍保持当前机器实测稳定的 `Integrated Camera / 640x360 / 30 FPS / yuyv422`。
- FFmpeg 推流命令改为读取界面参数，不再把设备名、分辨率、帧率和 pixel format 写死在代码里。
- 摄像头推流运行时锁定这些配置控件，避免 UI 显示值和实际 FFmpeg 运行参数不一致。
- `Camera Diagnostics` 会显示当前推流使用的设备名、分辨率、帧率和像素格式。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 本地 FFmpeg 解码自测通过。
- ONNX Runtime + YOLOv8n 自测通过，`bus.jpg` 检测到 2 个 person，单次 CPU 推理约 170ms。

### 面试复盘

固定摄像头参数适合第一阶段快速稳定演示，但真实客户端需要面对不同机器、不同摄像头和不同 DirectShow 协商结果。把设备名、分辨率、帧率和像素格式放到 GUI 中配置，既保留默认稳态值，又提供了换机器时的调整入口。

这一阶段可以讲成工程化完善：不是盲目追求“自动识别所有设备”，而是在已经验证过的稳定链路上开放必要参数，并在推流运行时锁定配置，保证界面状态和进程实际状态一致。

## 2026-06-07: 面试演示手册与验收清单

### 已完成
- 新增 `docs/demo_playbook.md`，整理项目面试演示流程。
- 演示流程覆盖本地样例播放、摄像头 RTSP 推流、ONNX 检测、事件日志、四宫格、多通道、截图和故障演示。
- 增加 Pre-Demo Checklist，用于演示前快速确认构建、解码和 ONNX 自测是否通过。
- 增加 Failure Demo，说明模型缺失、摄像头格式错误、RTSP 端口冲突时如何验证程序不崩溃并给出诊断信息。
- 增加 Final Acceptance Checklist，作为项目验收和面试前自检清单。
- README 文档列表增加 `docs/demo_playbook.md` 入口。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

- 构建通过。
- 本地 FFmpeg 解码自测通过。
- ONNX Runtime + YOLOv8n 自测通过。

### 面试复盘

项目做到后期，只有功能列表还不够，必须能稳定演示。`demo_playbook.md` 把“怎么启动、先演示什么、每一步证明什么、失败时怎么解释”固化下来，避免面试现场临时发挥导致遗漏关键亮点。

这一阶段的价值是把项目从“能跑”推进到“能展示、能验收、能复盘”。面试时可以直接按手册展示完整链路，并用验收清单证明每个核心模块都有验证方式。

## 2026-06-07: 一键自动验收脚本

### 已完成
- 新增 `tools/run_acceptance_checks.ps1`。
- 脚本会检查关键资源：样例视频、bus 测试图、YOLOv8n 模型、MediaMTX、项目内 FFmpeg。
- 脚本会执行 CMake 构建，除非传入 `-SkipBuild`。
- 脚本会检查 GUI、自测程序和 `onnxruntime.dll` 是否存在。
- 脚本会运行 `DecodeSelfTest` 和 `OnnxSelfTest resources/samples/bus.jpg`。
- 脚本会检查 `captures/onnx_self_test_result.png`、`docs/demo_playbook.md` 和 `帮助应付面试.txt`。
- README 和 `docs/demo_playbook.md` 已改为推荐先运行该验收脚本。

### 验证结果

```powershell
.\tools\run_acceptance_checks.ps1
```

- 资源检查通过。
- 构建通过。
- 解码自测通过。
- ONNX 自测通过。
- 关键产物检查通过。

### 面试复盘

一键验收脚本把“项目是否处于可演示状态”变成了可执行检查，而不是靠人工记忆。它不能替代 GUI 手动演示，但能在面试前快速确认构建、资源、依赖、自测程序和关键产物都存在且可运行。

这一步体现的是工程验收意识：核心链路不仅能写在简历上，还能用脚本证明当前环境里的确能跑。

## 2026-06-07: 每通道推理限频配置

### 已完成
- `StreamWorker::AnalysisOptions` 新增 `inferenceIntervalMs`。
- ONNX 推理触发条件从固定 `200ms` 改为读取通道配置。
- GUI 在 AI/Conf 旁边新增 `Infer` 配置项，范围为 `50ms - 2000ms`，默认 `200ms`。
- 每个 Channel 独立保存推理间隔，切换通道时同步显示对应配置。
- 播放中锁定推理间隔配置，避免 UI 参数和 worker 实际运行参数不一致。
- ONNX 推理状态文本会显示当前 interval，方便 Runtime Monitor 和状态栏观察。

### 验证结果

```powershell
& 'D:\QT\Tools\CMake_64\bin\cmake.exe' --build build -j 4
.\tools\run_acceptance_checks.ps1 -SkipBuild
```

- 构建通过。
- 自动验收脚本通过。
- 解码自测和 ONNX 自测均通过。

### 面试复盘

CPU 版 YOLOv8n 单次推理通常明显慢于视频帧率，如果每帧都推理，会不断堆积延迟。现在推理间隔可以按通道配置：间隔小，检测响应更快但 CPU 压力更高；间隔大，视频更流畅但检测刷新更慢。

这一阶段强化了实时系统的性能权衡能力。面试时可以讲：不是简单把 AI 塞进视频循环，而是通过限频策略在实时性、CPU 占用和检测响应之间做取舍。
