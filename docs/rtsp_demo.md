# Local RTSP Demo

This document records the local RTSP test loop used by `qt-smart-video-analyzer`.

## Goal

Build a repeatable local loop:

```text
test_pattern.mp4
  -> FFmpeg push
  -> MediaMTX RTSP server
  -> DecodeSelfTest / QtSmartVideoAnalyzer pull
```

The loop proves that the project can pull an RTSP stream, decode H.264, convert frames, and produce a `QImage` without relying on an external camera.

## Tools

- MediaMTX: `tools/mediamtx/mediamtx.exe`
- FFmpeg command line: `D:\ffmpeg-exe\ffmpeg-8.0.1-essentials_build\bin\ffmpeg.exe`
- Sample video: `resources/samples/test_pattern.mp4`

## Start The RTSP Server

```powershell
.\tools\start_rtsp_server.ps1
```

Expected server log:

```text
[RTSP] listener opened on :8554
```

## Push The Sample Video

Run this in another terminal:

```powershell
.\tools\push_sample_rtsp.ps1
```

Default RTSP URL:

```text
rtsp://127.0.0.1:8554/sample
```

Expected MediaMTX log:

```text
[path sample] stream is available and online, 1 track (H264)
```

## Push The Integrated Camera

List DirectShow devices:

```powershell
.\tools\list_dshow_devices.ps1
```

The current test machine reports:

```text
"Integrated Camera" (video)
```

Push the camera to RTSP:

```powershell
.\tools\push_camera_rtsp.ps1
```

Default camera RTSP URL:

```text
rtsp://127.0.0.1:8554/camera
```

The default capture profile is `640x360 @ 30 FPS` with H.264 baseline encoding, chosen for stable local testing and lower CPU pressure.

The camera push script uses low-latency settings:

- small DirectShow buffer
- x264 `ultrafast + zerolatency`
- no B frames
- no x264 lookahead
- immediate RTSP mux flushing

## Pull Test

```powershell
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/sample
```

Expected result:

```text
Decode self-test OK: frame=640x360 source=rtsp://127.0.0.1:8554/sample
```

Camera pull test:

```powershell
.\build\DecodeSelfTest.exe rtsp://127.0.0.1:8554/camera
```

Expected result:

```text
Decode self-test OK: frame=640x360 source=rtsp://127.0.0.1:8554/camera
```

GUI test:

1. Start MediaMTX.
2. Start camera push.
3. Open `build/QtSmartVideoAnalyzer.exe`.
4. Click `Camera RTSP`.
5. Click `Start sample video`.

Some H.264 decoder warnings may appear after the OK line. Treat them as decoder diagnostics unless frame decoding fails or the program exits non-zero.

## Stop The Demo

```powershell
.\tools\stop_rtsp_demo.ps1
```

The stop script only targets the MediaMTX executable inside this project and FFmpeg commands that reference this project's sample video or the local sample RTSP URL.

## Interview Talking Points

- The local loop is a stable substitute for a real camera during development and interviews.
- MediaMTX provides the RTSP server; FFmpeg publishes a known H.264 sample; the project consumes the stream.
- `DecodeSelfTest` separates RTSP/FFmpeg decoding from GUI rendering, so failures can be located faster.
- The same source URL can later be entered into the GUI Source field.
- The GUI includes a `Camera RTSP` shortcut that fills `rtsp://127.0.0.1:8554/camera`.
- RTSP stability is not just "can open a URL"; it also includes timeout, interrupt, reconnect, and visible status.
- Low latency is not achieved by deleting all buffers. The current design keeps a small socket buffer but makes the client continuously consume network frames and display the newest frame.

## Troubleshooting

- Port `8554` occupied: stop other RTSP services or change MediaMTX config.
- Firewall prompt: allow local/private network access for `mediamtx.exe`.
- Push succeeds but pull fails: check whether MediaMTX logs show `path sample` online.
- Pull blocks too long: verify `FfmpegDecoder::OpenOptions` enables timeout and interrupt callback.
