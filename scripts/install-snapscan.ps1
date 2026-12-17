<#
.SYNOPSIS
  Master-Installationsskript fuer SnapScan-Windows 0.1.0-alpha.1 (Etappe 9b).
.DESCRIPTION
  Installiert ausgewaehlte Komponenten aus einer Nutzlast (Repo-Wurzel oder
  entpacktes Portable-Paket): WIA-Paket, optionale USB-Treiberintegration
  (nur mit -ConfirmUsbBinding), TWAIN 32/64, Diagnosewerkzeuge, Dokumentation
  und Firmwareverwaltung (Kopie einer lokal beschafften esfw41.bin).
  Aendert KEINE Sicherheits-/Signatur-/Testmodus-Einstellungen, erstellt
  keine Zertifikate und entfernt keine fremden Treiber (Hamrick/VueScan).
  Ergebnis wird als COMPONENT|.../OVERALL|...-Datei geschrieben; ein
  fehlgeschlagenes unsigniertes WIA-Paket wird als FAIL (kein Erfolg)
  gemeldet. -DryRun prueft nur und veraendert nichts.
.EXAMPLE
  powershell -File scripts\install-snapscan.ps1 -DryRun -InstallTwain32 -InstallTwain64
#>
[CmdletBinding()]
param(
    [switch]$ConfirmInstall,
    [switch]$DryRun,
    [string]$PayloadRoot,
    [string]$InstallDir,
    [string]$ProgramDataRoot,
    [switch]$FirmwareOnly,
    [string]$FirmwareSource,
    [switch]$InstallWia,
    [switch]$BindUsbDriver,
    [switch]$ConfirmUsbBinding,
    [switch]$InstallTwain32,
    [switch]$InstallTwain64,
    [switch]$InstallDiagTools,
    [switch]$InstallDocs,
    [switch]$InstallFirmwareManagement,
    [string]$LogPath,
    [string]$ResultPath
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

. (Join-Path $PSScriptRoot 'snapscan-common.ps1')

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
if ([string]::IsNullOrWhiteSpace($ProgramDataRoot)) {
    $ProgramDataRoot = Get-SnapProgramDataRoot
}
if ([string]::IsNullOrWhiteSpace($InstallDir)) {
    $installBase = $env:ProgramFiles
    if ([string]::IsNullOrWhiteSpace($installBase)) { $installBase = 'C:\Program Files' }
    $InstallDir = Join-Path $installBase 'SnapScan-Windows'
}
if ([string]::IsNullOrWhiteSpace($LogPath)) {
    if ($DryRun) {
        $LogPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-install-dryrun-$stamp.log"
    } else {
        $LogPath = Join-Path $ProgramDataRoot "Logs\install-$stamp.log"
    }
}
if ([string]::IsNullOrWhiteSpace($ResultPath)) {
    if ($DryRun) {
        $ResultPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-install-dryrun-$stamp.result.txt"
    } else {
        $ResultPath = Join-Path $ProgramDataRoot "Logs\install-$stamp.result.txt"
    }
}

Initialize-SnapResult -Title "SnapScan-Windows Installation 0.1.0-alpha.1" -LogPath $LogPath -ResultPath $ResultPath
$script:SnapInstalledFiles = New-Object System.Collections.ArrayList
$expectedFirmwareSha = @('983e09f142b51836b6accc42200596093a770f68aead14dbb82fd34e76119b01', 'fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9')

if ($DryRun) {
    Write-SnapLog "Modus: DryRun (nur Pruefung, keine Aenderungen, keine Administratorrechte noetig)."
} else {
    if (-not $ConfirmInstall) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Explizite Bestaetigung -ConfirmInstall erforderlich.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: -ConfirmInstall fehlt.'
        exit 2
    }
    if (-not (Test-SnapAdmin)) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Administratorrechte erforderlich (UAC). Es wurde nichts geaendert.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: keine Administratorrechte.'
        exit 2
    }
}

try {
    $payload = Get-SnapPayloadRootDefault -Explicit $PayloadRoot
} catch {
    Add-SnapComponent 'SYSTEM' 'FAIL' "Nutzlastverzeichnis nicht gefunden: $PayloadRoot"
    Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Nutzlast fehlt.'
    exit 1
}
Write-SnapLog "Nutzlast: $payload"
Write-SnapLog "Installationsverzeichnis: $InstallDir"
Write-SnapLog "ProgramData: $ProgramDataRoot"
if ($DryRun) { Write-SnapLog "DryRun-Protokoll: $LogPath" }

