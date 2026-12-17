<#
.SYNOPSIS
  Deinstalliert nur SnapScan-Windows-Komponenten (Etappe 9b).
.DESCRIPTION
  Entfernt ausgewaehlte Projektkomponenten: TWAIN32/64 (.ds), Werkzeuge,
  Dokumentation, WIA-Paket/Staging und optional Wiederherstellung der
  vorherigen Hamrick/VueScan-Bindung (nur eigene Pakete/Geraeteinstanz
  USB\VID_04B8&PID_0121). Fremde Treiber, DSM-Dateien und gespeicherte
  Scanbilder werden NIE geloescht. Firmware, Konfiguration, Diagnoseprotokolle
  und Kalibrierdaten werden nur auf ausdruecklichen Wunsch entfernt
  (-RemoveFirmware/-RemoveConfiguration/-RemoveDiagnosticLogs/
  -RemoveCalibrationData); sonst bleiben sie erhalten. -DryRun prueft nur.
  Keine Aenderung von Sicherheits-/Signatur-/Testmoduseinstellungen.
.EXAMPLE
  powershell -File scripts\uninstall-snapscan.ps1 -DryRun
#>
[CmdletBinding()]
param(
    [switch]$ConfirmUninstall,
    [switch]$DryRun,
    [switch]$NonInteractive,
    [string]$PayloadRoot,
    [string]$InstallDir,
    [string]$ProgramDataRoot,
    [switch]$RemoveWia,
    [switch]$RestoreDriver,
    [switch]$RemoveTwain32,
    [switch]$RemoveTwain64,
    [switch]$RemoveTools,
    [switch]$RemoveDocs,
    [switch]$RemoveFirmware,
    [switch]$RemoveConfiguration,
    [switch]$RemoveDiagnosticLogs,
    [switch]$RemoveCalibrationData,
    [switch]$KeepFirmware,
    [switch]$KeepConfiguration,
    [switch]$KeepDiagnosticLogs,
    [switch]$KeepCalibrationData,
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
$defaultLogInTemp = $DryRun -or ($RemoveDiagnosticLogs -and -not $KeepDiagnosticLogs)
if ([string]::IsNullOrWhiteSpace($LogPath)) {
    if ($defaultLogInTemp) {
        $LogPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-uninstall-$stamp.log"
    } else {
        $LogPath = Join-Path $ProgramDataRoot "Logs\uninstall-$stamp.log"
    }
}
if ([string]::IsNullOrWhiteSpace($ResultPath)) {
    if ($defaultLogInTemp) {
        $ResultPath = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-uninstall-$stamp.result.txt"
    } else {
        $ResultPath = Join-Path $ProgramDataRoot "Logs\uninstall-$stamp.result.txt"
    }
}

Initialize-SnapResult -Title "SnapScan-Windows Deinstallation 0.1.0-alpha.1" -LogPath $LogPath -ResultPath $ResultPath

if ($DryRun) {
    Write-SnapLog "Modus: DryRun (nur Pruefung, keine Aenderungen, keine Administratorrechte noetig)."
} else {
    if (-not $ConfirmUninstall) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Explizite Bestaetigung -ConfirmUninstall erforderlich.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: -ConfirmUninstall fehlt.'
        exit 2
    }
    if (-not (Test-SnapAdmin)) {
        Add-SnapComponent 'SYSTEM' 'FAIL' 'Administratorrechte erforderlich (UAC). Es wurde nichts geaendert.'
        Save-SnapResult -OverallStatus 'FAIL' -OverallDetail 'Abbruch: keine Administratorrechte.'
        exit 2
    }
}

$hasFail = $false
$hasWarn = $false
function Add-ResultComponent {
    param([string]$Name, [string]$Status, [string]$Detail)
    Add-SnapComponent $Name $Status $Detail
    if ($Status -eq 'FAIL') { $script:hasFail = $true }
    elseif ($Status -eq 'WARN') { $script:hasWarn = $true }
}

