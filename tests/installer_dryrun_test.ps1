# Automatisierter Trockenlauf-Test fuer Installer-Skripte (Etappe 9b).
# Baut eine temporaere Nutzlast aus dem Repository/den Build-Artefakten und
# prueft DryRun, Zustimmungsschranken, Firmwarepruefung, Deinstallation (DryRun),
# Update (DryRun), Diagnose, Status und Recovery-Vorschau. Aendert keine
# Systemdateien, Treiber, Registrierung oder Dienste.
param(
    [Parameter(Mandatory = $true)][string]$RepoRoot,
    [Parameter(Mandatory = $true)][string]$BuildConfigDir
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$script:Failures = 0
function Assert-True {
    param([bool]$Condition, [string]$Message)
    if ($Condition) {
        Write-Host "[PASS] $Message"
    } else {
        Write-Host "[FAIL] $Message"
        $script:Failures++
    }
}
function Assert-Eq {
    param($Actual, $Expected, [string]$Message)
    if ($Actual -eq $Expected) {
        Write-Host "[PASS] $Message"
    } else {
        Write-Host "[FAIL] $Message (erwartet: $Expected, tatsaechlich: $Actual)"
        $script:Failures++
    }
}
function Read-Result {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return @() }
    return @(Get-Content -LiteralPath $Path -Encoding UTF8)
}
function Has-Line {
    param([string[]]$Lines, [string]$Pattern)
    foreach ($line in $Lines) {
        if ($line -match $Pattern) { return $true }
    }
    return $false
}

$tempBase = Join-Path ([System.IO.Path]::GetTempPath()) ("snapscan-installer-test-" + [guid]::NewGuid().ToString('N'))
$payload = Join-Path $tempBase 'payload'
$programData = Join-Path $tempBase 'programdata'
$installDir = Join-Path $tempBase 'installdir'
New-Item -ItemType Directory -Force -Path $payload, $programData, $installDir | Out-Null