$previousInstall = Get-SnapInstallInfo -ProgramDataRoot $ProgramDataRoot
if ($previousInstall.Installed) {
    Write-SnapLog "Vorherige Installation erkannt: Version=$($previousInstall.Version) InstallDir=$($previousInstall.InstallDir) Zeitpunkt=$($previousInstall.LastInstall)"
} else {
    Write-SnapLog "Keine vorherige SnapScan-Windows-Installation in $ProgramDataRoot erkannt."
}

if ($FirmwareOnly) {
    $InstallWia = $false
    $BindUsbDriver = $false
    $InstallTwain32 = $false
    $InstallTwain64 = $false
    $InstallDiagTools = $false
    $InstallDocs = $false
    $InstallFirmwareManagement = $true
}

$selectedWia = [bool]$InstallWia
$selectedUsb = [bool]$BindUsbDriver
$selectedTw32 = [bool]$InstallTwain32
$selectedTw64 = [bool]$InstallTwain64
$selectedTools = [bool]$InstallDiagTools
$selectedDocs = [bool]$InstallDocs
$selectedFirmware = [bool]$InstallFirmwareManagement
if (-not ($selectedWia -or $selectedUsb -or $selectedTw32 -or $selectedTw64 -or $selectedTools -or $selectedDocs -or $selectedFirmware)) {
    Add-SnapComponent 'SYSTEM' 'FAIL' 'Keine Komponente ausgewaehlt.'
    Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Keine Komponente ausgewaehlt.'
    exit 2
}

if ($selectedUsb -and -not $selectedWia) {
    Add-SnapComponent 'USB' 'FAIL' 'USB-Treiberintegration erfordert das WIA-Treiberpaket.'
    Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'USB-Integration ohne WIA-Paket nicht moeglich.'
    exit 2
}

$hasFail = $false
$hasWarn = $false
$hasRealOk = $false

function Add-ResultComponent {
    param([string]$Name, [string]$Status, [string]$Detail)
    Add-SnapComponent $Name $Status $Detail
    if ($Status -eq 'FAIL') { $script:hasFail = $true }
    elseif ($Status -eq 'WARN') { $script:hasWarn = $true }
    elseif ($Status -eq 'OK') { $script:hasRealOk = $true }
    if ($script:DryRun -and $Status -eq 'SKIP') { $script:hasRealOk = $true }
}

function Test-PayloadFile {
    param([string]$RelativePath)
    $path = Join-Path $payload $RelativePath
    return (Test-Path -LiteralPath $path -PathType Leaf)
}

function Install-SnapTwain {
    param([int]$Bits)
    $file = "SnapScanTWAIN$Bits.ds"
    $src = Join-Path $payload "output\twain\Release\$file"
    $win = Get-SnapSystemRoot
    $folder = if ($Bits -eq 32) { 'twain_32\SnapScan' } else { 'twain_64\SnapScan' }
    $destDir = Join-Path $win $folder
    $dest = Join-Path $destDir $file
    $name = "TWAIN$Bits"
    if (-not (Test-Path -LiteralPath $src -PathType Leaf)) {
        Add-ResultComponent $name 'FAIL' "Quelldatei fehlt in Nutzlast: output\twain\Release\$file"
        return
    }
    if ($DryRun) {
        Add-ResultComponent $name 'SKIP' "DryRun: wuerde $file nach $dest kopieren (vorhandene Datei vorher als .bak sichern)."
        return
    }
    try {
        Copy-SnapFileWithBackup -Source $src -Destination $dest -Stamp $stamp
        $hash = Get-SnapSha256 $dest
        Add-SnapInstalledFile -Path $dest -Component $name
        Add-ResultComponent $name 'OK' "Installiert nach $dest (SHA-256 $hash)."
    } catch {
        Add-ResultComponent $name 'FAIL' "Installation fehlgeschlagen: $($_.Exception.Message)"
    }
}

