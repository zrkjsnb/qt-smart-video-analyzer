# Qt Smart Video Analyzer

基于 Qt + FFmpeg + ONNX Runtime 的智能视频流分析客户端。

## 项目定位

这是优先开发的实习主项目，用来证明 C++/Qt 客户端、音视频流处理、多线程架构和智能视觉部署能力。

## 计划技术栈

- C++17
- Qt Widgets
- FFmpeg
- OpenCV
- ONNX Runtime
- CMake
- QThread / QThreadPool
- RTSP

## 第一阶段目标

- 搭建 Qt Widgets + CMake 工程。
- 接入 FFmpeg。
- 跑通本地视频或 RTSP 解码。
- 使用 Qt 显示视频帧。
- 输出 FPS。

## 当前可运行目标

```powershell
.\build\QtSmartVideoAnalyzer.exe
.\build\DecodeSelfTest.exe
.\build\OnnxSelfTest.exe
.\tools\run_acceptance_checks.ps1
```

`QtSmartVideoAnalyzer` 用于 GUI 播放和智能分析；`DecodeSelfTest` 用于不打开 GUI 的解码链路自检；`OnnxSelfTest` 用于 ONNX Runtime / YOLOv8n 推理自检。
`run_acceptance_checks.ps1` 用于面试前一键验收构建、资源、解码自测、ONNX 自测和关键产物。

GUI 当前支持：

- 本地视频/RTSP Source 输入
- 摄像头 RTSP 快捷填入
- 实时显示 Frame/FPS/Size
- Snapshot 保存当前帧到 `captures/`
- Single / 2x2 视频墙布局切换
- Channel 1-4 独立选择 source、启动和停止
- 视频画面叠加检测框、标签和置信度
- YOLOv8n ONNX Runtime CPU 推理，失败时回退到规则 ROI
- 每通道独立 AI 开关、置信度阈值和推理间隔配置
- 检测事件日志，按通道记录类别、置信度和目标框位置
- 检测事件落盘到 `logs/detection_events.csv`，支持清空界面事件和打开日志目录
- Runtime Monitor 按通道展示播放状态、帧号、FPS、分辨率、AI 模式、推理耗时、检测数量和事件数量
- Camera Diagnostics 展示 MediaMTX/FFmpeg 进程状态和最后一条关键输出，方便定位摄像头推流失败原因

四宫格使用方式：
1. 点击 `2x2` 进入四宫格。
2. 在 `Channel` 下拉框选择要操作的画面。
3. 在 `Source` 输入本地文件或 RTSP 地址。
4. 根据需要设置 `AI` 开关和 `Conf` 置信度阈值。
5. 点击 `Start` 启动当前通道；切换到其他 Channel 后可继续启动其他画面。

ONNX 自检示例：

```powershell
.\build\OnnxSelfTest.exe
.\build\OnnxSelfTest.exe resources\samples\bus.jpg
```

`OnnxSelfTest` 会将检测可视化图保存到 `captures/onnx_self_test_result.png`。

网络源自检示例：

```powershell
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/not_exist
```

本地 RTSP 演示流程见：

```text
docs/rtsp_demo.md
```

停止本地 RTSP 演示进程：

```powershell
.\tools\stop_rtsp_demo.ps1
```

摄像头 RTSP 推流：

```powershell
.\tools\push_camera_rtsp.ps1
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/camera
```

## 目录说明

- `src/`：源文件。
- `include/`：头文件。
- `ui/`：Qt UI 文件。
- `resources/`：图标、样例配置、测试资源说明。
- `docs/`：架构文档和面试复盘。
- `tests/`：测试代码。

## 开发文档

- `docs/architecture.md`：模块划分、线程模型、关键数据流。
- `docs/contingency_plan.md`：依赖、RTSP、线程、ONNX、性能和演示故障的降级方案。
- `docs/development_guide.md`：阶段计划、编码规范、验收标准。
- `docs/dependency_setup.md`：Qt、FFmpeg、OpenCV、ONNX Runtime、MediaMTX 的依赖策略。
- `docs/feasibility.md`：开源参考、可行路线、稳定性风险和技术取舍。
- `docs/failure_modes.md`：常见故障模式、快速判断和处理方式。
- `docs/stability_strategy.md`：最稳定实施路径、RTSP 测试方案、线程退出和推理策略。
- `docs/testing_plan.md`：本地视频、RTSP、ONNX 推理和多路显示测试计划。
- `docs/technical_spikes.md`：高风险技术点的最小验证实验。
- `docs/interview_notes.md`：面试高频追问点和项目讲法。
- `docs/demo_playbook.md`：面试和项目验收演示流程。
- `docs/adr/`：关键架构决策记录。

## GUI Camera RTSP

客户端已经封装本机摄像头 RTSP 推流，不再需要每次手动执行命令行：

1. 在 `Camera` 设置行确认设备名、分辨率、FPS 和像素格式。默认值为 `Integrated Camera / 640x360 / 30 FPS / yuyv422`，这是当前电脑实测稳定的 DirectShow 采集格式。
2. 点击 `Start Camera Stream`，客户端会启动项目内的 `tools/mediamtx/mediamtx.exe`，并优先调用项目内的 `tools/ffmpeg/bin/ffmpeg.exe` 读取摄像头。
3. `Source` 会自动填入 `rtsp://127.0.0.1:8554/camera`，再点击 `Start` 即可让当前 Channel 拉流、解码、显示和执行 AI 检测。
4. 点击 `Stop Camera Stream` 会关闭由客户端启动的 FFmpeg 推流进程和 MediaMTX 服务进程。

命令行脚本仍然保留在 `tools/` 下，作为排障和面试演示时的对照工具。