try {
    foreach ($sub in @('scripts', 'driver', 'driver\package', 'output\twain\Release', 'tools', 'docs', 'release')) {
        New-Item -ItemType Directory -Force -Path (Join-Path $payload $sub) | Out-Null
    }
    foreach ($name in @('install-snapscan.ps1', 'uninstall-snapscan.ps1', 'update-snapscan.ps1', 'diagnose-snapscan.ps1', 'status-snapscan.ps1', 'recover-driver.ps1', 'snapscan-common.ps1')) {
        Copy-Item -LiteralPath (Join-Path $RepoRoot "scripts\$name") -Destination (Join-Path $payload "scripts\$name") -Force
    }
    foreach ($name in @('restore-driver.ps1', 'uninstall-driver.ps1', 'install-driver.ps1')) {
        $src = Join-Path $RepoRoot "driver\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $payload "driver\$name") -Force
        }
    }
    foreach ($name in @('SnapScanWIA.inf', 'SnapScanWIA.dll', 'SnapScanWIA.cat', 'SnapScanWIA.cdf')) {
        $src = Join-Path $RepoRoot "driver\package\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $payload "driver\package\$name") -Force
        } else {
            [IO.File]::WriteAllText((Join-Path $payload "driver\package\$name"), "test-placeholder")
        }
    }
    foreach ($name in @('SnapScanTWAIN32.ds', 'SnapScanTWAIN64.ds')) {
        $src = Join-Path $RepoRoot "output\twain\Release\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $payload "output\twain\Release\$name") -Force
        } else {
            [IO.File]::WriteAllText((Join-Path $payload "output\twain\Release\$name"), "test-placeholder")
        }
    }
    foreach ($name in @('snapscan-system-check.exe', 'snapscan-diag.exe', 'snapscan-wia-test.exe')) {
        $src = Join-Path $BuildConfigDir $name
        if (-not (Test-Path -LiteralPath $src)) { throw "Build-Artefakt fehlt: $src" }
        Copy-Item -LiteralPath $src -Destination (Join-Path $payload "tools\$name") -Force
    }
    foreach ($name in @('snapscan-twain-test32.exe', 'snapscan-twain-test64.exe')) {
        $src = Join-Path $RepoRoot "output\twain\Release\$name"
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $payload "tools\$name") -Force
        } else {
            [IO.File]::WriteAllText((Join-Path $payload "tools\$name"), "test-placeholder")
        }
    }
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $RepoRoot 'docs') -Filter '*.md' -File)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "docs\$($file.Name)") -Force
    }
    foreach ($file in (Get-ChildItem -LiteralPath (Join-Path $RepoRoot 'release') -Filter '*.md' -File -ErrorAction SilentlyContinue)) {
        Copy-Item -LiteralPath $file.FullName -Destination (Join-Path $payload "release\$($file.Name)") -Force
    }
    foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'CHANGELOG.md')) {
        $src = Join-Path $RepoRoot $name
        if (Test-Path -LiteralPath $src) {
            Copy-Item -LiteralPath $src -Destination (Join-Path $payload $name) -Force
        }
    }

    $installScript = Join-Path $payload 'scripts\install-snapscan.ps1'
    $uninstallScript = Join-Path $payload 'scripts\uninstall-snapscan.ps1'
    $updateScript = Join-Path $payload 'scripts\update-snapscan.ps1'
    $diagnoseScript = Join-Path $payload 'scripts\diagnose-snapscan.ps1'
    $statusScript = Join-Path $payload 'scripts\status-snapscan.ps1'
    $recoverScript = Join-Path $payload 'scripts\recover-driver.ps1'
    $log = Join-Path $tempBase 'test.log'
    $result = Join-Path $tempBase 'test.result.txt'

    # 1) DryRun erfolgreich (ohne Firmwarequelle)
    Remove-Item -LiteralPath $result -Force -ErrorAction SilentlyContinue
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -InstallWia -InstallTwain32 -InstallTwain64 -InstallDiagTools -InstallDocs -InstallFirmwareManagement | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 0 'Install DryRun Exit 0'
    Assert-True (Has-Line $lines '^OVERALL\|OK\|') 'Install DryRun OVERALL OK'
    Assert-True (Has-Line $lines '^COMPONENT\|TWAIN32\|SKIP\|') 'Install DryRun TWAIN32 SKIP'
    Assert-True (Has-Line $lines '^COMPONENT\|FIRMWARE\|SKIP\|') 'Install DryRun FIRMWARE SKIP'
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $programData 'Packages'))) 'DryRun erstellt keine Packages'
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $programData 'Firmware'))) 'DryRun erstellt keine Firmware'
    Assert-True (-not (Test-Path -LiteralPath (Join-Path $programData 'Config'))) 'DryRun erstellt keine Config'

    # 2) DryRun USB ohne Zustimmung -> FAIL
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -InstallWia -BindUsbDriver | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 1 'Install DryRun USB ohne Zustimmung Exit 1'
    Assert-True (Has-Line $lines '^OVERALL\|FAIL\|') 'Install DryRun USB ohne Zustimmung OVERALL FAIL'
    Assert-True (Has-Line $lines '^COMPONENT\|USB\|FAIL\|') 'Install DryRun USB ohne Zustimmung USB FAIL'

    # 3) DryRun USB mit Zustimmung -> OK/SKIP
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -InstallWia -BindUsbDriver -ConfirmUsbBinding | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 0 'Install DryRun USB mit Zustimmung Exit 0'
    Assert-True (Has-Line $lines '^COMPONENT\|USB\|SKIP\|') 'Install DryRun USB mit Zustimmung USB SKIP'

    # 4) Firmwarepruefung: ungueltige Datei -> FAIL
    $badFwDir = Join-Path $tempBase 'badfw'
    New-Item -ItemType Directory -Force -Path $badFwDir | Out-Null
    $badFw = Join-Path $badFwDir 'esfw41.bin'
    [IO.File]::WriteAllBytes($badFw, (New-Object byte[] 64000))
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -FirmwareOnly -FirmwareSource $badFw | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 1 'Install DryRun ungueltige Firmware Exit 1'
    Assert-True (Has-Line $lines '^COMPONENT\|FIRMWARE\|FAIL\|.*SHA-256') 'Install DryRun ungueltige Firmware SHA-Fehler'

    $realFw = Join-Path $RepoRoot 'firmware\esfw41.bin'
    if (Test-Path -LiteralPath $realFw) {
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
            -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
            -FirmwareOnly -FirmwareSource $realFw | Out-Null
        $code = $LASTEXITCODE
        $lines = Read-Result $result
        Assert-Eq $code 0 'Install DryRun gueltige Firmware Exit 0'
        Assert-True (Has-Line $lines '^COMPONENT\|FIRMWARE\|SKIP\|.*gueltige esfw41\.bin') 'Install DryRun gueltige Firmware SKIP'
    }

    # 5) Keine Komponente -> Exit 2 FAIL
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 2 'Install DryRun ohne Komponente Exit 2'
    Assert-True (Has-Line $lines '^OVERALL\|FAIL\|') 'Install DryRun ohne Komponente OVERALL FAIL'

    # 6) Echte Installation ohne -ConfirmInstall -> Exit 2 FAIL (keine Aenderung)
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installScript -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -InstallDiagTools | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 2 'Install ohne ConfirmInstall Exit 2'
    Assert-True (Has-Line $lines '^OVERALL\|FAIL\|') 'Install ohne ConfirmInstall OVERALL FAIL'

    # 7) Fehlende Quelldatei -> Komponente FAIL (DryRun)
    $payloadMissing = Join-Path $tempBase 'payload-missing'
    Copy-Item -LiteralPath $payload -Destination $payloadMissing -Recurse -Force
    Remove-Item -LiteralPath (Join-Path $payloadMissing 'output\twain\Release\SnapScanTWAIN64.ds') -Force
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File (Join-Path $payloadMissing 'scripts\install-snapscan.ps1') -DryRun `
        -PayloadRoot $payloadMissing -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -InstallTwain64 | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 1 'Install DryRun fehlende Quelldatei Exit 1'
    Assert-True (Has-Line $lines '^COMPONENT\|TWAIN64\|FAIL\|') 'Install DryRun fehlende Quelldatei TWAIN64 FAIL'

    # 8) Deinstallation DryRun (Daten behalten)
    New-Item -ItemType File -Force -Path (Join-Path $installDir 'fremde-datei.txt') | Out-Null
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $uninstallScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -RemoveWia -RestoreDriver -RemoveTwain32 -RemoveTwain64 -RemoveTools -RemoveDocs -NonInteractive -KeepFirmware -KeepConfiguration -KeepDiagnosticLogs -KeepCalibrationData | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 0 'Uninstall DryRun Exit 0'
    Assert-True (Has-Line $lines '^OVERALL\|OK\|') 'Uninstall DryRun OVERALL OK'
    Assert-True (Has-Line $lines '^COMPONENT\|TWAIN32\|SKIP\|') 'Uninstall DryRun TWAIN32 SKIP'
    Assert-True (Has-Line $lines '^COMPONENT\|WIA\|SKIP\|') 'Uninstall DryRun WIA SKIP'
    Assert-True (Test-Path -LiteralPath (Join-Path $installDir 'fremde-datei.txt')) 'Uninstall DryRun laesst fremde Datei unberuehrt'

    # 9) Deinstallation ohne ConfirmUninstall -> Exit 2
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $uninstallScript -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -RemoveTools -NonInteractive | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 2 'Uninstall ohne ConfirmUninstall Exit 2'
    Assert-True (Has-Line $lines '^OVERALL\|FAIL\|') 'Uninstall ohne ConfirmUninstall OVERALL FAIL'

    # 10) Update DryRun explizit Werkzeuge/Doku
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $updateScript -DryRun -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -LogPath $log -ResultPath $result `
        -UseExplicitComponents -InstallDiagTools -InstallDocs | Out-Null
    $code = $LASTEXITCODE
    $lines = Read-Result $result
    Assert-Eq $code 0 'Update DryRun Exit 0'
    Assert-True (Has-Line $lines '^OVERALL\|OK\|') 'Update DryRun OVERALL OK'
    Assert-True (Has-Line $lines '^COMPONENT\|DIAG_TOOLS\|SKIP\|') 'Update DryRun DIAG_TOOLS SKIP'
    Assert-True (Has-Line $lines '^COMPONENT\|DOCS\|SKIP\|') 'Update DryRun DOCS SKIP'

    # 11) Diagnose (nur lesend, Bericht in Temp)
    $diagReport = Join-Path $tempBase 'diag-report.txt'
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $diagnoseScript -PayloadRoot $payload `
        -ProgramDataRoot $programData -InstallDir $installDir -ReportPath $diagReport | Out-Null
    $code = $LASTEXITCODE
    Assert-Eq $code 0 'Diagnose Exit 0'
    Assert-True (Test-Path -LiteralPath $diagReport) 'Diagnose schreibt Bericht'
    if (Test-Path -LiteralPath $diagReport) {
        $diagText = Get-Content -LiteralPath $diagReport -Raw -Encoding UTF8
        Assert-True ($diagText -match '== Scanner und USB-Treiberbindung ==') 'Diagnosebericht enthaelt Scanner-Abschnitt'
        Assert-True ($diagText -match '== TWAIN ==') 'Diagnosebericht enthaelt TWAIN-Abschnitt'
    }

    # 12) Status (nur lesend)
    $statusOut = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $statusScript `
        -ProgramDataRoot $programData -InstallDir $installDir 2>&1 | Out-String
    $code = $LASTEXITCODE
    Assert-Eq $code 0 'Status Exit 0'
    Assert-True ($statusOut -match 'SnapScan-Windows Status') 'Status gibt Kopfzeile aus'
    Assert-True ($statusOut -match 'TWAIN 32') 'Status prueft TWAIN 32'

    # 13) Recovery-Vorschau (DryRun, keine Aenderung)
    $recOut = & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $recoverScript -DryRun `
        -PayloadRoot $payload -ProgramDataRoot $programData 2>&1 | Out-String
    $recCode = $LASTEXITCODE
    Assert-True ($recCode -eq 0 -or $recCode -eq 1) 'Recover DryRun Exit 0 oder 1 (je nach Hamrick-INF)'
    Assert-True ($recOut -match 'DryRun') 'Recover DryRun zeigt Vorschau'
    Assert-True ($recOut -match 'Hamrick') 'Recover DryRun nennt Hamrick-INF'
} finally {
    if (Test-Path -LiteralPath $tempBase) {
        Remove-Item -LiteralPath $tempBase -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if ($script:Failures -gt 0) {
    Write-Host "Installations-Trockenlauf-Test: $($script:Failures) Fehler."
    exit 1
}
Write-Host 'Installations-Trockenlauf-Test OK.'
exit 0