function Install-SnapFirmware {
    $fwDir = Join-Path $ProgramDataRoot 'Firmware'
    $target = Join-Path $fwDir 'esfw41.bin'
    if ([string]::IsNullOrWhiteSpace($FirmwareSource)) {
        if ($FirmwareOnly) {
            Add-ResultComponent 'FIRMWARE' 'FAIL' 'FirmwareOnly erfordert -FirmwareSource mit gueltiger esfw41.bin.'
            return
        }
        if ($DryRun) {
            Add-ResultComponent 'FIRMWARE' 'SKIP' "DryRun: wuerde Firmwareordner $fwDir anlegen; keine esfw41.bin ausgewaehlt (Warnung bei Installation)."
        } else {
            try {
                New-Item -ItemType Directory -Force -Path $fwDir | Out-Null
                Add-ResultComponent 'FIRMWARE' 'WARN' "Firmwareordner eingerichtet: $fwDir. Keine esfw41.bin ausgewaehlt - Scannen kann ohne Firmware fehlschlagen."
            } catch {
                Add-ResultComponent 'FIRMWARE' 'FAIL' "Firmwareordner konnte nicht angelegt werden: $($_.Exception.Message)"
            }
        }
        return
    }
    if (-not (Test-Path -LiteralPath $FirmwareSource -PathType Leaf)) {
        Add-ResultComponent 'FIRMWARE' 'FAIL' "Firmwaredatei nicht gefunden: $FirmwareSource"
        return
    }
    $leaf = Split-Path -Leaf $FirmwareSource
    if ($leaf -ine 'esfw41.bin') {
        Add-ResultComponent 'FIRMWARE' 'FAIL' "Falscher Dateiname '$leaf' (erwartet esfw41.bin fuer Epson Perfection 2480 Photo)."
        return
    }
    $length = (Get-Item -LiteralPath $FirmwareSource).Length
    if ($length -ne 64000) {
        Add-ResultComponent 'FIRMWARE' 'FAIL' "Falsche Dateigroesse $length Byte (erwartet 64000 Byte)."
        return
    }
    $srcHash = Get-SnapSha256 $FirmwareSource
    if ($expectedFirmwareSha -notcontains $srcHash) {
        Add-ResultComponent 'FIRMWARE' 'FAIL' "SHA-256 passt nicht zur Referenz fuer esfw41.bin (Modell Epson Perfection 2480 Photo)."
        return
    }
    if ($DryRun) {
        Add-ResultComponent 'FIRMWARE' 'SKIP' "DryRun: gueltige esfw41.bin (64000 Byte, SHA-256 OK) wuerde nach $target kopiert."
        return
    }
    try {
        New-Item -ItemType Directory -Force -Path $fwDir | Out-Null
        if ([IO.Path]::GetFullPath($FirmwareSource) -ine [IO.Path]::GetFullPath($target)) {
            Copy-Item -LiteralPath $FirmwareSource -Destination $target -Force
        }
        $dstHash = Get-SnapSha256 $target
        if ($dstHash -ne $srcHash) {
            Add-ResultComponent 'FIRMWARE' 'FAIL' 'Kopierpruefung der Firmware fehlgeschlagen (SHA-256 unterschiedlich).'
            return
        }
        Add-SnapInstalledFile -Path $target -Component 'FIRMWARE'
        Add-ResultComponent 'FIRMWARE' 'OK' "Gueltige Firmware nach $target kopiert (64000 Byte, SHA-256 OK)."
    } catch {
        Add-ResultComponent 'FIRMWARE' 'FAIL' "Firmware konnte nicht kopiert werden: $($_.Exception.Message)"
    }
}

