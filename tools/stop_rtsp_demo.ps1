param(
    [string]$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
)

$MediaMtxPath = (Join-Path $ProjectRoot "tools\mediamtx\mediamtx.exe").ToLower()
$SamplePath = (Join-Path $ProjectRoot "resources\samples\test_pattern.mp4").ToLower()
$SampleRtspUrl = "rtsp://127.0.0.1:8554/sample"
$CameraRtspUrl = "rtsp://127.0.0.1:8554/camera"

$Processes = Get-CimInstance Win32_Process |
    Where-Object {
        ($_.ExecutablePath -and $_.ExecutablePath.ToLower() -eq $MediaMtxPath) -or
        ($_.CommandLine -and (
            $_.CommandLine.ToLower().Contains($SamplePath) -or
            $_.CommandLine.Contains($SampleRtspUrl) -or
            $_.CommandLine.Contains($CameraRtspUrl)
        ))
    }

foreach ($Process in $Processes) {
    Write-Host "Stopping PID $($Process.ProcessId): $($Process.Name)"
    Stop-Process -Id $Process.ProcessId -Force
}

if (-not $Processes) {
    Write-Host "No RTSP demo processes found."
}
