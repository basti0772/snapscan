<#
.SYNOPSIS
  Erstellt die unsignierten Release-Pakete fuer SnapScan-Windows 0.1.0-alpha.1.
.DESCRIPTION
  Baut optional Debug-frei Release-Artefakte (Core x64, TWAIN x86/x64,
  WIA-Staging) und erzeugt in release/:
    SnapScan-Windows-<Version>-Setup-UNSIGNED.exe  (Setup + angehaengte ZIP-Nutzlast)
    SnapScan-Windows-<Version>-Portable.zip
    SnapScan-Windows-<Version>-WIA-UNSIGNED.zip
    SnapScan-Windows-<Version>-TWAIN-x86.zip
    SnapScan-Windows-<Version>-TWAIN-x64.zip
    SHA256SUMS.txt
  Die Paketierung enthaelt KEINE Epson-Firmware (*.bin), keine fremden
  Treiber und signiert nichts. Sie prueft die Setup-Nutzlast anschliessend
  mit --validate-payload und berechnet SHA-256-Pruefsummen (keine
  digitale Signatur).
.EXAMPLE
  powershell -File scripts\package-release.ps1
.EXAMPLE
  powershell -File scripts\package-release.ps1 -SkipBuild
#>
[CmdletBinding()]
param(
    [string]$RepoRoot,
    [string]$Version = '0.1.0-alpha.1',
    [switch]$SkipBuild,
    [switch]$RunTests
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if ([string]::IsNullOrWhiteSpace($RepoRoot)) {
    $RepoRoot = Split-Path -Parent $PSScriptRoot
}
$RepoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path
$releaseDir = Join-Path $RepoRoot 'release'
$buildConfigDir = Join-Path $RepoRoot 'build\Release\Release'
$twainStage = Join-Path $RepoRoot 'output\twain\Release'
$driverPkg = Join-Path $RepoRoot 'driver\package'

function Invoke-Checked {
    param([string]$FilePath, [string[]]$Arguments)
    Write-Host ">> $FilePath $($Arguments -join ' ')"
    & $FilePath @Arguments
    if ($LASTEXITCODE -ne 0) {
        throw "Befehl fehlgeschlagen (Exit $LASTEXITCODE): $FilePath $($Arguments -join ' ')"
    }
}

function Require-File {
    param([string]$Path, [string]$Description)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "$Description fehlt: $Path (zuerst bauen bzw. ohne -SkipBuild ausfuehren)"
    }
}

function Ensure-NoFirmware {
    param([string]$Directory)
    $bins = @(Get-ChildItem -LiteralPath $Directory -Recurse -File -ErrorAction SilentlyContinue | Where-Object { $_.Name -match '\.bin$' })
    if ($bins.Count -gt 0) {
        throw "Firmware/verbotene .bin-Datei in Nutzlast gefunden: $($bins[0].FullName)"
    }
}

if (-not $SkipBuild) {
    $cmake = Get-Command cmake -ErrorAction SilentlyContinue
    if (-not $cmake) {
        throw 'cmake nicht im PATH gefunden. Ohne -SkipBuild bauen oder cmake-Pfad setzen.'
    }
    $buildRelease = Join-Path $RepoRoot 'build\Release'
    Invoke-Checked 'cmake' @('-S', $RepoRoot, '-B', $buildRelease, '-G', 'Visual Studio 17 2022', '-A', 'x64')
    Invoke-Checked 'cmake' @('--build', $buildRelease, '--config', 'Release', '--parallel')
    $twainScript = Join-Path $RepoRoot 'scripts\build-twain.ps1'
    Invoke-Checked 'powershell.exe' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $twainScript, '-Configuration', 'Release')
    $driverScript = Join-Path $RepoRoot 'driver\build-driver.ps1'
    Invoke-Checked 'powershell.exe' @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $driverScript, '-Configuration', 'Release')
}

if ($RunTests) {
    Invoke-Checked 'ctest' @('--test-dir', (Join-Path $RepoRoot 'build\Release'), '-C', 'Release', '--output-on-failure')
}