function Backup-BindingAndPrepareRecovery {
    param($Binding, [string]$HamrickInf, [string[]]$SnapOems)
    $backupRoot = Join-Path $ProgramDataRoot 'Backup'
    $backupDir = Join-Path $backupRoot "driver-binding-$stamp"
    New-Item -ItemType Directory -Force -Path $backupDir | Out-Null
    $lines = @(
        'SnapScan-Windows Bindungsprotokoll vor moeglicher Aenderung',
        "Zeitpunkt=$((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))",
        'HWID=USB\VID_04B8&PID_0121',
        "Geraeteinstanz=$($Binding.InstanceId)",
        "Geraetename=$($Binding.FriendlyName)",
        "Status=$($Binding.Status)",
        "BisherigerAnbieter=$($Binding.DriverProvider)",
        "BisherigeINF=$($Binding.DriverInfPath)",
        "BisherigeVersion=$($Binding.DriverVersion)",
        "Dienst=$($Binding.Service)",
        "HamrickINF=$HamrickInf",
        "SnapScanOemPakete=$($SnapOems -join ', ')",
        "Wiederherstellung=scripts\recover-driver.ps1 -ConfirmRestore oder driver\restore-driver.ps1 -ConfirmRestore",
        "Sicherungsordner=$backupDir"
    )
    Write-SnapTextFileUtf8 -Path (Join-Path $backupDir 'binding-info.txt') -Lines $lines
    if (-not [string]::IsNullOrWhiteSpace($Binding.DriverInfPath)) {
        $curInf = Join-Path (Join-Path (Get-SnapSystemRoot) 'INF') $Binding.DriverInfPath
        if (Test-Path -LiteralPath $curInf -PathType Leaf) {
            try { Copy-Item -LiteralPath $curInf -Destination (Join-Path $backupDir "current-$($Binding.DriverInfPath)") -Force } catch { Write-SnapLog "WARN: Sicherung der aktuellen INF fehlgeschlagen: $($_.Exception.Message)" }
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($HamrickInf) -and (Test-Path -LiteralPath $HamrickInf -PathType Leaf)) {
        try {
            Copy-Item -LiteralPath $HamrickInf -Destination (Join-Path $backupDir 'hamrick-prev.inf') -Force
            $exportDir = Join-Path $backupDir 'exported-hamrick'
            New-Item -ItemType Directory -Force -Path $exportDir | Out-Null
            $oemName = Split-Path -Leaf $HamrickInf
            $exportOut = & pnputil.exe /export-driver $oemName $exportDir 2>&1 | Out-String
            Write-SnapLog "Paket-Sicherung Hamrick ($oemName) Exit=$LASTEXITCODE"
            if ($exportOut.Trim()) { Write-SnapLog $exportOut.Trim() }
        } catch {
            Write-SnapLog "WARN: Paket-Sicherung Hamrick fehlgeschlagen: $($_.Exception.Message)"
        }
    }
    Write-SnapLog "Bindungsprotokoll und Wiederherstellungsinformationen: $backupDir"
    return $backupDir
}

function Invoke-WiaInstall {
    $infRel = 'driver\package\SnapScanWIA.inf'
    $dllRel = 'driver\package\SnapScanWIA.dll'
    $catRel = 'driver\package\SnapScanWIA.cat'
    $missing = @()
    foreach ($rel in @($infRel, $dllRel, $catRel)) {
        if (-not (Test-PayloadFile $rel)) { $missing += $rel }
    }
    if ($missing.Count -gt 0) {
        Add-ResultComponent 'WIA' 'FAIL' "WIA-Paket unvollstaendig in Nutzlast; fehlt: $($missing -join ', ')"
        return
    }
    $pkgDir = Join-Path $ProgramDataRoot 'Packages\WIA'
    if ($DryRun) {
        Add-ResultComponent 'WIA' 'SKIP' "DryRun: WIA-Paket (unsigniert) wuerde nach $pkgDir kopiert."
        if ($selectedUsb) {
            if (-not $ConfirmUsbBinding) {
                Add-ResultComponent 'USB' 'FAIL' 'DryRun: -BindUsbDriver ohne -ConfirmUsbBinding (Zustimmung fehlt).'
            } else {
                Add-ResultComponent 'USB' 'SKIP' "DryRun: wuerde Bindung USB\VID_04B8&PID_0121 nur nach Sicherung/Protokoll auf das unsignierte WIA-Paket umstellen; Ablehnung durch Windows 11 erwartet und wird als FAIL gemeldet."
            }
        }
        return
    }
    try {
        New-Item -ItemType Directory -Force -Path $pkgDir | Out-Null
        foreach ($rel in @($infRel, $dllRel, $catRel)) {
            $src = Join-Path $payload $rel
            $dst = Join-Path $pkgDir (Split-Path -Leaf $rel)
            Copy-Item -LiteralPath $src -Destination $dst -Force
            Add-SnapInstalledFile -Path $dst -Component 'WIA'
        }
        $cdfRel = 'driver\package\SnapScanWIA.cdf'
        if (Test-PayloadFile $cdfRel) {
            $dstCdf = Join-Path $pkgDir 'SnapScanWIA.cdf'
            Copy-Item -LiteralPath (Join-Path $payload $cdfRel) -Destination $dstCdf -Force
            Add-SnapInstalledFile -Path $dstCdf -Component 'WIA'
        }
    } catch {
        Add-ResultComponent 'WIA' 'FAIL' "WIA-Paket konnte nicht bereitgestellt werden: $($_.Exception.Message)"
        return
    }
    $stagedInf = Join-Path $pkgDir 'SnapScanWIA.inf'
    if (-not $selectedUsb) {
        Add-ResultComponent 'WIA' 'WARN' "WIA-Paket (unsigniert) nach $pkgDir kopiert; nicht im Treiberstore installiert, da USB-Treiberintegration nicht ausgewaehlt."
        return
    }
    if (-not $ConfirmUsbBinding) {
        Add-ResultComponent 'WIA' 'WARN' "WIA-Paket (unsigniert) nach $pkgDir kopiert; Bindung nicht veraendert (Zustimmung -ConfirmUsbBinding fehlt)."
        Add-ResultComponent 'USB' 'FAIL' 'Bindungsaenderung ohne ausdrueckliche Zustimmung (-ConfirmUsbBinding) nicht erlaubt; bestehende Bindung unveraendert.'
        return
    }
    $bindingBefore = Get-SnapScannerBinding
    $hamrickInf = Find-SnapHamrickInf
    $snapOems = @(Get-SnapSnapScanOemInfs)
    Write-SnapLog "Vor Bindungsversuch: Geraet=$($bindingBefore.InstanceId) Anbieter=$($bindingBefore.DriverProvider) INF=$($bindingBefore.DriverInfPath) Version=$($bindingBefore.DriverVersion)"
    $backupDir = $null
    try {
        $backupDir = Backup-BindingAndPrepareRecovery -Binding $bindingBefore -HamrickInf $hamrickInf -SnapOems $snapOems
    } catch {
        Add-ResultComponent 'WIA' 'FAIL' "Sicherung/Protokoll vor Bindungsaenderung fehlgeschlagen; keine Aenderung: $($_.Exception.Message)"
        Add-ResultComponent 'USB' 'FAIL' 'Bindungsaenderung wegen fehlgeschlagener Vorabsicherung nicht ausgefuehrt.'
        return
    }
    Write-SnapLog "pnputil /add-driver $stagedInf /install (unsigniertes Paket; keine Sicherheitseinstellung wird geaendert)"
    $pnputilOut = & pnputil.exe /add-driver $stagedInf /install 2>&1 | Out-String
    $pnputilExit = $LASTEXITCODE
    if ($pnputilOut.Trim()) {
        foreach ($line in ($pnputilOut -split "`r?`n")) {
            if ($line.Trim()) { Write-SnapLog "pnputil: $($line.Trim())" }
        }
    }
    $bindingAfter = Get-SnapScannerBinding
    Write-SnapLog "Nach Bindungsversuch: Anbieter=$($bindingAfter.DriverProvider) INF=$($bindingAfter.DriverInfPath) Version=$($bindingAfter.DriverVersion)"
    if ($pnputilExit -eq 0 -and (Test-SnapSnapScanBinding $bindingAfter)) {
        Add-ResultComponent 'WIA' 'OK' "WIA-Paket nach $pkgDir kopiert und per pnputil installiert/gebunden (Version $($bindingAfter.DriverVersion))."
        Add-ResultComponent 'USB' 'OK' "Bindung USB\VID_04B8&PID_0121 auf SnapScan-Windows aktualisiert (Version $($bindingAfter.DriverVersion))."
        return
    }
    $reason = 'pnputil meldet Fehler'
    if ($pnputilOut -match '0x800F024B|0xE0000247|0x800B0109|Signatur|signature|Hash|nicht signiert|unsigned') {
        $reason = 'Windows lehnt das unsignierte WIA-Paket ab (Signatur-/Hashpruefung)'
    }
    $excerpt = ($pnputilOut -replace "`r?`n", ' ').Trim()
    if ($excerpt.Length -gt 260) { $excerpt = $excerpt.Substring(0, 260) + '...' }
    Add-ResultComponent 'WIA' 'FAIL' "$reason (pnputil Exit $pnputilExit). Paket kopiert nach $pkgDir, aber nicht wirksam installiert. Sicherung: $backupDir. Meldung: $excerpt"
    if (Test-SnapSnapScanBinding $bindingAfter) {
        Add-ResultComponent 'USB' 'WARN' "Bestehende SnapScan-Bindung blieb bestehen (Version $($bindingAfter.DriverVersion)); keine Verbesserung durch Update."
    } elseif ($bindingBefore.Found) {
        Add-ResultComponent 'USB' 'FAIL' "Bindung unveraendert bei Anbieter '$($bindingBefore.DriverProvider)' (Version $($bindingBefore.DriverVersion)). Wiederherstellung vorbereitet: scripts\recover-driver.ps1 bzw. $backupDir\binding-info.txt"
    } else {
        Add-ResultComponent 'USB' 'FAIL' "Kein Geraet USB\VID_04B8&PID_0121 gebunden; pnputil Exit $pnputilExit. Protokoll: $backupDir"
    }
}

function Invoke-ToolsInstall {
    $toolNames = @('snapscan-diag.exe', 'snapscan-system-check.exe', 'snapscan-wia-test.exe', 'snapscan-twain-test32.exe', 'snapscan-twain-test64.exe')
    $missing = @()
    foreach ($name in $toolNames) {
        if (-not (Test-PayloadFile "tools\$name")) { $missing += $name }
    }
    if ($missing.Count -gt 0) {
        Add-ResultComponent 'DIAG_TOOLS' 'FAIL' "Werkzeuge fehlen in Nutzlast: $($missing -join ', ')"
        return
    }
    if ($DryRun) {
        Add-ResultComponent 'DIAG_TOOLS' 'SKIP' "DryRun: wuerde $($toolNames.Count) Werkzeuge nach $InstallDir kopieren."
        return
    }
    try {
        New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
        foreach ($name in $toolNames) {
            $src = Join-Path $payload "tools\$name"
            $dst = Join-Path $InstallDir $name
            Copy-SnapFileWithBackup -Source $src -Destination $dst -Stamp $stamp
            Add-SnapInstalledFile -Path $dst -Component 'DIAG_TOOLS'
        }
        Add-ResultComponent 'DIAG_TOOLS' 'OK' "$($toolNames.Count) Werkzeuge nach $InstallDir installiert."
    } catch {
        Add-ResultComponent 'DIAG_TOOLS' 'FAIL' "Werkzeuginstallation fehlgeschlagen (evtl. Datei in Benutzung): $($_.Exception.Message)"
    }
}

function Invoke-DocsInstall {
    $sources = New-Object System.Collections.ArrayList
    foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'CHANGELOG.md')) {
        $candidate = Join-Path $payload $name
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            [void]$sources.Add(@{ Src = $candidate; Rel = $name })
        }
    }
    $docsDir = Join-Path $payload 'docs'
    if (Test-Path -LiteralPath $docsDir -PathType Container) {
        foreach ($file in (Get-ChildItem -LiteralPath $docsDir -Filter '*.md' -File -ErrorAction SilentlyContinue)) {
            [void]$sources.Add(@{ Src = $file.FullName; Rel = Join-Path 'docs' $file.Name })
        }
    }
    $releaseDir = Join-Path $payload 'release'
    if (Test-Path -LiteralPath $releaseDir -PathType Container) {
        foreach ($name in @('INSTALLATION_DE.md', 'INSTALLATION_EN.md', 'KNOWN_ISSUES.md', 'RELEASE_NOTES.md', 'TEST_REPORT.md')) {
            $candidate = Join-Path $releaseDir $name
            if (Test-Path -LiteralPath $candidate -PathType Leaf) {
                [void]$sources.Add(@{ Src = $candidate; Rel = Join-Path 'docs' $name })
            }
        }
    }
    if ($sources.Count -eq 0) {
        Add-ResultComponent 'DOCS' 'FAIL' 'Keine Dokumentationsdateien in der Nutzlast gefunden (docs\*.md fehlt).'
        return
    }
    if ($DryRun) {
        Add-ResultComponent 'DOCS' 'SKIP' "DryRun: wuerde $($sources.Count) Dokumentationsdateien nach $InstallDir kopieren."
        return
    }
    try {
        New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
        $count = 0
        $missingLicense = -not (Test-PayloadFile 'LICENSE')
        foreach ($entry in $sources) {
            $dst = Join-Path $InstallDir $entry.Rel
            $dstDir = Split-Path -Parent $dst
            New-Item -ItemType Directory -Force -Path $dstDir | Out-Null
            Copy-Item -LiteralPath $entry.Src -Destination $dst -Force
            Add-SnapInstalledFile -Path $dst -Component 'DOCS'
            $count++
        }
        if ($missingLicense) {
            Add-ResultComponent 'DOCS' 'WARN' "$count Dokumentationsdateien nach $InstallDir kopiert; LICENSE fehlt noch in der Nutzlast (Etappe 9c)."
        } else {
            Add-ResultComponent 'DOCS' 'OK' "$count Dokumentationsdateien nach $InstallDir kopiert."
        }
    } catch {
        Add-ResultComponent 'DOCS' 'FAIL' "Dokumentationskopie fehlgeschlagen: $($_.Exception.Message)"
    }
}

