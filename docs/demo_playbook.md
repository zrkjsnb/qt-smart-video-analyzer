# Demo Playbook

This document is the interview and review demo script for `Qt Smart Video Analyzer`.

## Goal

Finish a repeatable 5-minute demo that proves the project is more than a UI shell:

```text
camera or sample source
  -> FFmpeg / RTSP
  -> Qt multi-channel display
  -> ONNX Runtime / YOLOv8n analysis
  -> overlay boxes
  -> runtime monitor
  -> event log and CSV
  -> diagnostics and fallback
```

## Pre-Demo Checklist

Run these commands from the project root:

```powershell
.\tools\run_acceptance_checks.ps1
```

Expected results:

- Build succeeds.
- `DecodeSelfTest` prints one decoded frame from `resources/samples/test_pattern.mp4`.
- `OnnxSelfTest` prints model input/output shape, inference time, and detection count.
- `captures/onnx_self_test_result.png` is generated.
- Required resources and runtime artifacts exist.

Before using the physical camera:

```powershell
.\tools\probe_camera_formats.ps1
```

Use a supported format in the GUI `Camera` row. The stable default on the current laptop is:

```text
Integrated Camera / 640x360 / 30 FPS / yuyv422
```

## 5-Minute Demo Flow

### 1. Launch The Client

```powershell
.\build\QtSmartVideoAnalyzer.exe
```

Show these UI areas first:

- Source and Channel controls
- Camera settings row
- Camera Diagnostics
- Runtime Monitor
- Detection Events

Talking point:

> The client is not only a video window. It exposes source control, stream diagnostics, runtime metrics, AI configuration, event logging, and multi-channel playback.

### 2. Local Sample Playback

1. Keep the default sample video source.
2. Select `Channel 1`.
3. Click `Start`.
4. Show FPS, frame count, size, and AI status in Runtime Monitor.

Talking point:

> I first verify the local decode chain with a deterministic H.264 sample. This separates decoder/UI problems from camera and network problems.

### 3. Camera RTSP Playback

1. Stop `Channel 1` if it is playing the sample.
2. Confirm camera settings:
   - Device: `Integrated Camera`
   - Size: `640x360`
   - FPS: `30`
   - Format: `yuyv422`
3. Click `Start Camera Stream`.
4. Check `Camera Diagnostics`.
5. Click `Start` on the selected channel.
6. Show the camera feed and detection overlay.

Talking point:

> The GUI starts MediaMTX and FFmpeg through QProcess. The camera is published as RTSP, then the same FFmpeg decoding path consumes it, so local files and RTSP sources share the same client pipeline.

### 4. AI Detection And Events

1. Keep `AI` enabled.
2. Use `Conf` to show the confidence threshold is configurable.
3. Point the camera at a person or use a known sample image through `OnnxSelfTest`.
4. Show detection boxes.
5. Show `Detection Events`.
6. Click `Open Logs` and show `logs/detection_events.csv`.

Talking point:

> Detection results are not just painted boxes. They are converted into structured events with timestamp, channel, label, confidence, and normalized box coordinates.

### 5. Multi-Channel Display

1. Click `2x2`.
2. Select another channel.
3. Assign a different source, or reuse the sample source.
4. Start more than one channel.
5. Click different video panes and show selected-channel border.

Talking point:

> Each channel has its own source, AI configuration, worker, status, and monitor row. The UI controls operate on the selected channel.

### 6. Snapshot And Artifacts

1. Select a channel with video.
2. Click `Snapshot`.
3. Show the saved image under `captures/`.

Talking point:

> Snapshot is useful for debugging, evidence collection, and interview demonstration because it captures exactly what the client rendered.

## Failure Demo

Use these only when you want to prove robustness.

### Missing Model Fallback

Temporarily rename:

```text
resources/models/yolov8n.onnx
```

Then run a video source with AI enabled.

Expected behavior:

- The GUI should not crash.
- Status should report ONNX unavailable or fallback.
- The overlay should fall back to ROI/rule-style result.

Restore the model file after the test.

### Camera Format Failure

Choose a camera format that the device does not support, then click `Start Camera Stream`.

Expected behavior:

- FFmpeg may exit.
- Camera Diagnostics should show the last useful error.
- The client should remain usable.

### RTSP Port Conflict

Start another MediaMTX or process that occupies port `8554`, then click `Start Camera Stream`.

Expected behavior:

- MediaMTX may fail to listen on the port.
- Camera Diagnostics should show the server/process error.
- The client should not freeze.

## Interview Proof Points

Use these sentences when the interviewer asks whether the project is real:

- The decode path is isolated from the GUI and verified by `DecodeSelfTest`.
- ONNX Runtime and YOLOv8n are isolated and verified by `OnnxSelfTest`.
- RTSP input uses timeout and interrupt logic, so bad network sources do not freeze the UI.
- The camera push path is managed by `QProcess`, not by manual command-line steps.
- Runtime Monitor exposes FPS, frame count, resolution, inference latency, detection count, and event count.
- Camera Diagnostics exposes RTSP/FFmpeg process state and last key output.
- Detection events are persisted to CSV, so detection results are usable outside the paint overlay.

## Final Acceptance Checklist

The project is demo-ready when all items pass:

- Build succeeds.
- `DecodeSelfTest` succeeds.
- `OnnxSelfTest resources/samples/bus.jpg` succeeds.
- GUI opens without missing DLL errors.
- Local sample video plays.
- Camera stream can be started from the GUI.
- RTSP camera source plays in at least one channel.
- Detection overlay appears or fallback is reported clearly.
- Runtime Monitor updates while playing.
- Detection Events list updates.
- `logs/detection_events.csv` is created after detections.
- Snapshot saves an image under `captures/`.
- `Stop` and `Stop Camera Stream` release playback and external processes.
