param(
    [string]$DeviceName = "Integrated Camera"
)

$Ffmpeg = "D:\ffmpeg-exe\ffmpeg-8.0.1-essentials_build\bin\ffmpeg.exe"

if (-not (Test-Path $Ffmpeg)) {
    Write-Error "ffmpeg.exe was not found at $Ffmpeg"
    exit 1
}

& $Ffmpeg `
    -hide_banner `
    -list_options true `
    -f dshow `
    -i "video=$DeviceName"
