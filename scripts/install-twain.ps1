<#
.SYNOPSIS
  Installiert die SnapScan-TWAIN-Datenquellen (x86+x64) in die TWAIN-Ordner.
.DESCRIPTION
  Kopiert - nur mit -ConfirmInstall und Administratorrechten -
    output\twain\Release\SnapScanTWAIN32.ds
      -> %SystemRoot%\twain_32\SnapScan\
    output\twain\Release\SnapScanTWAIN64.ds
      -> %SystemRoot%\twain_64\SnapScan\
  Vorhandene SnapScan-Dateien werden als .bak-<Zeitstempel> gesichert.
  Die DSM-Dateien (twain_32.dll/twain_64.dll) und fremde Datenquellen
  (z. B. VueScan.ds, wiatwain.ds) werden NICHT veraendert. Keine
  Aenderung von Signatur-/Sicherheits-/Testmodus-Einstellungen.
  Zuruecksetzen: scripts\uninstall-twain.ps1 -ConfirmUninstall
.EXAMPLE
  powershell -File scripts\install-twain.ps1 -ConfirmInstall
#>
[CmdletBinding()]
param(
    [switch]$ConfirmInstall,
    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Release'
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

$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $root "output\twain\$Configuration"
$win = $env:SystemRoot
if ([string]::IsNullOrWhiteSpace($win)) { $win = 'C:\Windows' }

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$pairs = @(
    @{ Source = (Join-Path $stage 'SnapScanTWAIN32.ds'); Dir = (Join-Path $win 'twain_32\SnapScan') },
    @{ Source = (Join-Path $stage 'SnapScanTWAIN64.ds'); Dir = (Join-Path $win 'twain_64\SnapScan') }
)

foreach ($pair in $pairs) {
    if (-not (Test-Path -LiteralPath $pair.Source)) {
        throw "Staging-Datei fehlt: $($pair.Source)`tBitte zuerst scripts\build-twain.ps1 ausfuehren."
    }
}

foreach ($pair in $pairs) {
    New-Item -ItemType Directory -Force -Path $pair.Dir | Out-Null
    $dest = Join-Path $pair.Dir (Split-Path -Leaf $pair.Source)
    if (Test-Path -LiteralPath $dest) {
        $backup = "$dest.bak-$stamp"
        Copy-Item -LiteralPath $dest -Destination $backup -Force
        Write-Host "Gesichert: $backup"
    }
    Copy-Item -LiteralPath $pair.Source -Destination $dest -Force
    Write-Host "Installiert: $dest"
}

Write-Host ""
Write-Host "Pruefung: scripts\validate-twain.ps1"
Write-Host "Hinweis: Eine 64-Bit-TWAIN-Anwendung braucht zusaetzlich einen offiziellen"
Write-Host "64-Bit-DSM (twain_64.dll) - siehe docs\twain_installation.md. Dieser wird"
Write-Host "durch dieses Skript NICHT installiert oder ueberschrieben."
