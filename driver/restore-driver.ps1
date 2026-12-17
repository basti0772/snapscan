<#
.SYNOPSIS
  Stellt die urspruengliche Geraetebindung (Hamrick/VueScan, usbscan.sys) wirksam wieder her.
.DESCRIPTION
  Wichtig (Befund Test G, D-013): Reines pnputil /add-driver /install
  der Hamrick-INF genuegt NICHT, weil die SnapScan-INF mit
  DriverVer-Datum 2026 die Hamrick-INF (2006) im Ranking schlaegt.
  Dieses Skript fuehrt daher die nachgewiesene Reihenfolge aus:
    1) Geraeteinstanz(en) USB\VID_04B8&PID_0121 per
       pnputil /remove-device entfernen,
    2) alle SnapScan-Windows-OEM-Pakete aus dem Store loeschen
       (pnputil /delete-driver <oem>.inf /force),
    3) Hamrick-INF per pnputil /add-driver /install stagen/installieren.
  Die VueScan-Installation selbst wird nicht veraendert, entfernt
  oder neu installiert. Erfordert Administratorrechte und
  -ConfirmRestore. Zeigt betroffene Geraete/Treiber vorher an.
  Das Geraet erscheint ggf. erst nach USB-Neuaufnahme wieder
  (ab-/anstecken; bei Haenger vollstaendiger USB+Power-Zyklus ~30 s).
.EXAMPLE
  powershell -File driver\restore-driver.ps1 -ConfirmRestore
#>
[CmdletBinding()]
param(
    [switch]$ConfirmRestore
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not $ConfirmRestore) {
    Write-Host "Abgebrochen: explizite Bestaetigung erforderlich: -ConfirmRestore"
    exit 2
}

$identity = [Security.Principal.WindowsIdentity]::GetCurrent()
$principal = New-Object Security.Principal.WindowsPrincipal($identity)
if (-not $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)) {
    throw "Administratorrechte erforderlich (PowerShell als Administrator starten)."
}

function Show-Binding([string]$Label) {
    Write-Host "--- $Label"
    $device = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue | Select-Object -First 1
    if (-not $device) {
        Write-Host "  Kein Geraet USB\VID_04B8&PID_0121 gefunden ( ggf. USB neu enumerieren)."
        return
    }
    Write-Host "  $($device.FriendlyName) [$($device.InstanceId)] Status=$($device.Status)"
    foreach ($prop in (Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName `
        DEVPKEY_Device_DriverInfPath, DEVPKEY_Device_DriverProvider, DEVPKEY_Device_DriverVersion, DEVPKEY_Device_Service -ErrorAction SilentlyContinue)) {
        Write-Host "  $($prop.KeyName): $($prop.Data)"
    }
}

function Find-HamrickInf {
    foreach ($inf in (Get-ChildItem 'C:\Windows\INF\oem*.inf' -ErrorAction SilentlyContinue)) {
        $content = Get-Content -LiteralPath $inf.FullName -Raw -ErrorAction SilentlyContinue
        if ($content -match 'VID_04B8&PID_0121' -and $content -match 'Hamrick') {
            return $inf.FullName
        }
    }
    return $null
}

function Get-SnapScanOemInfs {
    $names = @()
    foreach ($inf in (Get-ChildItem 'C:\Windows\INF\oem*.inf' -ErrorAction SilentlyContinue)) {
        $content = Get-Content -LiteralPath $inf.FullName -Raw -ErrorAction SilentlyContinue
        if ($content -match 'VID_04B8&PID_0121' -and $content -match 'SnapScan-Windows') {
            $names += $inf.Name
        }
    }
    return @($names | Sort-Object -Unique)
}

Show-Binding "Vorher"
Write-Host ""

Write-Host "Suche Hamrick-INF mit USB\VID_04B8&PID_0121 im INF-Verzeichnis ..."
$hamrickInf = Find-HamrickInf
if ($null -eq $hamrickInf) {
    throw "Keine Hamrick-INF (VID_04B8&PID_0121) gefunden. VueScan-Installation pruefen (nicht veraendern) oder VueScan-Herstellerunterstuetzung nutzen."
}
Write-Host "Gefunden: $hamrickInf"

$snapOems = @(Get-SnapScanOemInfs)
if ($snapOems.Count -eq 0) {
    Write-Host "Keine SnapScan-Windows-OEM-Pakete im Store gefunden."
} else {
    Write-Host "Gefundene SnapScan-Windows-OEM-Pakete: $($snapOems -join ', ')"
}

$devices = @(Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue)
if ($devices.Count -eq 0) {
    Write-Host "Keine Geraeteinstanz USB\VID_04B8&PID_0121 vorhanden - Schritt 1 entfaellt."
} else {
    Write-Host ""
    Write-Host "Schritt 1: Geraeteinstanz(en) entfernen (pnputil /remove-device) ..."
    foreach ($device in $devices) {
        Write-Host "  Entferne $($device.InstanceId) ..."
        & pnputil.exe /remove-device $device.InstanceId
        $removeExit = $LASTEXITCODE
        Write-Host "  Exit: $removeExit"
        if ($removeExit -ne 0) {
            throw "pnputil /remove-device fuer $($device.InstanceId) fehlgeschlagen (Exit $removeExit). Abbruch vor Store-Loeschung."
        }
    }
}

if ($snapOems.Count -gt 0) {
    Write-Host ""
    Write-Host "Schritt 2: SnapScan-Windows-Pakete aus dem Store loeschen (pnputil /delete-driver /force) ..."
    foreach ($oem in $snapOems) {
        Write-Host "  Loesche $oem ..."
        & pnputil.exe /delete-driver $oem /force
        $deleteExit = $LASTEXITCODE
        Write-Host "  Exit: $deleteExit"
        if ($deleteExit -ne 0) {
            throw "pnputil /delete-driver $oem fehlgeschlagen (Exit $deleteExit). Hamrick-Installation abgebrochen; Zustand pruefen (validate-driver.ps1)."
        }
    }
}

Write-Host ""
Write-Host "Schritt 3: Hamrick-INF stagen/installieren (pnputil /add-driver /install) ..."
& pnputil.exe /add-driver $hamrickInf /install
$exitCode = $LASTEXITCODE
Write-Host ""
Show-Binding "Nachher"
if ($exitCode -ne 0) {
    Write-Host "pnputil meldet Fehler (Exit $exitCode)."
    exit $exitCode
}
Write-Host "Bindung wiederhergestellt. Falls das Geraet oben nicht erscheint: USB ab-/anstecken"
Write-Host "(ggf. vollstaendiger USB+Power-Zyklus ~30 s) und danach driver\validate-driver.ps1 ausfuehren."
Write-Host "Bitte VueScan einmal starten und einen Testscan ausfuehren, um die"
Write-Host "Referenzinstallation zu verifizieren (docs/driver_rollback.md)."
exit 0