function Resolve-KeepData {
    param([string]$Label, [bool]$RemoveFlag, [bool]$KeepFlag)
    if ($KeepFlag) { return $true }
    if ($RemoveFlag) { return $false }
    if ($DryRun -or $NonInteractive) { return $true }
    $answer = Read-Host "$Label behalten? [J/n]"
    if ($null -eq $answer) { return $true }
    $trimmed = $answer.Trim()
    if ($trimmed -eq '' -or $trimmed -match '^(?i)(j|ja|y|yes)$') { return $true }
    return $false
}

function Remove-KnownFile {
    param([string]$Path, [string]$Component)
    if ([string]::IsNullOrWhiteSpace($Path)) { return }
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        Write-SnapLog "Nicht vorhanden: $Path"
        return
    }
    if ($DryRun) {
        Write-SnapLog "DryRun: wuerde entfernen: $Path"
        return
    }
    try {
        Remove-Item -LiteralPath $Path -Force -ErrorAction Stop
        Write-SnapLog "Entfernt: $Path"
    } catch {
        throw "Datei konnte nicht entfernt werden (evtl. in Benutzung): $Path ($($_.Exception.Message))"
    }
}

function Get-ManifestEntries {
    $entries = @()
    if (Test-Path -LiteralPath $installInfo.ManifestPath) {
        foreach ($line in (Get-Content -LiteralPath $installInfo.ManifestPath -Encoding UTF8 -ErrorAction SilentlyContinue)) {
            if ([string]::IsNullOrWhiteSpace($line)) { continue }
            $parts = $line -split '\|', 2
            if ($parts.Count -eq 2) {
                $entries += [pscustomobject]@{ Component = $parts[0]; Path = $parts[1] }
            }
        }
    }
    return @($entries)
}
$manifestEntries = @(Get-ManifestEntries)

function Remove-ManifestComponent {
    param([string]$Component, [string]$ExtraPath = '')
    $paths = @()
    foreach ($entry in $manifestEntries) {
        if ($entry.Component -eq $Component) { $paths += $entry.Path }
    }
    if (-not [string]::IsNullOrWhiteSpace($ExtraPath)) { $paths += $ExtraPath }
    $paths = @($paths | Sort-Object -Unique)
    if ($paths.Count -eq 0) {
        return 0
    }
    $removed = 0
    foreach ($p in $paths) {
        Remove-KnownFile -Path $p -Component $Component
        $removed++
    }
    return $removed
}

function Invoke-TwainUninstall {
    param([int]$Bits)
    $file = "SnapScanTWAIN$Bits.ds"
    $win = Get-SnapSystemRoot
    $folder = if ($Bits -eq 32) { 'twain_32\SnapScan' } else { 'twain_64\SnapScan' }
    $target = Join-Path (Join-Path $win $folder) $file
    $name = "TWAIN$Bits"
    try {
        $exists = Test-Path -LiteralPath $target -PathType Leaf
        if ($DryRun) {
            if ($exists) {
                Add-ResultComponent $name 'SKIP' "DryRun: wuerde nur $target entfernen (DSM/fremde .ds bleiben unberuehrt)."
            } else {
                Add-ResultComponent $name 'SKIP' "DryRun: $target nicht vorhanden - nichts zu tun."
            }
            return
        }
        if ($exists) {
            Remove-Item -LiteralPath $target -Force -ErrorAction Stop
            Write-SnapLog "Entfernt: $target"
            Add-ResultComponent $name 'OK' "$target entfernt; DSM-Dateien und fremde Datenquellen unveraendert."
        } else {
            Add-ResultComponent $name 'OK' "$target war nicht vorhanden (nichts zu tun)."
        }
    } catch {
        Add-ResultComponent $name 'FAIL' "Entfernen fehlgeschlagen (evtl. von Anwendung in Benutzung): $($_.Exception.Message)"
    }
}

