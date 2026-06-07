param(
    [string]$DeviceName = "Integrated Camera",
    [string]$VideoSize = "640x360",
    [int]$Framerate = 30,
    [string]$PixelFormat = "",
    [string]$InputCodec = "",
    [string]$RtspUrl = "rtsp://127.0.0.1:8554/camera"
)

$Ffmpeg = "D:\ffmpeg-exe\ffmpeg-8.0.1-essentials_build\bin\ffmpeg.exe"

if (-not (Test-Path $Ffmpeg)) {
    Write-Error "ffmpeg.exe was not found at $Ffmpeg"
    exit 1
}

$Args = @(
    "-hide_banner",
    "-fflags", "nobuffer",
    "-flags", "low_delay",
    "-f", "dshow",
    "-rtbufsize", "16M",
    "-framerate", "$Framerate",
    "-video_size", "$VideoSize"
)

if (-not [string]::IsNullOrWhiteSpace($InputCodec)) {
    $Args += @("-vcodec", $InputCodec)
}

if (-not [string]::IsNullOrWhiteSpace($PixelFormat)) {
    $Args += @("-pixel_format", $PixelFormat)
}

$Args += @(
    "-i", "video=$DeviceName",
    "-an",
    "-c:v", "libx264",
    "-preset", "ultrafast",
    "-tune", "zerolatency",
    "-profile:v", "baseline",
    "-x264-params", "bframes=0:sync-lookahead=0:rc-lookahead=0:keyint=${Framerate}:min-keyint=${Framerate}:scenecut=0",
    "-pix_fmt", "yuv420p",
    "-g", "$Framerate",
    "-keyint_min", "$Framerate",
    "-bf", "0",
    "-refs", "1",
    "-f", "rtsp",
    "-muxdelay", "0",
    "-muxpreload", "0",
    "-flush_packets", "1",
    "-rtsp_transport", "tcp",
    $RtspUrl
)

& $Ffmpeg @Args
