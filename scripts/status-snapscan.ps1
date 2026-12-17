<#
.SYNOPSIS
  Zeigt den aktuellen SnapScan-Windows-Installations- und Bindungsstatus (nur lesend).
.DESCRIPTION
  Liest Installationsinfo, Dateien, Versionen, TWAIN-Praesenz, Firmwarestatus,
  WIA-Bindung und Hamrick-INF. Aendert nichts und benoetigt keine Adminrechte.
.EXAMPLE
  powershell -File scripts\status-snapscan.ps1
#>
[CmdletBinding()]
param(
    [string]$InstallDir,
    [string]$ProgramDataRoot
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'snapscan-common.ps1')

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
$win = Get-SnapSystemRoot
$fwPath = Join-Path $ProgramDataRoot 'Firmware\esfw41.bin'

Write-Host "SnapScan-Windows Status (Produktversion 0.1.0-alpha.1, UNSIGNED)"
Write-Host "Installationsordner: $InstallDir"
Write-Host "ProgramData: $ProgramDataRoot"
if ($installInfo.Installed) {
    Write-Host "[OK] Installationsinfo: Version=$($installInfo.Version) InstallDir=$($installInfo.InstallDir) Zeitpunkt=$($installInfo.LastInstall)"
} else {
    Write-Host "[INFO] Keine Installationsinfo unter $($installInfo.InfoPath) gefunden (nicht installiert oder alte Version)."
}

function Show-FileStatus {
    param([string]$Label, [string]$Path)
    if (Test-Path -LiteralPath $Path -PathType Leaf) {
        $ver = ''
        try { $ver = (Get-Item -LiteralPath $Path).VersionInfo.ProductVersion } catch { $ver = '' }
        if ([string]::IsNullOrWhiteSpace($ver)) { $ver = (Get-Item -LiteralPath $Path).VersionInfo.FileVersion }
        if ([string]::IsNullOrWhiteSpace($ver)) { $ver = '-' }
        Write-Host "[OK] $Label : $Path (Version $ver)"
        return $true
    }
    Write-Host "[INFO] $Label : nicht vorhanden ($Path)"
    return $false
}

[void](Show-FileStatus 'TWAIN 32' (Join-Path $win 'twain_32\SnapScan\SnapScanTWAIN32.ds'))
[void](Show-FileStatus 'TWAIN 64' (Join-Path $win 'twain_64\SnapScan\SnapScanTWAIN64.ds'))
[void](Show-FileStatus 'TWAIN DSM 32' (Join-Path $win 'twain_32.dll'))
[void](Show-FileStatus 'TWAIN DSM 64' (Join-Path $win 'System32\twain_64.dll'))
[void](Show-FileStatus 'Werkzeug system-check' (Join-Path $InstallDir 'snapscan-system-check.exe'))
[void](Show-FileStatus 'Werkzeug diag' (Join-Path $InstallDir 'snapscan-diag.exe'))

$pkgDir = Join-Path $ProgramDataRoot 'Packages\WIA'
if (Test-Path -LiteralPath (Join-Path $pkgDir 'SnapScanWIA.inf')) {
    Write-Host "[OK] WIA-Paket bereitgestellt: $pkgDir"
} else {
    Write-Host "[INFO] WIA-Paket nicht bereitgestellt: $pkgDir"
}

$fwDir = Join-Path $ProgramDataRoot 'Firmware'
if (Test-Path -LiteralPath $fwPath) {
    $len = (Get-Item -LiteralPath $fwPath).Length
    $sha = Get-SnapSha256 $fwPath
    if ($len -eq 64000 -and $sha -in @('983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01', 'fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9')) {
        Write-Host "[OK] Firmware esfw41.bin vorhanden und gueltig (64000 Byte, SHA-256 OK): $fwPath"
    } else {
        Write-Host "[WARN] Firmware esfw41.bin vorhanden, aber ungueltig (Groesse $len, SHA-256 $sha): $fwPath"
    }
} elseif (Test-Path -LiteralPath $fwDir) {
    Write-Host "[WARN] Firmwareordner vorhanden, aber esfw41.bin fehlt (Scannen ggf. nicht moeglich): $fwDir"
} else {
    Write-Host "[INFO] Keine Firmwareverwaltung unter $fwDir"
}

$binding = Get-SnapScannerBinding
if ($binding.Found) {
    Write-Host "[INFO] Scanner: $($binding.InstanceId) | $($binding.FriendlyName) | Status=$($binding.Status)"
    Write-Host "[INFO] Bindung: Anbieter=$($binding.DriverProvider) INF=$($binding.DriverInfPath) Version=$($binding.DriverVersion) Dienst=$($binding.Service)"
    if (Test-SnapSnapScanBinding $binding) {
        Write-Host "[OK] Aktive Bindung: SnapScan-Windows (Version $($binding.DriverVersion))"
    } else {
        Write-Host "[INFO] Aktive Bindung: fremd/nicht SnapScan ($($binding.DriverProvider))"
    }
} else {
    Write-Host "[WARN] Kein Geraet USB\VID_04B8&PID_0121 gefunden (Scanner aus/USB getrennt/anderes Modell)."
}
$hamrick = Find-SnapHamrickInf
if ($hamrick) { Write-Host "[INFO] Hamrick/VueScan-INF vorhanden: $hamrick" } else { Write-Host "[INFO] Keine Hamrick/VueScan-INF gefunden" }
$oems = @(Get-SnapSnapScanOemInfs)
if ($oems.Count -gt 0) { Write-Host "[INFO] SnapScan-OEM-Pakete im Store: $($oems -join ', ')" } else { Write-Host "[INFO] Keine SnapScan-OEM-Pakete im Store" }
$logsDir = Join-Path $ProgramDataRoot 'Logs'
if (Test-Path -LiteralPath $logsDir) {
    $recent = @(Get-ChildItem -LiteralPath $logsDir -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 3)
    if ($recent.Count -gt 0) {
        Write-Host "[INFO] Letzte Protokolle: $((($recent | ForEach-Object { $_.Name }) -join ', '))"
    }
}
exit 0