function Invoke-ToolsUninstall {
    if ($DryRun) {
        $count = @($manifestEntries | Where-Object { $_.Component -eq 'DIAG_TOOLS' }).Count
        Add-ResultComponent 'DIAG_TOOLS' 'SKIP' "DryRun: wuerde $count installierte Werkzeugdateien in $InstallDir entfernen (nur eigene Dateien)."
        return
    }
    try {
        $removed = Remove-ManifestComponent -Component 'DIAG_TOOLS'
        if ($removed -eq 0) {
            $fallback = @('snapscan-diag.exe', 'snapscan-system-check.exe', 'snapscan-wia-test.exe', 'snapscan-twain-test32.exe', 'snapscan-twain-test64.exe')
            $any = $false
            foreach ($name in $fallback) {
                $p = Join-Path $InstallDir $name
                if (Test-Path -LiteralPath $p -PathType Leaf) { Remove-KnownFile -Path $p -Component 'DIAG_TOOLS'; $removed++; $any = $true }
            }
            if (-not $any) { Add-ResultComponent 'DIAG_TOOLS' 'OK' 'Keine SnapScan-Werkzeuge installiert (nichts zu tun).'; return }
        }
        Add-ResultComponent 'DIAG_TOOLS' 'OK' "$removed Werkzeugdatei(en) entfernt; fremde Dateien in $InstallDir unveraendert."
    } catch {
        Add-ResultComponent 'DIAG_TOOLS' 'FAIL' "Werkzeug-Deinstallation fehlgeschlagen: $($_.Exception.Message)"
    }
}

function Invoke-DocsUninstall {
    if ($DryRun) {
        $count = @($manifestEntries | Where-Object { $_.Component -eq 'DOCS' }).Count
        Add-ResultComponent 'DOCS' 'SKIP' "DryRun: wuerde $count Dokumentationsdateien in $InstallDir entfernen (nur eigene Dateien)."
        return
    }
    try {
        $removed = Remove-ManifestComponent -Component 'DOCS'
        if ($removed -eq 0) {
            $docsDir = Join-Path $InstallDir 'docs'
            if (Test-Path -LiteralPath $docsDir -PathType Container) {
                foreach ($file in (Get-ChildItem -LiteralPath $docsDir -Filter '*.md' -File -ErrorAction SilentlyContinue)) {
                    Remove-KnownFile -Path $file.FullName -Component 'DOCS'
                    $removed++
                }
                try { Remove-Item -LiteralPath $docsDir -Force -ErrorAction SilentlyContinue } catch { }
            }
            foreach ($name in @('LICENSE', 'THIRD_PARTY_NOTICES.md', 'README.md', 'CHANGELOG.md')) {
                $p = Join-Path $InstallDir $name
                if (Test-Path -LiteralPath $p -PathType Leaf) {
                    Remove-KnownFile -Path $p -Component 'DOCS'
                    $removed++
                }
            }
        }
        $docsSub = Join-Path $InstallDir 'docs'
        if (Test-Path -LiteralPath $docsSub -PathType Container) {
            $left = @(Get-ChildItem -LiteralPath $docsSub -Force -ErrorAction SilentlyContinue)
            if ($left.Count -eq 0) { try { Remove-Item -LiteralPath $docsSub -Force -ErrorAction SilentlyContinue } catch { } }
        }
        if ($removed -eq 0) {
            Add-ResultComponent 'DOCS' 'OK' 'Keine SnapScan-Dokumentation installiert (nichts zu tun).'
        } else {
            Add-ResultComponent 'DOCS' 'OK' "$removed Dokumentationsdatei(en) entfernt."
        }
    } catch {
        Add-ResultComponent 'DOCS' 'FAIL' "Dokumentations-Deinstallation fehlgeschlagen: $($_.Exception.Message)"
    }
}

