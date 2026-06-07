param(
    [string]$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path,
    [string]$CMake = "D:\QT\Tools\CMake_64\bin\cmake.exe",
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"

function Write-Step {
    param([string]$Message)
    Write-Host ""
    Write-Host "== $Message =="
}

function Assert-File {
    param(
        [string]$Path,
        [string]$Name
    )
    if (-not (Test-Path $Path)) {
        throw "$Name missing: $Path"
    }
    Write-Host "[OK] $Name"
}

function Invoke-Checked {
    param(
        [string]$Name,
        [string]$FilePath,
        [string[]]$Arguments = @()
    )

    Write-Step $Name
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "$Name failed with exit code $LASTEXITCODE"
    }
    Write-Host "[OK] $Name"
}

$ProjectRoot = (Resolve-Path $ProjectRoot).Path
Set-Location $ProjectRoot

Write-Step "Resource checks"
Assert-File (Join-Path $ProjectRoot "resources\samples\test_pattern.mp4") "sample video"
Assert-File (Join-Path $ProjectRoot "resources\samples\bus.jpg") "ONNX sample image"
Assert-File (Join-Path $ProjectRoot "resources\models\yolov8n.onnx") "YOLOv8n model"
Assert-File (Join-Path $ProjectRoot "tools\mediamtx\mediamtx.exe") "MediaMTX executable"
Assert-File (Join-Path $ProjectRoot "tools\ffmpeg\bin\ffmpeg.exe") "project FFmpeg executable"

if (-not $SkipBuild) {
    Assert-File $CMake "CMake executable"
    Invoke-Checked "Build" $CMake @("--build", "build", "-j", "4")
}

Write-Step "Executable checks"
Assert-File (Join-Path $ProjectRoot "build\QtSmartVideoAnalyzer.exe") "QtSmartVideoAnalyzer"
Assert-File (Join-Path $ProjectRoot "build\DecodeSelfTest.exe") "DecodeSelfTest"
Assert-File (Join-Path $ProjectRoot "build\OnnxSelfTest.exe") "OnnxSelfTest"
Assert-File (Join-Path $ProjectRoot "build\onnxruntime.dll") "ONNX Runtime DLL"

Invoke-Checked "Decode self-test" (Join-Path $ProjectRoot "build\DecodeSelfTest.exe")
Invoke-Checked "ONNX self-test" (Join-Path $ProjectRoot "build\OnnxSelfTest.exe") @("resources\samples\bus.jpg")

Write-Step "Artifact checks"
Assert-File (Join-Path $ProjectRoot "captures\onnx_self_test_result.png") "ONNX visualization artifact"
Assert-File (Join-Path $ProjectRoot "docs\demo_playbook.md") "demo playbook"
$InterviewHelper = Get-ChildItem -Path $ProjectRoot -Filter "*.txt" |
    Where-Object {
        $_.Name -ne "CMakeLists.txt" -and
        (Select-String -LiteralPath $_.FullName -Pattern "ONNX Runtime|YOLOv8n|QProcess" -Quiet)
    } |
    Select-Object -First 1
if (-not $InterviewHelper) {
    throw "interview helper txt missing under project root"
}
Write-Host "[OK] interview helper: $($InterviewHelper.Name)"

Write-Host ""
Write-Host "[OK] Automated acceptance checks passed."
Write-Host "Manual GUI checks remain in docs\demo_playbook.md."