function Save-InstallState {
    param([string]$Status)
    if ($DryRun) { return }
    try {
        $configDir = Join-Path $ProgramDataRoot 'Config'
        $logDir = Join-Path $ProgramDataRoot 'Logs'
        New-Item -ItemType Directory -Force -Path $configDir, $logDir | Out-Null
        $existingManifest = Join-Path $configDir 'installed-files.txt'
        $merged = New-Object System.Collections.ArrayList
        $seen = @{}
        if (Test-Path -LiteralPath $existingManifest) {
            foreach ($line in (Get-Content -LiteralPath $existingManifest -Encoding UTF8 -ErrorAction SilentlyContinue)) {
                if (-not [string]::IsNullOrWhiteSpace($line) -and -not $seen.ContainsKey($line)) {
                    [void]$merged.Add($line)
                    $seen[$line] = $true
                }
            }
        }
        if ($script:SnapInstalledFiles) {
            foreach ($line in $script:SnapInstalledFiles) {
                $key = [string]$line
                if (-not $seen.ContainsKey($key)) {
                    [void]$merged.Add($key)
                    $seen[$key] = $true
                }
            }
        }
        Set-Content -LiteralPath $existingManifest -Encoding UTF8 -Value @($merged)
        $infoLines = @(
            'Version=0.1.0-alpha.1',
            "InstallDir=$InstallDir",
            "Zeitpunkt=$((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))",
            "LetzterStatus=$Status",
            "LetztesProtokoll=$LogPath"
        )
        Write-SnapTextFileUtf8 -Path (Join-Path $configDir 'install-info.txt') -Lines $infoLines
    } catch {
        Write-SnapLog "WARN: Installationsstatus konnte nicht gespeichert werden: $($_.Exception.Message)"
    }
}

if ($selectedWia -or $selectedUsb) {
    Invoke-WiaInstall
}
if ($selectedTw32) { Install-SnapTwain -Bits 32 }
if ($selectedTw64) { Install-SnapTwain -Bits 64 }
if ($selectedTools) { Invoke-ToolsInstall }
if ($selectedDocs) { Invoke-DocsInstall }
if ($selectedFirmware) { Install-SnapFirmware }

$overallStatus = 'OK'
$overallDetail = 'Alle ausgewaehlten Komponenten erfolgreich installiert.'
$exitCode = 0
if ($hasFail) {
    $overallStatus = 'FAIL'
    $overallDetail = 'Mindestens eine ausgewaehlte Komponente ist fehlgeschlagen (kein Gesamterfolg).'
    $exitCode = 1
} elseif ($hasWarn) {
    $overallStatus = 'WARN'
    $overallDetail = 'Installation mit Warnungen abgeschlossen; Details je Komponente.'
} elseif ($DryRun) {
    $overallDetail = 'DryRun abgeschlossen: Pruefung ohne Aenderungen.'
}
if (-not $DryRun) {
    Save-InstallState -Status $overallStatus
}
Save-SnapResult -OverallStatus $overallStatus -OverallDetail $overallDetail
exit $exitCode
