<#
.SYNOPSIS
  Installiert den offiziellen 64-Bit-TWAIN-DSM (twain_64.dll) ins System32.
.DESCRIPTION
  Kopiert - nur mit -ConfirmInstall und Administratorrechten -
    output\twain\DSM64\twain_64.dll (oder -SourcePath)
      -> %SystemRoot%\System32\twain_64.dll
  Quelle ist das offizielle Release des TWAIN Data Source Manager
  (TWAIN Working Group, LGPL; hier Release 2.4.3, windows\64\TWAINDSM.dll
  aus dem twain-dsm-Release heruntergeladen und als twain_64.dll gestagt).
  Windows liefert kein twain_64.dll mit; ohne diese Datei koennen
  64-Bit-TWAIN-Anwendungen keine Datenquelle laden. Der 32-Bit-DSM
  (twain_32.dll) und alle Datenquellen (z. B. VueScan.ds) bleiben
  unveraendert. Eine vorhandene twain_64.dll wird als
  .bak-<Zeitstempel> gesichert. Keine Aenderung von Signatur-/
  Sicherheits-/Testmodus-Einstellungen.
  Zuruecksetzen (Admin): Loeschen von twain_64.dll bzw. Backup zurueckkopieren.
.EXAMPLE
  powershell -File scripts\install-dsm64.ps1 -ConfirmInstall
#>
[CmdletBinding()]
param(
    [switch]$ConfirmInstall,
    [string]$SourcePath = ''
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
if ([string]::IsNullOrWhiteSpace($SourcePath)) {
    $SourcePath = Join-Path $root 'output\twain\DSM64\twain_64.dll'
}
if (-not (Test-Path -LiteralPath $SourcePath)) {
    throw "DSM-Staging-Datei fehlt: $SourcePath`tBitte die offizielle TWAINDSM.dll (x64) dorthin kopieren (docs\twain_installation.md)."
}

$info = (Get-Item -LiteralPath $SourcePath).VersionInfo
Write-Host "Quelle: $SourcePath"
Write-Host "  Dateiversion: $($info.FileVersion)  Beschreibung: $($info.FileDescription)"
if ($info.FileVersion -notlike '2.4.*') {
    Write-Host "WARNUNG: Dateiversion ist nicht 2.4.x - Installation wird fortgesetzt (bewusst pruefen)."
}

$win = $env:SystemRoot
if ([string]::IsNullOrWhiteSpace($win)) { $win = 'C:\Windows' }
$dest = Join-Path $win 'System32\twain_64.dll'

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if (Test-Path -LiteralPath $dest) {
    $backup = "$dest.bak-$stamp"
    Copy-Item -LiteralPath $dest -Destination $backup -Force
    Write-Host "Gesichert: $backup"
}

$sourceHash = (Get-FileHash -LiteralPath $SourcePath -Algorithm SHA256).Hash
Copy-Item -LiteralPath $SourcePath -Destination $dest -Force
$destHash = (Get-FileHash -LiteralPath $dest -Algorithm SHA256).Hash
if ($sourceHash -ne $destHash) {
    throw "Hash-Abweichung nach dem Kopieren: Quelle $sourceHash vs. Ziel $destHash"
}
Write-Host "Installiert: $dest (SHA-256 geprueft)"
Write-Host ""
Write-Host "Pruefung: scripts\validate-twain.ps1"
Write-Host "Hinweis: Der 64-Bit-DSM ist eine Systemkomponente fuer alle TWAIN-Apps;"
Write-Host "Ruecknahme (Admin): $dest loeschen oder Backup zurueckkopieren."
