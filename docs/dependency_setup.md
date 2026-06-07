# Dependency Setup

## 1. 推荐环境

主开发环境：

```text
Windows
Qt Creator 或 Visual Studio
CMake
Qt 6 Widgets
MSVC 64-bit
```

验证环境：

```text
WSL / Linux
CMake
系统 FFmpeg/OpenCV 包
```

优先 Windows 做 UI 开发，WSL/Linux 后期验证核心模块和跨平台构建。

## 2. 依赖优先级

第一阶段必须：

- Qt Widgets
- FFmpeg
- CMake

第二阶段加入：

- OpenCV
- ONNX Runtime CPU

第三阶段可选：

- MediaMTX
- vcpkg manifest
- QOpenGLWidget

## 3. 安装策略

### Qt

使用本机 Qt 安装，CMake 中：

```cmake
find_package(Qt6 REQUIRED COMPONENTS Widgets)
```

如果使用 Qt5，后续可以降级：

```cmake
find_package(Qt5 REQUIRED COMPONENTS Widgets)
```

建议第一版选定一个 Qt 版本，不要同时兼容 Qt5/Qt6。

### FFmpeg

第一阶段优先使用预编译包。

需要：

- `avformat`
- `avcodec`
- `avutil`
- `swscale`

后续 CMake 可以做成手动指定：

```text
FFMPEG_ROOT
  include/
  lib/
  bin/
```

Windows 下注意：

- 编译期需要 `.lib`。
- 运行期需要 `.dll` 在 exe 同目录或 PATH 中。
- Debug/Release 架构必须一致，统一 x64。

### OpenCV

第二阶段使用预编译包或 vcpkg。

第一版只需要：

- `opencv_core`
- `opencv_imgproc`
- `opencv_imgcodecs`

如果用 OpenCV DNN 备用推理方案，再加：

- `opencv_dnn`

### ONNX Runtime

第二阶段使用官方 CPU 预编译包。

需要：

- include
- lib
- dll

第一版不做 GPU provider。

## 4. vcpkg 策略

vcpkg 适合作为后期可复现方案，但不作为第一天启动依赖。

原因：

- FFmpeg/OpenCV/Qt 组合编译耗时较长。
- 网络和编译失败会拖慢项目启动。
- 先手动跑通链路，后续再整理 vcpkg manifest。

后期可以添加：

```json
{
  "dependencies": [
    "ffmpeg",
    "opencv4",
    "onnxruntime"
  ]
}
```

Qt 是否纳入 vcpkg 后续再评估。第一版建议使用本地 Qt Kit。

## 5. MediaMTX 本地 RTSP 测试

推荐使用 MediaMTX 做本地 RTSP 流。

测试链路：

```text
file.mp4 -> ffmpeg -> MediaMTX -> rtsp://localhost:8554/mystream -> client
```

发布命令：

```text
ffmpeg -re -stream_loop -1 -i file.mp4 -c copy -f rtsp rtsp://localhost:8554/mystream
```

好处：

- 可重复。
- 不依赖公网摄像头。
- 方便测试断线重连。

## 6. 许可注意

这是学习和求职项目，但仍要有许可意识。

- FFmpeg 可能涉及 LGPL/GPL，取决于编译配置和链接方式。
- Qt 开源版通常涉及 LGPL/GPL/commercial 选择。
- ONNX Runtime 使用 MIT License。
- OpenCV 使用 Apache 2.0 License。

简历和 README 中不要声称这是可商用闭源产品。作为学习项目展示即可。

## 7. 环境验收

进入正式编码前，依次验证：

- [ ] CMake 能找到 Qt Widgets。
- [ ] 空窗口能启动。
- [ ] CMake 能链接 FFmpeg。
- [ ] 程序能打印 FFmpeg 版本。
- [ ] 本地视频能打开并读到视频流信息。
- [ ] sws_scale 能转出 RGB 图像。
- [ ] QImage 能显示第一帧。
- [ ] MediaMTX RTSP 能被 ffplay 播放。
- [ ] 客户端能打开本地 RTSP。
- [ ] ONNX Runtime 能跑单张图片推理。
