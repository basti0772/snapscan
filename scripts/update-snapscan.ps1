<#
.SYNOPSIS
  Aktualisiert eine vorhandene SnapScan-Windows-Installation auf 0.1.0-alpha.1.
.DESCRIPTION
  Erkennt die installierte Version/Komponenten, prueft auf laufende eigene
  Werkzeuge und ruft install-snapscan.ps1 mit den vorhandenen Komponenten auf.
  Konfiguration/Firmware/Protokolle bleiben erhalten. Die USB-Bindung wird
  nur bei ausdruecklicher Auswahl (-InstallWia -BindUsbDriver
  -ConfirmUsbBinding) veraendert. -DryRun prueft nur.
.EXAMPLE
  powershell -File scripts\update-snapscan.ps1 -DryRun
#>
[CmdletBinding()]
param(
    [switch]$ConfirmUpdate,
    [switch]$DryRun,
    [string]$PayloadRoot,
    [string]$InstallDir,
    [string]$ProgramDataRoot,
    [string]$FirmwareSource,
    [switch]$InstallWia,
    [switch]$BindUsbDriver,
    [switch]$ConfirmUsbBinding,
    [switch]$InstallTwain32,
    [switch]$InstallTwain64,
    [switch]$InstallDiagTools,
    [switch]$InstallDocs,
    [switch]$InstallFirmwareManagement,
    [switch]$UseExplicitComponents,
    [string]$LogPath,
    [string]$ResultPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'snapscan-common.ps1')

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$payload = Get-SnapPayloadRootDefault -Explicit $PayloadRoot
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
if ([string]::IsNullOrWhiteSpace($LogPath)) {
    if ($DryRun) { $LogPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-update-dryrun-$stamp.log" }
    else { $LogPath = Join-Path $ProgramDataRoot "Logs\update-$stamp.log" }
}
if ([string]::IsNullOrWhiteSpace($ResultPath)) {
    if ($DryRun) { $ResultPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-update-dryrun-$stamp.result.txt" }
    else { $ResultPath = Join-Path $ProgramDataRoot "Logs\update-$stamp.result.txt" }
}

Initialize-SnapResult -Title "SnapScan-Windows Update auf 0.1.0-alpha.1" -LogPath $LogPath -ResultPath $ResultPath
Write-SnapLog "Nutzlast: $payload"

if (-not $DryRun) {
    if (-not $ConfirmUpdate) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Explizite Bestaetigung -ConfirmUpdate erforderlich.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: -ConfirmUpdate fehlt.'
        exit 2
    }
    if (-not (Test-SnapAdmin)) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Administratorrechte erforderlich (UAC). Es wurde nichts geaendert.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: keine Administratorrechte.'
        exit 2
    }
}

$oldVersion = if ($installInfo.Installed) { $installInfo.Version } else { 'nicht installiert' }
Write-SnapLog "Erkannte Version: $oldVersion; Zielversion: 0.1.0-alpha.1; InstallDir: $InstallDir"
if (-not $installInfo.Installed) {
    Write-SnapLog "Hinweis: Keine install-info.txt gefunden; Update verhaelt sich wie Erstinstallation der erkannten Komponenten."
}

if (-not $DryRun) {
    $running = @()
    try {
        $running = @(Get-Process -ErrorAction SilentlyContinue | Where-Object {
            $p = $null
            try { $p = $_.Path } catch { $p = $null }
            if ($p -and ($p.StartsWith($InstallDir, [System.StringComparison]::OrdinalIgnoreCase))) { return $true }
            return $false
        } | Select-Object -ExpandProperty ProcessName -Unique)
    } catch { $running = @() }
    if ($running.Count -gt 0) {
        Add-SnapComponent 'SYSTEM' 'FAIL' "Laufende SnapScan-Prozesse aus $InstallDir erkannt: $($running -join ', '). Bitte beenden und Update erneut starten."
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: Komponenten sind in Benutzung.'
        exit 1
    }
}

