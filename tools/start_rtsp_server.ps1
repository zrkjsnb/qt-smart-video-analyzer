param(
    [string]$ProjectRoot = (Resolve-Path "$PSScriptRoot\..").Path
)

$MediaMtx = Join-Path $ProjectRoot "tools\mediamtx\mediamtx.exe"
$Config = Join-Path $ProjectRoot "tools\mediamtx\mediamtx.yml"

if (-not (Test-Path $MediaMtx)) {
    Write-Error "mediamtx.exe was not found at $MediaMtx"
    exit 1
}

Set-Location (Split-Path $MediaMtx)
& $MediaMtx $Config
