<#
.SYNOPSIS
  Deinstalliert den SnapScan-WIA-Minidriver aus dem Treiberstore.
.DESCRIPTION
  Sucht den von SnapScanWIA.inf gestageten OEM-Treiber (Provider
  "SnapScan-Windows") und loescht ihn per pnputil /delete-driver
  /uninstall. Erfordert Administratorrechte und -ConfirmUninstall.
  Zeigt betroffene Geraete/Treiber vorher an. Aendert nichts an der
  VueScan-Installation; die Hamrick-Bindung wird mit
  driver\restore-driver.ps1 wiederhergestellt.
.EXAMPLE
  powershell -File driver\uninstall-driver.ps1 -ConfirmUninstall
#>
[CmdletBinding()]
param(
    [switch]$ConfirmUninstall
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $ConfirmUninstall) {
    Write-Host "Abgebrochen: explizite Bestaetigung erforderlich: -ConfirmUninstall"
    exit 2
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Administratorrechte erforderlich (PowerShell als Administrator starten)."
}

Write-Host "Aktueller Zustand:"
$device = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($device) {
    Write-Host "  $($device.FriendlyName) [$($device.InstanceId)] Status=$($device.Status)"
    foreach ($prop in (Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName `
        DEVPKEY_Device_DriverInfPath, DEVPKEY_Device_DriverProvider, DEVPKEY_Device_DriverVersion -ErrorAction SilentlyContinue)) {
        Write-Host "  $($prop.KeyName): $($prop.Data)"
    }
}

Write-Host "Suche SnapScan-Windows-Treiber im Store ..."
$enum = & pnputil.exe /enum-drivers
$lines = $enum -split "`r?`n"
$oemInfs = @()
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match 'Providername:\s*SnapScan-Windows' -or $lines[$i] -match 'Provider name:\s*SnapScan-Windows') {
        for ($j = [Math]::Max(0, $i - 3); $j -le $i; $j++) {
            if ($lines[$j] -match 'Published Name:\s*(oem\d+\.inf)' -or $lines[$j] -match 'Original Name:\s*(SnapScanWIA\.inf)') {
                if ($Matches[1] -match '^oem') { $oemInfs += $Matches[1] }
            }
        }
    }
}
$oemInfs = @($oemInfs | Sort-Object -Unique)

if ($oemInfs.Count -eq 0) {
    Write-Host "Kein SnapScan-Windows-Treiber im Store gefunden - nichts zu tun."
    Write-Host "(Falls das Geraet noch mit SnapScan gebunden ist: driver\restore-driver.ps1 ausfuehren.)"
    exit 0
}

foreach ($oem in $oemInfs) {
    Write-Host "Loesche Treiberpaket $oem aus dem Store ..."
    & pnputil.exe /delete-driver $oem /uninstall
    Write-Host "  Exit: $LASTEXITCODE"
}

Write-Host ""
Write-Host "Zustand danach:"
$after = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($after) {
    Write-Host "  $($after.FriendlyName) [$($after.InstanceId)] Status=$($after.Status)"
} else {
    Write-Host "  Geraet nicht gefunden."
}
Write-Host "Die urspruengliche Hamrick-Bindung wird bei Bedarf mit driver\restore-driver.ps1 wiederhergestellt."
exit 0
