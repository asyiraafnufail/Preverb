$ErrorActionPreference = 'Stop'

# Ensure FL Studio is closed before overwriting the VST3 bundle.
$fl = Get-Process -Name 'FL64', 'FL' -ErrorAction SilentlyContinue
if ($fl) {
    Write-Host "FL Studio is currently running ($($fl.Name -join ', ')). Please close FL Studio and run this script again." -ForegroundColor Yellow
    exit 1
}

# Self-elevate if not running as Administrator.
$principal = New-Object Security.Principal.WindowsPrincipal([Security.Principal.WindowsIdentity]::GetCurrent())
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    Write-Host "Requesting Administrator privileges to install to C:\Program Files\Common Files\VST3 ..." -ForegroundColor Cyan
    Start-Process -FilePath 'powershell.exe' -Verb RunAs -ArgumentList @(
        '-NoProfile',
        '-ExecutionPolicy', 'Bypass',
        '-File', "`"$PSCommandPath`""
    )
    exit 0
}

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$candidates = @(
    (Join-Path $scriptDir 'PreVerb.vst3'),
    (Join-Path $scriptDir '..\build\PreVerb_artefacts\Release\VST3\PreVerb.vst3')
)

$source = $candidates | Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $source) {
    Write-Host "PreVerb.vst3 was not found next to this script or in ..\build\." -ForegroundColor Red
    pause
    exit 1
}

$targetDir = 'C:\Program Files\Common Files\VST3'
$target = Join-Path $targetDir 'PreVerb.vst3'

New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
if (Test-Path $target) {
    Remove-Item -Recurse -Force $target
}
Copy-Item -Recurse -Force $source $target

$binary = Join-Path $target 'Contents\x86_64-win\PreVerb.vst3'
if (Test-Path $binary) {
    $info = Get-Item $binary
    Write-Host "Installed PreVerb.vst3 to $target ($($info.Length) bytes, $($info.LastWriteTime))." -ForegroundColor Green
    Write-Host "Open FL Studio -> Options -> Manage plugins -> Find installed plugins." -ForegroundColor Cyan
} else {
    Write-Host "Installation verification failed: $binary missing." -ForegroundColor Red
    exit 1
}
