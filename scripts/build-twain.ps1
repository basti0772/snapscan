<#
.SYNOPSIS
  Baut die TWAIN-Datenquellen x86 und x64 und stagt sie unter output\twain.
.DESCRIPTION
  Baut aus derselben Quellbasis:
    SnapScanTWAIN32.ds / snapscan-twain-test32.exe (Win32)
    SnapScanTWAIN64.ds / snapscan-twain-test64.exe (x64)
  plus snapscan-twain-tests je Architektur. Ergebnisverzeichnis:
  output\twain\<Configuration>\ (git-ignoriert). Installiert nichts,
  aendert keine Systemeinstellungen.
.EXAMPLE
  powershell -File scripts\build-twain.ps1 -Configuration Release
  powershell -File scripts\build-twain.ps1 -Configuration Debug -RunTests
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug','Release')]
    [string]$Configuration = 'Release',
    [switch]$RunTests
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$stage = Join-Path $root "output\twain\$Configuration"
New-Item -ItemType Directory -Force -Path $stage | Out-Null

function Invoke-Checked([string]$FilePath, [string[]]$Arguments) {
    Write-Host ">> $FilePath $($Arguments -join ' ')"
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Befehl fehlgeschlagen (Exit $LASTEXITCODE): $FilePath $($Arguments -join ' ')"
    }
}

function Build-Arch([string]$Arch, [string]$Platform) {
    $buildDir = Join-Path $root "build\twain-$Arch-$Configuration"
    Invoke-Checked 'cmake' @('-S', $root, '-B', $buildDir, '-G', 'Visual Studio 17 2022', '-A', $Platform)
    Invoke-Checked 'cmake' @('--build', $buildDir, '--config', $Configuration,
        '--target', 'SnapScanTWAIN', 'SnapScanTwainTest', 'snapscan-twain-tests', '-j', '4')

    $suffix = if ($Arch -eq 'x64') { '64' } else { '32' }
    $builtDs = Join-Path $buildDir "$Configuration\SnapScanTWAIN$suffix.ds"
    $builtTest = Join-Path $buildDir "$Configuration\snapscan-twain-test$suffix.exe"
    $builtTests = Join-Path $buildDir "$Configuration\snapscan-twain-tests.exe"
    foreach ($needed in @($builtDs, $builtTest)) {
        if (-not (Test-Path -LiteralPath $needed)) {
            throw "Build-Artefakt fehlt: $needed"
        }
    }
    Copy-Item -LiteralPath $builtDs -Destination (Join-Path $stage "SnapScanTWAIN$suffix.ds") -Force
    Copy-Item -LiteralPath $builtTest -Destination (Join-Path $stage "snapscan-twain-test$suffix.exe") -Force
    if (Test-Path -LiteralPath $builtTests) {
        Copy-Item -LiteralPath $builtTests -Destination (Join-Path $stage "snapscan-twain-tests-$Arch.exe") -Force
    }
    if ($RunTests) {
        Write-Host "== TWAIN-Tests ($Arch, simuliertes Backend)"
        Invoke-Checked $builtTests @()
    }
    Write-Host "  gestagt: SnapScanTWAIN$suffix.ds, snapscan-twain-test$suffix.exe"
}

Build-Arch 'x64' 'x64'
Build-Arch 'x86' 'Win32'
Write-Host ""
Write-Host "Fertig. Staging: $stage"
Write-Host "Installation (Admin, explizit): scripts\install-twain.ps1 -ConfirmInstall"