$required = @(
    (Join-Path $buildConfigDir 'snapscan-setup.exe'),
    (Join-Path $buildConfigDir 'snapscan-system-check.exe'),
    (Join-Path $buildConfigDir 'snapscan-diag.exe'),
    (Join-Path $buildConfigDir 'snapscan-wia-test.exe'),
    (Join-Path $twainStage 'SnapScanTWAIN32.ds'),
    (Join-Path $twainStage 'SnapScanTWAIN64.ds'),
    (Join-Path $twainStage 'snapscan-twain-test32.exe'),
    (Join-Path $twainStage 'snapscan-twain-test64.exe'),
    (Join-Path $driverPkg 'SnapScanWIA.inf'),
    (Join-Path $driverPkg 'SnapScanWIA.dll'),
    (Join-Path $driverPkg 'SnapScanWIA.cat'),
    (Join-Path $RepoRoot 'LICENSE'),
    (Join-Path $RepoRoot 'THIRD_PARTY_NOTICES.md'),
    (Join-Path $RepoRoot 'README.md'),
    (Join-Path $RepoRoot 'CHANGELOG.md')
)
foreach ($item in $required) { Require-File -Path $item -Description 'Release-Eingabe' }
foreach ($doc in @('licenses.md', 'qa_test_matrix.md', 'driver_installation.md', 'driver_rollback.md', 'twain_installation.md')) {
    Require-File -Path (Join-Path $RepoRoot "docs\$doc") -Description 'Dokumentation'
}
foreach ($relDoc in @('INSTALLATION_DE.md', 'INSTALLATION_EN.md', 'KNOWN_ISSUES.md', 'RELEASE_NOTES.md', 'TEST_REPORT.md')) {
    Require-File -Path (Join-Path $releaseDir $relDoc) -Description 'Release-Dokumentation'
}

$nameSetup = "SnapScan-Windows-$Version-Setup-UNSIGNED.exe"
$namePortable = "SnapScan-Windows-$Version-Portable.zip"
$nameWia = "SnapScan-Windows-$Version-WIA-UNSIGNED.zip"
$nameTwain32 = "SnapScan-Windows-$Version-TWAIN-x86.zip"
$nameTwain64 = "SnapScan-Windows-$Version-TWAIN-x64.zip"

$tempBase = Join-Path ([System.IO.Path]::GetTempPath()) ("snapscan-release-" + [guid]::NewGuid().ToString('N'))
$payload = Join-Path $tempBase 'payload'
$portable = Join-Path $tempBase 'portable'
$wiaStage = Join-Path $tempBase 'wia'
$twain32Stage = Join-Path $tempBase 'twain32'
$twain64Stage = Join-Path $tempBase 'twain64'
New-Item -ItemType Directory -Force -Path $tempBase, $payload, $portable, $wiaStage, $twain32Stage, $twain64Stage | Out-Null

Add-Type -AssemblyName System.IO.Compression.FileSystem

