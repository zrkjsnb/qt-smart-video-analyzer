param(
    [string]$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path,
    [string]$RtspUrl = "rtsp://127.0.0.1:8554/sample"
)

$Ffmpeg = "D:\ffmpeg-exe\ffmpeg-8.0.1-essentials_build\bin\ffmpeg.exe"
$Sample = Join-Path $ProjectRoot "resources\samples\test_pattern.mp4"

if (-not (Test-Path $Ffmpeg)) {
    Write-Error "ffmpeg.exe was not found at $Ffmpeg"
    exit 1
}

if (-not (Test-Path $Sample)) {
    Write-Error "sample video was not found at $Sample"
    exit 1
}

& $Ffmpeg -re -stream_loop -1 -i $Sample -an -c copy -f rtsp -rtsp_transport tcp $RtspUrl
