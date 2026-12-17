<#
.SYNOPSIS
  Fuehrt die reine, lesende SnapScan-Systempruefung aus und exportiert optional einen Bericht.
.DESCRIPTION
  Startet snapscan-system-check.exe (keine Aenderungen an Windows, Treibern,
  Registrierung oder Dateien ausser dem explizit angeforderten Bericht).
  Benoetigt keine Administratorrechte. Bericht optional per -ReportPath oder
  -SaveToLogs (nach %ProgramData%\SnapScan-Windows\Logs).
.EXAMPLE
  powershell -File scripts\diagnose-snapscan.ps1
#>
[CmdletBinding()]
param(
    [string]$PayloadRoot,
    [string]$InstallDir,
    [string]$ProgramDataRoot,
    [string]$ToolPath,
    [string]$ReportPath,
    [switch]$SaveToLogs
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'snapscan-common.ps1')

if ([string]::IsNullOrWhiteSpace($PayloadRoot)) {
    $PayloadRoot = Split-Path -Parent $PSScriptRoot
}
if ([string]::IsNullOrWhiteSpace($ProgramDataRoot)) { $ProgramDataRoot = Get-SnapProgramDataRoot }
$installInfo = Get-SnapInstallInfo -ProgramDataRoot $ProgramDataRoot
if ([string]::IsNullOrWhiteSpace($InstallDir)) {
    if ($installInfo.Installed -and -not [string]::IsNullOrWhiteSpace($installInfo.InstallDir)) {
        $InstallDir = $installInfo.InstallDir
    } else {
        $installBase = $env:ProgramFiles
        if ([string]::IsNullOrWhiteSpace($installBase)) { $installBase = 'C:\Program Files' }
        $InstallDir = Join-Path $installBase 'SnapScan-Windows'
    }
}

$candidates = @()
if (-not [string]::IsNullOrWhiteSpace($ToolPath)) { $candidates += $ToolPath }
$candidates += (Join-Path $PayloadRoot 'tools\snapscan-system-check.exe')
$candidates += (Join-Path $InstallDir 'snapscan-system-check.exe')
if (Test-Path -LiteralPath (Join-Path $PayloadRoot 'CMakeLists.txt')) {
    $candidates += (Join-Path $PayloadRoot 'build\Release\Release\snapscan-system-check.exe')
}
$tool = $null
foreach ($candidate in $candidates) {
    if (Test-Path -LiteralPath $candidate -PathType Leaf) { $tool = $candidate; break }
}
if (-not $tool) {
    Write-Error "snapscan-system-check.exe nicht gefunden. Geprueft: $($candidates -join ', ')"
    exit 1
}

if ([string]::IsNullOrWhiteSpace($ReportPath) -and $SaveToLogs) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $ReportPath = Join-Path $ProgramDataRoot "Logs\system-check-$stamp.txt"
}

$toolArgs = @()
if (-not [string]::IsNullOrWhiteSpace($ReportPath)) {
    $dir = Split-Path -Parent $ReportPath
    if (-not [string]::IsNullOrWhiteSpace($dir)) {
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
    }
    $toolArgs += @('--report', $ReportPath)
}
Write-Host "snapscan-system-check: $tool (reine Pruefung, keine Aenderungen)"
if (-not [string]::IsNullOrWhiteSpace($ReportPath)) {
    Write-Host "Bericht: $ReportPath"
}
& $tool @toolArgs
$exitCode = $LASTEXITCODE
if ([string]::IsNullOrWhiteSpace($ReportPath) -and $SaveToLogs) {
    Write-Host "Hinweis: Bericht wurde nicht gespeichert."
}
exit $exitCode