function Invoke-WiaUninstall {
    if (-not $RemoveWia -and -not $RestoreDriver) { return }
    $binding = Get-SnapScannerBinding
    $snapOems = @(Get-SnapSnapScanOemInfs)
    $hamrickInf = Find-SnapHamrickInf
    $boundToSnap = Test-SnapSnapScanBinding $binding
    $pkgDir = Join-Path $ProgramDataRoot 'Packages\WIA'
    Write-SnapLog "WIA/Deinstallation: Bindung=$($binding.DriverProvider) INF=$($binding.DriverInfPath) Version=$($binding.DriverVersion); SnapScan-OEMs=$($snapOems -join ', '); Hamrick=$hamrickInf"
    if ($DryRun) {
        $plan = "DryRun: SnapScan-OEM-Pakete ($($snapOems -join ', ')) entfernen; Paketordner $pkgDir entfernen."
        if ($RestoreDriver -and $boundToSnap) {
            if ($hamrickInf) { $plan += " Bindung USB\VID_04B8&PID_0121 auf Hamrick wiederherstellen (device entfernen, SnapScan-Pakete loeschen, Hamrick stagen)." }
            else { $plan += ' Achtung: keine Hamrick-INF gefunden - Wiederherstellung waere nur manuell moeglich.' }
        }
        Add-ResultComponent 'WIA' 'SKIP' $plan
        if ($RestoreDriver) {
            Add-ResultComponent 'USB' 'SKIP' 'DryRun: Geraetebindung USB\VID_04B8&PID_0121 wuerde nur bei SnapScan-Bindung wiederhergestellt; fremde Bindung bleibt unveraendert.'
        }
        return
    }
    $wiaFailed = $false
    $restoreNeeded = $RestoreDriver -and $boundToSnap
    $restoreNote = ''
    if ($restoreNeeded) {
        Write-SnapLog "Schritt 1: Geraeteinstanz $($binding.InstanceId) entfernen (nur diese USB\VID_04B8&PID_0121-Instanz)."
        $removeOut = & pnputil.exe /remove-device $binding.InstanceId 2>&1 | Out-String
        $removeExit = $LASTEXITCODE
        if ($removeOut.Trim()) { Write-SnapLog $removeOut.Trim() }
        if ($removeExit -ne 0) {
            $restoreNote = "pnputil /remove-device Exit $removeExit; "
            Write-SnapLog "WARN: Entfernen der Geraeteinstanz meldete Exit $removeExit."
        }
    }
    $deleteFailed = $false
    foreach ($oem in $snapOems) {
        $mode = if ($restoreNeeded) { '/force' } else { '/uninstall' }
        Write-SnapLog "Loesche SnapScan-OEM-Paket $oem (pnputil /delete-driver $mode)."
        $delOut = & pnputil.exe /delete-driver $oem $mode 2>&1 | Out-String
        $delExit = $LASTEXITCODE
        if ($delOut.Trim()) { Write-SnapLog $delOut.Trim() }
        if ($delExit -ne 0) {
            if (-not $restoreNeeded -and $boundToSnap) {
                Write-SnapLog "WARN: /uninstall Exit $delExit; versuche /force (eigenes SnapScan-Paket)."
                $delOut = & pnputil.exe /delete-driver $oem /force 2>&1 | Out-String
                $delExit = $LASTEXITCODE
                if ($delOut.Trim()) { Write-SnapLog $delOut.Trim() }
            }
            if ($delExit -ne 0) {
                $deleteFailed = $true
                $restoreNote += "delete-driver $oem Exit $delExit; "
            }
        }
    }
    if (Test-Path -LiteralPath $pkgDir -PathType Container) {
        try {
            Remove-Item -LiteralPath $pkgDir -Recurse -Force -ErrorAction Stop
            Write-SnapLog "Entfernt: $pkgDir"
        } catch {
            Write-SnapLog "WARN: Paketordner konnte nicht entfernt werden: $($_.Exception.Message)"
            $restoreNote += "Paketordner nicht entfernt; "
        }
    }
    if ($deleteFailed) {
        $wiaFailed = $true
        Add-ResultComponent 'WIA' 'FAIL' "Mindestens ein SnapScan-OEM-Paket konnte nicht entfernt werden (evtl. in Benutzung). $restoreNote Manuell: pnputil /enum-drivers und driver\uninstall-driver.ps1."
    } else {
        $oemText = if ($snapOems.Count -gt 0) { "entfernt: $($snapOems -join ', ')" } else { 'keine SnapScan-OEM-Pakete vorhanden' }
        Add-ResultComponent 'WIA' 'OK' "SnapScan-Paketbereinigung abgeschlossen ($oemText); Paketordner bereinigt; fremde Pakete unveraendert."
    }
    if ($RestoreDriver) {
        if (-not $boundToSnap) {
            Add-ResultComponent 'USB' 'OK' 'Geraet war nicht an SnapScan-Windows gebunden; bestehende Bindung (z. B. Hamrick/VueScan) unveraendert.'
        } elseif (-not $hamrickInf) {
            Add-ResultComponent 'USB' 'WARN' "SnapScan-Bindung entfernt, aber keine Hamrick-INF gefunden. Wiederherstellung manuell/VueScan-Reparatur noetig; Protokoll/Backup unter $ProgramDataRoot\Backup."
        } else {
            Write-SnapLog "Schritt 3: Hamrick-INF wieder stagen/installieren: $hamrickInf"
            $addOut = & pnputil.exe /add-driver $hamrickInf /install 2>&1 | Out-String
            $addExit = $LASTEXITCODE
            if ($addOut.Trim()) { Write-SnapLog $addOut.Trim() }
            if ($addExit -eq 0) {
                Add-ResultComponent 'USB' 'OK' "Vorherige Hamrick/VueScan-Bindung wiederhergestellt (pnputil /add-driver /install, Exit 0). Ggf. USB ab-/anstecken."
            } else {
                Add-ResultComponent 'USB' 'WARN' "Hamrick-INF gefunden, aber pnputil /add-driver /install meldete Exit $addExit. Wiederherstellung mit scripts\recover-driver.ps1 -ConfirmRestore oder USB-Zyklus pruefen. $restoreNote"
            }
        }
    }
}

