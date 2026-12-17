<#
.SYNOPSIS
  Prueft Staging und (falls vorhanden) Installation der TWAIN-DS.
.DESCRIPTION
  Nur lesend: .ds-Dateien (Groesse, Maschine, Export DS_Entry per
  dumpbin falls vorhanden), SHA-256-Vergleich Staging vs. Installation
  und DSM-Vorhandensein. Aendert nichts. Exit 1 bei FAILs.
.EXAMPLE
  powershell -File scripts\validate-twain.ps1
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Release'
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:failures = 0
function Report([bool]$Ok, [string]$Text) {
    if ($Ok) { Write-Host "  [OK]   $Text" } else { Write-Host "  [FAIL] $Text"; $script:failures++ }
}
function Report-Warn([string]$Text) { Write-Host "  [WARN] $Text" }

$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $root "output\twain\$Configuration"
$win = $env:SystemRoot
if ([string]::IsNullOrWhiteSpace($win)) { $win = 'C:\Windows' }

$dumpbinPath = $null
$dumpbinCmd = Get-Command dumpbin.exe -ErrorAction SilentlyContinue
if ($dumpbinCmd) { $dumpbinPath = $dumpbinCmd.Source }
if (-not $dumpbinPath) {
    $vcRoot = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\2022'
    $hit = Get-ChildItem -Path (Join-Path $vcRoot '*\VC\Tools\MSVC\*\bin\Hostx64\x64\dumpbin.exe') -ErrorAction SilentlyContinue |
        Sort-Object FullName -Descending | Select-Object -First 1
    if ($hit) { $dumpbinPath = $hit.FullName }
}

function Check-Ds([string]$Path, [string]$ExpectedMachine, [string]$Label) {
    $exists = Test-Path -LiteralPath $Path
    Report $exists "$Label vorhanden: $Path"
    if (-not $exists) { return }
    $item = Get-Item -LiteralPath $Path
    Write-Host "    Groesse: $($item.Length) Byte"
    if ($dumpbinPath) {
        $ErrorActionPreference = 'Continue'
        $headers = & $dumpbinPath /headers $Path 2>&1 | Out-String
        $exports = & $dumpbinPath /exports $Path 2>&1 | Out-String
        $ErrorActionPreference = 'Stop'
        Report ($headers -match [regex]::Escape($ExpectedMachine)) "Maschine: $ExpectedMachine"
        Report ($exports -match 'DS_Entry') "Export DS_Entry vorhanden"
    } else {
        Report-Warn "dumpbin nicht gefunden - Maschinen-/Exportpruefung uebersprungen"
    }
}

Write-Host "== Staging ($stage)"
Check-Ds (Join-Path $stage 'SnapScanTWAIN32.ds') '14C machine' 'x86-DS (Staging)'
Check-Ds (Join-Path $stage 'SnapScanTWAIN64.ds') '8664 machine' 'x64-DS (Staging)'

Write-Host "== Installation"
$installed32 = Join-Path $win 'twain_32\SnapScan\SnapScanTWAIN32.ds'
$installed64 = Join-Path $win 'twain_64\SnapScan\SnapScanTWAIN64.ds'
Check-Ds $installed32 '14C machine' 'x86-DS (installiert)'
Check-Ds $installed64 '8664 machine' 'x64-DS (installiert)'

foreach ($pair in @(
    @((Join-Path $stage 'SnapScanTWAIN32.ds'), $installed32),
    @((Join-Path $stage 'SnapScanTWAIN64.ds'), $installed64))) {
    if ((Test-Path -LiteralPath $pair[0]) -and (Test-Path -LiteralPath $pair[1])) {
        $h1 = (Get-FileHash -LiteralPath $pair[0] -Algorithm SHA256).Hash
        $h2 = (Get-FileHash -LiteralPath $pair[1] -Algorithm SHA256).Hash
        Report ($h1 -eq $h2) "SHA-256 Staging == Installation: $(Split-Path -Leaf $pair[1])"
    }
}

Write-Host "== DSM"
$dsm32 = Join-Path $win 'twain_32.dll'
$dsm64a = Join-Path $win 'System32\twain_64.dll'
$dsm64b = Join-Path $win 'SysWOW64\twain_64.dll'
if (Test-Path -LiteralPath $dsm32) { Report $true "32-Bit-DSM vorhanden: $dsm32" }
else { Report-Warn "Kein 32-Bit-DSM gefunden (twain_32.dll fehlt)" }
if ((Test-Path -LiteralPath $dsm64a) -or (Test-Path -LiteralPath $dsm64b)) {
    Report $true '64-Bit-DSM vorhanden (twain_64.dll)'
} else {
    Report-Warn 'Kein 64-Bit-DSM gefunden - 64-Bit-TWAIN-Apps koennen die DS erst nach DSM-Installation nutzen (docs\twain_installation.md)'
}

Write-Host ""
if ($script:failures -gt 0) {
    Write-Host "Validate: $($script:failures) FAIL(s)"
    exit 1
}
Write-Host "Validate: OK (Warnungen moeglich, s. o.)"