try {
    # --- Gemeinsame Nutzlast -------------------------------------------------
    $subdirs = @('scripts', 'driver', 'driver\package', 'output\twain\Release', 'tools', 'docs', 'release')
    foreach ($sub in $subdirs) {
        New-Item -ItemType Directory -Force -Path (Join-Path $payload $sub) | Out-Null
    }
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $RepoRoot 'scripts') -Filter '*.ps1' -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "scripts\$($file.Name)") -Force
    }
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $RepoRoot 'driver') -File)) {
        if ($file.Extension -in @('.ps1', '.md', '.inx')) {
            Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "driver\$($file.Name)") -Force
        }
    }
    foreach ($file in (Get-ChildItem -LiteralPath $driverPkg -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "driver\package\$($file.Name)") -Force
    }
    foreach ($name in @('SnapScanTWAIN32.ds', 'SnapScanTWAIN64.ds', 'snapscan-twain-test32.exe', 'snapscan-twain-test64.exe')) {
        Copy-Item -LiteralPath (Join-Path $twainStage $name) -Destination (Join-Path $payload "output\twain\Release\$name") -Force
    }
    foreach ($name in @('snapscan-system-check.exe', 'snapscan-diag.exe', 'snapscan-wia-test.exe')) {
        Copy-Item -LiteralPath (Join-Path $buildConfigDir $name) -Destination (Join-Path $payload "tools\$name") -Force
    }
    Copy-Item -LiteralPath (Join-Path $twainStage 'snapscan-twain-test32.exe') -Destination (Join-Path $payload 'tools\snapscan-twain-test32.exe') -Force
    Copy-Item -LiteralPath (Join-Path $twainStage 'snapscan-twain-test64.exe') -Destination (Join-Path $payload 'tools\snapscan-twain-test64.exe') -Force
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $RepoRoot 'docs') -Filter '*.md' -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "docs\$($file.Name)") -Force
    }
    foreach ($file in (Get-ChildItem -LiteralPath $releaseDir -Filter '*.md' -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "release\$($file.Name)") -Force
    }
    foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'CHANGELOG.md')) {
        Copy-Item -LiteralPath (Join-Path $RepoRoot $name) -Destination (Join-Path $payload $name) -Force
    }
    Ensure-NoFirmware -Directory $payload

    # --- Nutzlast-ZIP fuer Setup und Portable --------------------------------
    $payloadZip = Join-Path $tempBase 'payload.zip'
    [System.IO.Compression.ZipFile]::CreateFromDirectory($payload, $payloadZip, [System.IO.Compression.CompressionLevel]::Optimal, $false)
    if (-not (Test-Path -LiteralPath $payloadZip)) { throw 'Nutzlast-ZIP wurde nicht erstellt.' }

    # --- Setup-EXE + angehaengte ZIP-Nutzlast --------------------------------
    $setupOut = Join-Path $releaseDir $nameSetup
    Copy-Item -LiteralPath (Join-Path $buildConfigDir 'snapscan-setup.exe') -Destination $setupOut -Force
    $zipBytes = [System.IO.File]::ReadAllBytes($payloadZip)
    $stream = [System.IO.File]::Open($setupOut, [System.IO.FileMode]::Append, [System.IO.FileAccess]::Write)
    try {
        $stream.Write($zipBytes, 0, $zipBytes.Length)
        $sizeBytes = [System.BitConverter]::GetBytes([uint64]$zipBytes.Length)
        $stream.Write($sizeBytes, 0, $sizeBytes.Length)
        $magic = [System.Text.Encoding]::ASCII.GetBytes('SNPZIP01')
        $stream.Write($magic, 0, $magic.Length)
    } finally {
        $stream.Close()
    }
    Write-Host "Setup-Paket: $setupOut ($((Get-Item $setupOut).Length) Byte, Nutzlast $($zipBytes.Length) Byte)"

    # --- Portable-ZIP --------------------------------------------------------
    Copy-Item -Path (Join-Path $payload '*') -Destination $portable -Recurse -Force
    Copy-Item -LiteralPath $setupOut -Destination (Join-Path $portable $nameSetup) -Force
    $portableOut = Join-Path $releaseDir $namePortable
    if (Test-Path -LiteralPath $portableOut) { Remove-Item -LiteralPath $portableOut -Force }
    [System.IO.Compression.ZipFile]::CreateFromDirectory($portable, $portableOut, [System.IO.Compression.CompressionLevel]::Optimal, $false)

    # --- WIA-UNSIGNED-ZIP ----------------------------------------------------
    New-Item -ItemType Directory -Force -Path (Join-Path $wiaStage 'driver\package'), (Join-Path $wiaStage 'docs') | Out-Null
    foreach ($file in (Get-ChildItem -LiteralPath $driverPkg -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $wiaStage "driver\package\$($file.Name)") -Force
    }
    foreach ($name in @('install-driver.ps1', 'uninstall-driver.ps1', 'restore-driver.ps1', 'validate-driver.ps1', 'README.md')) {
        $src = Join-Path $RepoRoot "driver\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $wiaStage "driver\$name") -Force
        }
    }
    foreach ($name in @('driver_installation.md', 'driver_rollback.md', 'driver_signing.md', 'licenses.md')) {
        $src = Join-Path $RepoRoot "docs\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $wiaStage "docs\$name") -Force
        }
    }
    foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md')) {
        Copy-Item -LiteralPath (Join-Path $RepoRoot $name) -Destination (Join-Path $wiaStage $name) -Force
    }
    $wiaOut = Join-Path $releaseDir $nameWia
    if (Test-Path -LiteralPath $wiaOut) { Remove-Item -LiteralPath $wiaOut -Force }
    [System.IO.Compression.ZipFile]::CreateFromDirectory($wiaStage, $wiaOut, [System.IO.Compression.CompressionLevel]::Optimal, $false)

    # --- TWAIN-ZIPs (je Architektur) -----------------------------------------
    foreach ($bits in @(32, 64)) {
        $stage = if ($bits -eq 32) { $twain32Stage } else { $twain64Stage }
        $out = if ($bits -eq 32) { Join-Path $releaseDir $nameTwain32 } else { Join-Path $releaseDir $nameTwain64 }
        New-Item -ItemType Directory -Force -Path (Join-Path $stage 'docs') | Out-Null
        $dsName = "SnapScanTWAIN$bits.ds"
        Copy-Item -LiteralPath (Join-Path $twainStage $dsName) -Destination (Join-Path $stage $dsName) -Force
        $testName = "snapscan-twain-test$bits.exe"
        Copy-Item -LiteralPath (Join-Path $twainStage $testName) -Destination (Join-Path $stage $testName) -Force
        foreach ($name in @('twain_installation.md', 'twain_application_tests.md', 'licenses.md')) {
            $src = Join-Path $RepoRoot "docs\$name"
            if (Test-Path -LiteralPath $src) {
                Copy-Item -LiteralPath $src -Destination (Join-Path $stage "docs\$name") -Force
            }
        }
        foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md')) {
            Copy-Item -LiteralPath (Join-Path $RepoRoot $name) -Destination (Join-Path $stage $name) -Force
        }
        Ensure-NoFirmware -Directory $stage
        if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Force }
        [System.IO.Compression.ZipFile]::CreateFromDirectory($stage, $out, [System.IO.Compression.CompressionLevel]::Optimal, $false)
    }

    # --- Setup-Nutzlast pruefen (echtes Entpacken der angehaengten ZIP) ------
    $validateReport = Join-Path $tempBase 'validate-report.txt'
    $stdout = Join-Path $tempBase 'validate-out.txt'
    $stderr = Join-Path $tempBase 'validate-err.txt'
    $proc = Start-Process -FilePath $setupOut -ArgumentList @('--validate-payload', '--report', $validateReport) -Wait -PassThru -NoNewWindow -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    if ($proc.ExitCode -ne 0) {
        $text = ''
        if (Test-Path -LiteralPath $validateReport) { $text = Get-Content -LiteralPath $validateReport -Raw -Encoding UTF8 -ErrorAction SilentlyContinue }
        throw "Setup-Nutzlastpruefung fehlgeschlagen (Exit $($proc.ExitCode)): $text"
    }
    $validationText = Get-Content -LiteralPath $validateReport -Raw -Encoding UTF8
    if ($validationText -notmatch 'Ergebnis: OK') {
        throw "Setup-Nutzlastpruefung ohne Ergebnis OK: $validationText"
    }
    Write-Host 'Setup-Nutzlastpruefung: OK (angehaengte ZIP erfolgreich entpackt und validiert).'

    # --- Pruefsummen (keine digitale Signatur) -------------------------------
    $artifactNames = @($nameSetup, $namePortable, $nameWia, $nameTwain32, $nameTwain64)
    $sums = New-Object System.Collections.ArrayList
    foreach ($name in $artifactNames) {
        $path = Join-Path $releaseDir $name
        if (-not (Test-Path -LiteralPath $path)) { throw "Artefakt fehlt: $path" }
        $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant()
        [void]$sums.Add("$hash  $name")
        Write-Host "SHA-256 $name = $hash ($((Get-Item $path).Length) Byte)"
    }
    $sumsPath = Join-Path $releaseDir 'SHA256SUMS.txt'
    [System.IO.File]::WriteAllLines($sumsPath, [string[]]$sums, (New-Object System.Text.UTF8Encoding($false)))
    Write-Host "Pruefsummen: $sumsPath (keine Signatur; Hashwerte nur zur Integritaetskontrolle)."
    Write-Host "Release-Pakete fertig in: $releaseDir"
} finally {
    if (Test-Path -LiteralPath $tempBase) {
        Remove-Item -LiteralPath $tempBase -Recurse -Force -ErrorAction SilentlyContinue
    }
}
exit 0