if ($RemoveWia -or $RestoreDriver) {
    Invoke-WiaUninstall
}
if ($RemoveTwain32) { Invoke-TwainUninstall -Bits 32 }
if ($RemoveTwain64) { Invoke-TwainUninstall -Bits 64 }
if ($RemoveTools) { Invoke-ToolsUninstall }
if ($RemoveDocs) { Invoke-DocsUninstall }

try {
    if (Test-Path -LiteralPath $InstallDir -PathType Container) {
        if ($DryRun) {
            Write-SnapLog "DryRun: Installationsordner $InstallDir bleibt bestehen; leere Unterordner wuerden ggf. entfernt."
        } else {
            $docsSub = Join-Path $InstallDir 'docs'
            if (Test-Path -LiteralPath $docsSub -PathType Container) {
                $left = @(Get-ChildItem -LiteralPath $docsSub -Force -ErrorAction SilentlyContinue)
                if ($left.Count -eq 0) { try { Remove-Item -LiteralPath $docsSub -Force -ErrorAction SilentlyContinue } catch { } }
            }
            $entries = @(Get-ChildItem -LiteralPath $InstallDir -Force -ErrorAction SilentlyContinue)
            if ($entries.Count -eq 0) {
                try { Remove-Item -LiteralPath $InstallDir -Force -ErrorAction SilentlyContinue; Write-SnapLog "Leerer Installationsordner entfernt: $InstallDir" } catch { }
            } else {
                Write-SnapLog "Hinweis: In $InstallDir verbleiben weitere Dateien (nicht von SnapScan oder benutzerdefiniert); nichts weiter geloescht."
            }
        }
    }
} catch {
    Write-SnapLog "WARN: Aufraeumen des Installationsordners: $($_.Exception.Message)"
}

