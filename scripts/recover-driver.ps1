<#
.SYNOPSIS
  Stellt die vorherige Hamrick/VueScan-Treiberbindung wieder her (Wrapper).
.DESCRIPTION
  Ruft driver\restore-driver.ps1 -ConfirmRestore nach expliziter Bestaetigung
  -ConfirmRestore und mit Administratorrechten auf. Nur die Geraeteinstanz
  USB\VID_04B8&PID_0121 und SnapScan-Windows-Pakete werden behandelt; die
  VueScan-Installation selbst und fremde Pakete bleiben unveraendert.
  -DryRun zeigt den Zustand und die geplanten Schritte ohne Aenderungen.
.EXAMPLE
  powershell -File scripts\recover-driver.ps1 -DryRun
#>
[CmdletBinding()]
param(
    [switch]$ConfirmRestore,
    [switch]$DryRun,
    [string]$PayloadRoot,
    [string]$ProgramDataRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'snapscan-common.ps1')

if ([string]::IsNullOrWhiteSpace($PayloadRoot)) {
    $PayloadRoot = Split-Path -Parent $PSScriptRoot
}
if ([string]::IsNullOrWhiteSpace($ProgramDataRoot)) { $ProgramDataRoot = Get-SnapProgramDataRoot }
$restoreScript = Join-Path $PayloadRoot 'driver\restore-driver.ps1'

$binding = Get-SnapScannerBinding
$hamrick = Find-SnapHamrickInf
$oems = @(Get-SnapSnapScanOemInfs)
$boundToSnap = Test-SnapSnapScanBinding $binding

Write-Host "SnapScan-Windows Treiberwiederherstellung (nur lesende Vorschau bei -DryRun)"
if ($binding.Found) {
    Write-Host "  Geraet: $($binding.InstanceId) | $($binding.FriendlyName) | Status=$($binding.Status)"
    Write-Host "  Bindung: Anbieter=$($binding.DriverProvider) INF=$($binding.DriverInfPath) Version=$($binding.DriverVersion) Dienst=$($binding.Service)"
} else {
    Write-Host "  Kein Geraet USB\VID_04B8&PID_0121 gefunden."
}
if ($hamrick) { Write-Host "  Hamrick/VueScan-INF: $hamrick" } else { Write-Host "  Hamrick/VueScan-INF: NICHT gefunden" }
if ($oems.Count -gt 0) { Write-Host "  SnapScan-OEM-Pakete: $($oems -join ', ')" } else { Write-Host "  SnapScan-OEM-Pakete: keine" }

if ($DryRun) {
    Write-Host "DryRun-Plan:"
    if (-not $hamrick) {
        Write-Host "  [WARN] Keine Hamrick-INF gefunden. Automatische Wiederherstellung nicht moeglich; VueScan-Referenzinstallation pruefen (nicht veraendern)."
    } else {
        if ($boundToSnap) {
            Write-Host "  1) Geraeteinstanz $($binding.InstanceId) per pnputil /remove-device entfernen (nur bei SnapScan-Bindung)."
        } else {
            Write-Host "  1) Keine Geraeteentfernung noetig (Geraet ist nicht an SnapScan gebunden)."
        }
        if ($oems.Count -gt 0) {
            Write-Host "  2) SnapScan-OEM-Pakete ($($oems -join ', ')) per pnputil /delete-driver /force entfernen."
        } else {
            Write-Host "  2) Keine SnapScan-OEM-Pakete zu entfernen."
        }
        Write-Host "  3) Hamrick-INF per pnputil /add-driver /install wieder stagen/installieren: $hamrick"
        Write-Host "  Danach ggf. USB ab-/anstecken und driver\validate-driver.ps1 ausfuehren; VueScan-Referenztest."
    }
    Write-Host "DryRun beendet: keine Aenderungen vorgenommen."
    if (-not $hamrick) { exit 1 }
    exit 0
}

if (-not $ConfirmRestore) {
    Write-Host "Abgebrochen: explizite Bestaetigung erforderlich: -ConfirmRestore"
    exit 2
}
if (-not (Test-SnapAdmin)) {
    Write-Host "Administratorrechte erforderlich (PowerShell als Administrator starten). Es wurde nichts geaendert."
    exit 2
}
if (-not (Test-Path -LiteralPath $restoreScript -PathType Leaf)) {
    Write-Host "FEHLER: driver\restore-driver.ps1 nicht gefunden: $restoreScript"
    exit 1
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$backupDir = Join-Path $ProgramDataRoot "Backup\recovery-$stamp"
try {
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null
    Write-SnapTextFileUtf8 -Path (Join-Path $backupDir 'binding-before-recovery.txt') -Lines @(
        "Zeitpunkt=$((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))",
        "Geraet=$($binding.InstanceId)",
        "Anbieter=$($binding.DriverProvider)",
        "INF=$($binding.DriverInfPath)",
        "Version=$($binding.DriverVersion)",
        "Dienst=$($binding.Service)",
        "HamrickINF=$hamrick",
        "SnapScanOemPakete=$($oems -join ', ')"
    )
    Write-Host "Zustand vor Wiederherstellung protokolliert: $backupDir"
} catch {
    Write-Host "WARN: Protokollierung vor Wiederherstellung fehlgeschlagen: $($_.Exception.Message)"
}

Write-Host "Starte driver\restore-driver.ps1 -ConfirmRestore ..."
& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $restoreScript -ConfirmRestore
exit $LASTEXITCODE
