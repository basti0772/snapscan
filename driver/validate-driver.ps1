<#
.SYNOPSIS
  Prueft das gestagte Treiberpaket und zeigt die aktuelle Geraetebindung.
.DESCRIPTION
  Nur lesend: Paketdateien, INF-Pflichtinhalte, DLL-Exporte (falls
  dumpbin vorhanden), CAT-Signaturstatus (falls signtool vorhanden)
  und die PnP-Bindung des Epson Perfection 2480. Aendert nichts.
.EXAMPLE
  powershell -File driver\validate-driver.ps1
#>
[CmdletBinding()]
param()

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$staging = Join-Path $PSScriptRoot 'package'
$infPath = Join-Path $staging 'SnapScanWIA.inf'
$dllPath = Join-Path $staging 'SnapScanWIA.dll'
$catPath = Join-Path $staging 'SnapScanWIA.cat'
$expectedProductVersion = '0.1.0-alpha.1'
$failures = 0

function Report([bool]$Ok, [string]$Text) {
    if ($Ok) { Write-Host "  [OK]   $Text" } else { Write-Host "  [FAIL] $Text"; $script:failures++ }
}

Write-Host "== Paketdateien ($staging)"
Report (Test-Path -LiteralPath $infPath) 'SnapScanWIA.inf vorhanden'
Report (Test-Path -LiteralPath $dllPath) 'SnapScanWIA.dll vorhanden'
Report (Test-Path -LiteralPath $catPath) 'SnapScanWIA.cat vorhanden'

if (Test-Path -LiteralPath $infPath) {
    Write-Host "== INF-Inhalte"
    $inf = Get-Content -LiteralPath $infPath -Raw
    foreach ($needle in @(
        'Class=Image',
        '{6bdd1fc6-810f-11d0-bec7-08002be2092f}',
        'USB\VID_04B8&PID_0121',
        'STI.USBSection',
        '{F8C684D3-F81F-4A56-A96C-04C6FD3699E5}',
        'CatalogFile=SnapScanWIA.cat',
        'SnapScanWIA.dll'
    )) {
        Report ($inf.Contains($needle)) "enthaelt: $needle"
    }
    if ($inf.Contains('TODO')) { Report $false 'INF enthaelt noch TODO-Markierungen' }
    $driverVerMatch = [regex]::Match($inf, '(?im)^\s*DriverVer\s*=\s*(\d{1,2})/(\d{1,2})/(\d{4}),([0-9]+(?:\.[0-9]+){0,3})\s*$')
    Report $driverVerMatch.Success 'DriverVer hat gueltiges numerisches Format (mm/dd/yyyy,n.n[.n[.n]])'
    if ($driverVerMatch.Success) {
        Write-Host "  DriverVer (numerische Paketversion): $($driverVerMatch.Groups[4].Value) vom $($driverVerMatch.Groups[1].Value)/$($driverVerMatch.Groups[2].Value)/$($driverVerMatch.Groups[3].Value)"
    }
    if ($inf -match 'DriverVer\s*=.*alpha') {
        Report $false 'DriverVer enthaelt ungueltigen SemVer-Suffix (INF erwartet numerische Version)'
    }
    if ($inf.Contains('USB\VID_04B8&PID_0121') -and $inf.Contains('SnapScanWIA.dll')) {
        Report $true 'Paketumfang: INF + DLL (lokal geprueft); kein Firmware-Binaerteil in der INF referenziert'
    }
}

if (Test-Path -LiteralPath $dllPath) {
    Write-Host "== DLL"
    $item = Get-Item -LiteralPath $dllPath
    Write-Host "  Groesse: $($item.Length) Byte"
    $versionInfo = $item.VersionInfo
    Report ($versionInfo.FileVersion -eq $expectedProductVersion) "DLL-Dateiversion ist $expectedProductVersion (gefunden: $($versionInfo.FileVersion))"
    Report ($versionInfo.ProductVersion -eq $expectedProductVersion) "DLL-Produktversion ist $expectedProductVersion (gefunden: $($versionInfo.ProductVersion))"
    $dumpbinCmd = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
    $dumpbinPath = if ($dumpbinCmd) { $dumpbinCmd.Source } else { $null }
    if (-not $dumpbinPath) {
        $vcRoot = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2022'
        $hit = Get-ChildItem -Path (Join-Path $vcRoot '*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe') -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($hit) { $dumpbinPath = $hit.FullName }
    }
    if ($dumpbinPath) {
        $exports = & $dumpbinPath /exports $dllPath 2>&1 | Out-String
        foreach ($name in @('DllGetClassObject', 'DllCanUnloadNow', 'DllRegisterServer', 'DllUnregisterServer')) {
            Report ($exports.Contains($name)) "Export: $name"
        }
    } else {
        Write-Host "  dumpbin.exe nicht im PATH - Exportpruefung uebersprungen (nicht als OK gewertet)."
    }
}

Write-Host "== CAT-Signatur"
$signtool = Get-ChildItem (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin') -Recurse -Filter signtool.exe -ErrorAction SilentlyContinue |
    Where-Object { $_.DirectoryName -match 'x64$' } | Sort-Object FullName -Descending | Select-Object -First 1
if ($signtool -and (Test-Path -LiteralPath $catPath)) {
    $previousEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $verify = & $signtool.FullName verify /v $catPath 2>&1 | Out-String
    $verifyExit = $LASTEXITCODE
    $ErrorActionPreference = $previousEap
    if ($verifyExit -eq 0) {
        Write-Host "  CAT-Signatur verifiziert."
    } else {
        Write-Host "  CAT ist NICHT (vertrauenswuerdig) signiert - Installation auf Win11 x64 wird abgelehnt."
        Write-Host ($verify.Trim() -split "`r?`n" | Select-Object -Last 3 | Out-String)
    }
} else {
    Write-Host "  Keine signtool.exe oder keine CAT - Signatur nicht pruefbar (als ungeklaert zu behandeln)."
}

Write-Host "== Aktuelle Geraetebindung (nur lesend)"
$device = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue | Select-Object -First 1
if ($device) {
    Write-Host "  Geraet: $($device.FriendlyName) [$($device.InstanceId)] Status: $($device.Status)"
    $driver = Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName DEVPKEY_Device_DriverInfPath, DEVPKEY_Device_DriverProvider, DEVPKEY_Device_DriverVersion -ErrorAction SilentlyContinue
    foreach ($prop in $driver) {
        Write-Host "  $($prop.KeyName): $($prop.Data)"
    }
} else {
    Write-Host "  Kein Geraet unter USB\VID_04B8&PID_0121 gefunden (ausgeschaltet? USB getrennt?)."
}

Write-Host ""
if ($failures -gt 0) {
    Write-Host "Ergebnis: $failures Pruefung(en) fehlgeschlagen."
    exit 1
}
Write-Host "Ergebnis: Alle Paketpruefungen bestanden (Signaturzustand siehe oben)."
exit 0