$win = Get-SnapSystemRoot
$manifestComponents = @()
if (Test-Path -LiteralPath $installInfo.ManifestPath) {
    foreach ($line in (Get-Content -LiteralPath $installInfo.ManifestPath -Encoding UTF8 -ErrorAction SilentlyContinue)) {
        if ([string]::IsNullOrWhiteSpace($line)) { continue }
        $manifestComponents += (($line -split '\|', 2)[0])
    }
}
$detectedTw32 = (Test-Path -LiteralPath (Join-Path $win 'twain_32\SnapScan\SnapScanTWAIN32.ds')) -or ($manifestComponents -contains 'TWAIN32')
$detectedTw64 = (Test-Path -LiteralPath (Join-Path $win 'twain_64\SnapScan\SnapScanTWAIN64.ds')) -or ($manifestComponents -contains 'TWAIN64')
$detectedTools = (Test-Path -LiteralPath (Join-Path $InstallDir 'snapscan-system-check.exe')) -or ($manifestComponents -contains 'DIAG_TOOLS')
$detectedDocs = (Test-Path -LiteralPath (Join-Path $InstallDir 'docs')) -or ($manifestComponents -contains 'DOCS')
$detectedFirmware = Test-Path -LiteralPath (Join-Path $ProgramDataRoot 'Firmware')
$detectedWia = (Test-SnapSnapScanBinding (Get-SnapScannerBinding)) -or (@(Get-SnapSnapScanOemInfs).Count -gt 0) -or ($manifestComponents -contains 'WIA')

$useWia = $false
$useTw32 = $false
$useTw64 = $false
$useTools = $false
$useDocs = $false
$useFirmware = $false
if ($UseExplicitComponents) {
    $useWia = [bool]$InstallWia
    $useTw32 = [bool]$InstallTwain32
    $useTw64 = [bool]$InstallTwain64
    $useTools = [bool]$InstallDiagTools
    $useDocs = [bool]$InstallDocs
    $useFirmware = [bool]$InstallFirmwareManagement
} else {
    $useWia = [bool]$InstallWia -or $detectedWia
    $useTw32 = [bool]$InstallTwain32 -or $detectedTw32
    $useTw64 = [bool]$InstallTwain64 -or $detectedTw64
    $useTools = [bool]$InstallDiagTools -or $detectedTools
    $useDocs = [bool]$InstallDocs -or $detectedDocs
    $useFirmware = [bool]$InstallFirmwareManagement -or $detectedFirmware
    if (-not ($useWia -or $useTw32 -or $useTw64 -or $useTools -or $useDocs -or $useFirmware)) {
        $useTools = $true
        $useDocs = $true
    }
}
$doBindUsb = [bool]$BindUsbDriver
if ($doBindUsb -and -not $useWia) { $useWia = $true }

Write-SnapLog ("Komponenten fuer Update: WIA=$useWia USB-Bindung=$doBindUsb TWAIN32=$useTw32 TWAIN64=$useTw64 Werkzeuge=$useTools Doku=$useDocs Firmware=$useFirmware")

$installScript = Join-Path $PSScriptRoot 'install-snapscan.ps1'
if (-not (Test-Path -LiteralPath $installScript -PathType Leaf)) {
    Add-SnapComponent 'SYSTEM' 'FAIL' "install-snapscan.ps1 fehlt: $installScript"
    Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Update-Skript unvollstaendig.'
    exit 1
}
$argsList = @(
    '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $installScript,
    '-PayloadRoot', $payload,
    '-InstallDir', $InstallDir,
    '-ProgramDataRoot', $ProgramDataRoot,
    '-LogPath', $LogPath,
    '-ResultPath', $ResultPath
)
if ($DryRun) { $argsList += '-DryRun' } else { $argsList += '-ConfirmInstall' }
if ($useWia) { $argsList += '-InstallWia' }
if ($doBindUsb) { $argsList += '-BindUsbDriver' }
if ($ConfirmUsbBinding) { $argsList += '-ConfirmUsbBinding' }
if ($useTw32) { $argsList += '-InstallTwain32' }
if ($useTw64) { $argsList += '-InstallTwain64' }
if ($useTools) { $argsList += '-InstallDiagTools' }
if ($useDocs) { $argsList += '-InstallDocs' }
if ($useFirmware) { $argsList += '-InstallFirmwareManagement' }
if (-not [string]::IsNullOrWhiteSpace($FirmwareSource)) { $argsList += @('-FirmwareSource', $FirmwareSource) }

Write-SnapLog "Starte: $installScript"
$out = & powershell.exe @argsList 2>&1 | Out-String
$exitCode = $LASTEXITCODE
if ($out.Trim()) {
    foreach ($line in ($out -split "`r?`n")) { Write-Host $line }
}
exit $exitCode