$keepFirmware = Resolve-KeepData -Label 'Firmware (esfw41.bin)' -RemoveFlag ([bool]$RemoveFirmware) -KeepFlag ([bool]$KeepFirmware)
$keepConfig = Resolve-KeepData -Label 'Konfiguration' -RemoveFlag ([bool]$RemoveConfiguration) -KeepFlag ([bool]$KeepConfiguration)
$keepLogs = Resolve-KeepData -Label 'Diagnoseprotokolle' -RemoveFlag ([bool]$RemoveDiagnosticLogs) -KeepFlag ([bool]$KeepDiagnosticLogs)
$keepCalibration = Resolve-KeepData -Label 'Kalibrierdaten' -RemoveFlag ([bool]$RemoveCalibrationData) -KeepFlag ([bool]$KeepCalibrationData)

function Invoke-DataDecision {
    param([string]$Component, [string]$Path, [bool]$Keep, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path)) {
        Add-ResultComponent $Component 'SKIP' "$Label nicht vorhanden: $Path"
        return
    }
    if ($Keep) {
        Add-ResultComponent $Component 'SKIP' "$Label behalten: $Path"
        return
    }
    if ($DryRun) {
        Add-ResultComponent $Component 'SKIP' "DryRun: wuerde $Label entfernen: $Path"
        return
    }
    try {
        Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction Stop
        Add-ResultComponent $Component 'OK' "$Label entfernt: $Path"
    } catch {
        Add-ResultComponent $Component 'FAIL' "$Label konnte nicht entfernt werden: $($_.Exception.Message)"
    }
}

Invoke-DataDecision -Component 'FIRMWARE' -Path (Join-Path $ProgramDataRoot 'Firmware') -Keep $keepFirmware -Label 'Firmwareordner'
Invoke-DataDecision -Component 'CALIBRATION' -Path (Join-Path $ProgramDataRoot 'Calibration') -Keep $keepCalibration -Label 'Kalibrierdaten'
if ($keepLogs) {
    Invoke-DataDecision -Component 'LOGS' -Path (Join-Path $ProgramDataRoot 'Logs') -Keep $true -Label 'Diagnoseprotokolle'
} else {
    if (-not $DryRun -and (Test-Path -LiteralPath $LogPath)) {
        # Aktuelles Protokoll wird erst am Ende geschrieben; Logs-Ordner jetzt entfernen.
        try { Remove-Item -LiteralPath $LogPath -Force -ErrorAction SilentlyContinue } catch { }
    }
    Invoke-DataDecision -Component 'LOGS' -Path (Join-Path $ProgramDataRoot 'Logs') -Keep $false -Label 'Diagnoseprotokolle'
}
if ($keepConfig) {
    Invoke-DataDecision -Component 'CONFIG' -Path (Join-Path $ProgramDataRoot 'Config') -Keep $true -Label 'Konfiguration'
} else {
    Invoke-DataDecision -Component 'CONFIG' -Path (Join-Path $ProgramDataRoot 'Config') -Keep $false -Label 'Konfiguration'
}
$backupPath = Join-Path $ProgramDataRoot 'Backup'
if (Test-Path -LiteralPath $backupPath) {
    Add-ResultComponent 'BACKUP' 'SKIP' "Sicherungsdaten (Bindungsprotokoll/Paketbackup) behalten: $backupPath"
}

$overallStatus = 'OK'
$overallDetail = 'Ausgewaehlte SnapScan-Windows-Komponenten deinstalliert; fremde Dateien/Treiber und gespeicherte Scanbilder unveraendert.'
$exitCode = 0
if ($hasFail) {
    $overallStatus = 'FAIL'
    $overallDetail = 'Mindestens eine Komponente konnte nicht entfernt werden; Details siehe unten.'
    $exitCode = 1
} elseif ($hasWarn) {
    $overallStatus = 'WARN'
    $overallDetail = 'Deinstallation mit Warnungen abgeschlossen; Details je Komponente.'
}
if ($DryRun) {
    $overallDetail = 'DryRun abgeschlossen: Pruefung/Plan ohne Aenderungen.'
}
Save-SnapResult -OverallStatus $overallStatus -OverallDetail $overallDetail
exit $exitCode
