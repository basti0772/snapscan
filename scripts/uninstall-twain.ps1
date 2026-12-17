<#
.SYNOPSIS
  Entfernt die SnapScan-TWAIN-Datenquellen (nur unsere .ds-Dateien).
.DESCRIPTION
  Loescht nur SnapScanTWAIN32.ds/SnapScanTWAIN64.ds in
  %SystemRoot%\twain_32\SnapScan\ bzw. twain_64\SnapScan\.
  DSM-Dateien und fremde Datenquellen (VueScan, WIA-TWAIN u. a.)
  bleiben unveraendert. Erfordert -ConfirmUninstall + Administrator.
.EXAMPLE
  powershell -File scripts\uninstall-twain.ps1 -ConfirmUninstall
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

$win = $env:SystemRoot
if ([string]::IsNullOrWhiteSpace($win)) { $win = 'C:\Windows' }
$targets = @(
    (Join-Path $win 'twain_32\SnapScan\SnapScanTWAIN32.ds'),
    (Join-Path $win 'twain_64\SnapScan\SnapScanTWAIN64.ds')
)

foreach ($target in $targets) {
    if (Test-Path -LiteralPath $target) {
        Remove-Item -LiteralPath $target -Force
        Write-Host "Entfernt: $target"
    } else {
        Write-Host "Nicht vorhanden: $target"
    }
}
Write-Host "Fertig. Andere TWAIN-Datenquellen/DSM-Dateien wurden nicht veraendert."
