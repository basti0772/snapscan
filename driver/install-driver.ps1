<#
.SYNOPSIS
  Installiert den SnapScan-WIA-Minidriver (USB\VID_04B8&PID_0121).
.DESCRIPTION
  SICHERHEIT: Das Paket ist unsigniert; Windows 11 x64 wird die
  Installation voraussichtlich ablehnen. Dieses Skript aendert KEINE
  Signatur-/Sicherheits-/Testmodus-Einstellungen und erstellt keine
  Zertifikate. Es erfordert Administratorrechte und die explizite
  Bestaetigung -ConfirmInstall. Vor der Aenderung werden betroffene
  Geraete/Treiber angezeigt und ein Bindungsprotokoll gespeichert.
  Die VueScan-/Hamrick-Installation selbst wird nicht veraendert;
  die Wiederherstellung der urspruenglichen Bindung erfolgt mit
  driver\restore-driver.ps1.
.EXAMPLE
  powershell -File driver\install-driver.ps1 -ConfirmInstall
#>
[CmdletBinding()]
param(
    [switch]$ConfirmInstall
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $ConfirmInstall) {
    Write-Host "Abgebrochen: explizite Bestaetigung erforderlich: -ConfirmInstall"
    exit 2
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Administratorrechte erforderlich (PowerShell als Administrator starten)."
}

$staging = Join-Path $PSScriptRoot 'package'
$infPath = Join-Path $staging 'SnapScanWIA.inf'
foreach ($needed in @($infPath, (Join-Path $staging 'SnapScanWIA.dll'), (Join-Path $staging 'SnapScanWIA.cat'))) {
    if (-not (Test-Path -LiteralPath $needed)) {
        throw "Paketdatei fehlt: $needed`tBitte zuerst driver\build-driver.ps1 ausfuehren."
    }
}

function Show-Binding([string]$Label) {
    Write-Host "--- $Label"
    $device = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $device) {
        Write-Host "  Kein Geraet USB\VID_04B8&PID_0121 gefunden."
        return
    }
    Write-Host "  $($device.FriendlyName) [$($device.InstanceId)] Status=$($device.Status)"
    foreach ($prop in (Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName `
        DEVPKEY_Device_DriverInfPath, DEVPKEY_Device_DriverProvider, DEVPKEY_Device_DriverVersion, DEVPKEY_Device_Service -ErrorAction SilentlyContinue)) {
        Write-Host "  $($prop.KeyName): $($prop.Data)"
    }
}

Show-Binding "Vorher (aktuelle Bindung)"
Write-Host ""
Write-Host "Zu installierendes Paket: $infPath (unsigniert - siehe Warnung oben)"
Write-Host "Betroffen: nur USB\VID_04B8&PID_0121 (Epson Perfection 2480 Photo)."
Write-Host ""

$logDir = Join-Path $PSScriptRoot 'logs'
New-Item -ItemType Directory -Force -Path $logDir | Out-Null
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$logPath = Join-Path $logDir "install-$stamp.txt"
@(
    "SnapScan-Windows Treiberinstallation $stamp",
    "Vorher:",
    (Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue |
        ForEach-Object { "$($_.FriendlyName) [$($_.InstanceId)] $($_.Status)" }),
    "Paket: $infPath"
) | Set-Content -Encoding UTF8 -LiteralPath $logPath
Write-Host "Bindungsprotokoll: $logPath"
Write-Host ""

& pnputil.exe /add-driver $infPath /install
$exitCode = $LASTEXITCODE
Write-Host ""
Show-Binding "Nachher"
@(
    "pnputil ExitCode: $exitCode",
    "Nachher:",
    (Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue |
        ForEach-Object { "$($_.FriendlyName) [$($_.InstanceId)] $($_.Status)" })
) | Add-Content -Encoding UTF8 -LiteralPath $logPath

if ($exitCode -ne 0) {
    Write-Host "pnputil meldet Fehler (Exit $exitCode). Haeufigste Ursache: fehlende Signatur."
    Write-Host "Rueckfall: driver\restore-driver.ps1 (Hamrick/VueScan-Bindung wiederherstellen)."
    exit $exitCode
}
Write-Host "Installation durch pnputil abgeschlossen. Bitte mit snapscan-wia-test.exe --list pruefen"
Write-Host "und danach driver\restore-driver.ps1 bereithalten, falls Ruecksetzung noetig ist."
exit 0
