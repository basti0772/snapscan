# Gemeinsame Hilfsfunktionen fuer die SnapScan-Windows-Installations- und
# Wartungsskripte (Etappe 9b). Reine PowerShell-5.1-kompatible Funktionen;
# keine Aenderung von Sicherheitseinstellungen, keine Zertifikate.
# Datei absichtlich ASCII (Umlaute als ue/ae/oe), Ausgaben UTF-8.

Set-StrictMode -Version Latest

function Get-SnapPayloadRootDefault {
    param([string]$Explicit)
    if (-not [string]::IsNullOrWhiteSpace($Explicit)) {
        return (Resolve-Path -LiteralPath $Explicit).Path
    }
    return (Split-Path -Parent $PSScriptRoot)
}

function Test-SnapAdmin {
    $identity = [Security.Principal.WindowsIdentity]::GetCurrent()
    $principal = New-Object Security.Principal.WindowsPrincipal($identity)
    return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

function Get-SnapProgramDataRoot {
    $pd = $env:ProgramData
    if ([string]::IsNullOrWhiteSpace($pd)) { $pd = 'C:\ProgramData' }
    return (Join-Path $pd 'SnapScan-Windows')
}

function Get-SnapSystemRoot {
    $win = $env:SystemRoot
    if ([string]::IsNullOrWhiteSpace($win)) { $win = 'C:\Windows' }
    return $win
}

function Get-SnapSha256 {
    param([Parameter(Mandatory = $true)][string]$Path)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $stream = [IO.File]::OpenRead($Path)
        try { return [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '').ToLowerInvariant() }
        finally { $stream.Dispose() }
    } finally { $sha.Dispose() }
}

function Get-SnapScannerBinding {
    $result = [ordered]@{
        Found          = $false
        InstanceId     = ''
        FriendlyName   = ''
        DriverProvider = ''
        DriverInfPath  = ''
        DriverVersion  = ''
        Service        = ''
        Status         = ''
    }
    try {
        $device = Get-PnpDevice -InstanceId 'USB\VID_04B8&PID_0121\*' -ErrorAction SilentlyContinue |
            Select-Object -First 1
    } catch {
        $device = $null
    }
    if (-not $device) {
        return [pscustomobject]$result
    }
    $result.Found = $true
    $result.InstanceId = [string]$device.InstanceId
    $result.FriendlyName = [string]$device.FriendlyName
    $result.Status = [string]$device.Status
    try {
        $props = Get-PnpDeviceProperty -InstanceId $device.InstanceId -KeyName `
            DEVPKEY_Device_DriverInfPath, DEVPKEY_Device_DriverProvider, `
            DEVPKEY_Device_DriverVersion, DEVPKEY_Device_Service -ErrorAction SilentlyContinue
        foreach ($prop in $props) {
            switch ([string]$prop.KeyName) {
                'DEVPKEY_Device_DriverInfPath' { $result.DriverInfPath = [string]$prop.Data }
                'DEVPKEY_Device_DriverProvider' { $result.DriverProvider = [string]$prop.Data }
                'DEVPKEY_Device_DriverVersion' { $result.DriverVersion = [string]$prop.Data }
                'DEVPKEY_Device_Service' { $result.Service = [string]$prop.Data }
            }
        }
    } catch {
        # Teilinformationen genuegen; keine Aenderung.
    }
    return [pscustomobject]$result
}

function Test-SnapSnapScanBinding {
    param($Binding)
    if (-not $Binding -or -not $Binding.Found) { return $false }
    if ($Binding.DriverProvider -eq 'SnapScan-Windows') { return $true }
    if ($Binding.Service -eq 'SnapScanWIA' -or $Binding.Service -eq 'SnapScanWIA64') { return $true }
    return $false
}

function Find-SnapHamrickInf {
    $infDir = Join-Path (Get-SnapSystemRoot) 'INF'
    foreach ($inf in (Get-ChildItem -LiteralPath $infDir -Filter 'oem*.inf' -ErrorAction SilentlyContinue)) {
        $content = Get-Content -LiteralPath $inf.FullName -Raw -ErrorAction SilentlyContinue
        if ($null -eq $content) { continue }
        if ($content -match 'VID_04B8&PID_0121' -and $content -match 'Hamrick') {
            return $inf.FullName
        }
    }
    return $null
}

function Get-SnapSnapScanOemInfs {
    $names = @()
    $infDir = Join-Path (Get-SnapSystemRoot) 'INF'
    foreach ($inf in (Get-ChildItem -LiteralPath $infDir -Filter 'oem*.inf' -ErrorAction SilentlyContinue)) {
        $content = Get-Content -LiteralPath $inf.FullName -Raw -ErrorAction SilentlyContinue
        if ($null -eq $content) { continue }
        if ($content -match 'VID_04B8&PID_0121' -and $content -match 'SnapScan-Windows') {
            $names += $inf.Name
        }
    }
    return @($names | Sort-Object -Unique)
}

function Initialize-SnapResult {
    param(
        [string]$Title,
        [string]$LogPath,
        [string]$ResultPath
    )
    $script:SnapTitle = $Title
    $script:SnapLogLines = New-Object System.Collections.ArrayList
    $script:SnapResultLines = New-Object System.Collections.ArrayList
    $script:SnapLogPath = $LogPath
    $script:SnapResultPath = $ResultPath
    if (-not [string]::IsNullOrWhiteSpace($LogPath)) {
        $dir = Split-Path -Parent $LogPath
        if (-not [string]::IsNullOrWhiteSpace($dir)) {
            New-Item -ItemType Directory -Force -Path $dir | Out-Null
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($ResultPath)) {
        $dir = Split-Path -Parent $ResultPath
        if (-not [string]::IsNullOrWhiteSpace($dir)) {
            New-Item -ItemType Directory -Force -Path $dir | Out-Null
        }
    }
    Write-SnapLog "=== $Title ==="
}

function Write-SnapLog {
    param([string]$Message)
    if ($null -eq $script:SnapLogLines) {
        $script:SnapLogLines = New-Object System.Collections.ArrayList
    }
    $stamp = Get-Date -Format 'yyyy-MM-dd HH:mm:ss'
    foreach ($line in ($Message -split "`r?`n")) {
        [void]$script:SnapLogLines.Add("$stamp $line")
    }
    Write-Host $Message
}

function ConvertTo-SnapResultField {
    param([string]$Text)
    if ($null -eq $Text) { return '' }
    $clean = $Text -replace "`r?`n", ' '
    $clean = $clean -replace '\|', '/'
    return $clean.Trim()
}

function Add-SnapComponent {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [Parameter(Mandatory = $true)][string]$Status,
        [string]$Detail = ''
    )
    if ($null -eq $script:SnapResultLines) {
        $script:SnapResultLines = New-Object System.Collections.ArrayList
    }
    $safeName = ConvertTo-SnapResultField $Name
    $safeStatus = (ConvertTo-SnapResultField $Status).ToUpperInvariant()
    $safeDetail = ConvertTo-SnapResultField $Detail
    [void]$script:SnapResultLines.Add("COMPONENT|$safeName|$safeStatus|$safeDetail")
    Write-SnapLog "[$safeStatus] $safeName : $safeDetail"
}

function Save-SnapResult {
    param(
        [Parameter(Mandatory = $true)][string]$OverallStatus,
        [string]$OverallDetail = '',
        [string]$LogPath,
        [string]$ResultPath
    )
    if ([string]::IsNullOrWhiteSpace($LogPath)) { $LogPath = $script:SnapLogPath }
    if ([string]::IsNullOrWhiteSpace($ResultPath)) { $ResultPath = $script:SnapResultPath }
    $safeStatus = (ConvertTo-SnapResultField $OverallStatus).ToUpperInvariant()
    $safeDetail = ConvertTo-SnapResultField $OverallDetail
    $overallLine = "OVERALL|$safeStatus|$safeDetail"
    Write-SnapLog "GESAMT: $overallLine"
    if (-not [string]::IsNullOrWhiteSpace($ResultPath)) {
        $lines = @($overallLine)
        if ($script:SnapResultLines) {
            $lines += @($script:SnapResultLines)
        }
        try {
            $dir = Split-Path -Parent $ResultPath
            if (-not [string]::IsNullOrWhiteSpace($dir)) {
                New-Item -ItemType Directory -Force -Path $dir | Out-Null
            }
            Set-Content -LiteralPath $ResultPath -Encoding UTF8 -Value $lines
        } catch {
            Write-Warning "Ergebnisdatei konnte nicht geschrieben werden: $ResultPath ($($_.Exception.Message))"
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($LogPath)) {
        try {
            $dir = Split-Path -Parent $LogPath
            if (-not [string]::IsNullOrWhiteSpace($dir)) {
                New-Item -ItemType Directory -Force -Path $dir | Out-Null
            }
            Set-Content -LiteralPath $LogPath -Encoding UTF8 -Value @($script:SnapLogLines)
        } catch {
            Write-Warning "Protokolldatei konnte nicht geschrieben werden: $LogPath ($($_.Exception.Message))"
        }
    }
}

function Copy-SnapFileWithBackup {
    param(
        [Parameter(Mandatory = $true)][string]$Source,
        [Parameter(Mandatory = $true)][string]$Destination,
        [Parameter(Mandatory = $true)][string]$Stamp,
        [switch]$DryRun
    )
    $dir = Split-Path -Parent $Destination
    if ($DryRun) {
        Write-SnapLog "DryRun: wuerde kopieren: $Source -> $Destination"
        return
    }
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    if (Test-Path -LiteralPath $Destination) {
        $backup = "$Destination.bak-$Stamp"
        Copy-Item -LiteralPath $Destination -Destination $backup -Force
        Write-SnapLog "Gesichert: $backup"
    }
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
    $srcHash = Get-SnapSha256 $Source
    if (Test-Path -LiteralPath $Destination) {
        $dstHash = Get-SnapSha256 $Destination
        if ($srcHash -ne $dstHash) {
            throw "Kopierpruefung fehlgeschlagen (SHA-256 unterschiedlich): $Destination"
        }
    }
}

function Add-SnapInstalledFile {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [string]$Component = ''
    )
    if ($null -eq $script:SnapInstalledFiles) {
        $script:SnapInstalledFiles = New-Object System.Collections.ArrayList
    }
    [void]$script:SnapInstalledFiles.Add("$Component|$Path")
}

function Save-SnapInstalledManifest {
    param([Parameter(Mandatory = $true)][string]$ManifestPath)
    $dir = Split-Path -Parent $ManifestPath
    New-Item -ItemType Directory -Force -Path $dir | Out-Null
    $lines = @()
    if ($script:SnapInstalledFiles) { $lines = @($script:SnapInstalledFiles) }
    Set-Content -LiteralPath $ManifestPath -Encoding UTF8 -Value $lines
}

function Get-SnapInstallInfo {
    param([string]$ProgramDataRoot)
    if ([string]::IsNullOrWhiteSpace($ProgramDataRoot)) {
        $ProgramDataRoot = Get-SnapProgramDataRoot
    }
    $infoPath = Join-Path $ProgramDataRoot 'Config\install-info.txt'
    $info = [ordered]@{
        Installed     = $false
        Version       = ''
        InstallDir    = ''
        LastInstall   = ''
        InfoPath      = $infoPath
        ManifestPath  = (Join-Path $ProgramDataRoot 'Config\installed-files.txt')
    }
    if (Test-Path -LiteralPath $infoPath) {
        $info.Installed = $true
        foreach ($line in (Get-Content -LiteralPath $infoPath -Encoding UTF8 -ErrorAction SilentlyContinue)) {
            if ($line -match '^Version=(.*)$') { $info.Version = $Matches[1].Trim() }
            if ($line -match '^InstallDir=(.*)$') { $info.InstallDir = $Matches[1].Trim() }
            if ($line -match '^Zeitpunkt=(.*)$') { $info.LastInstall = $Matches[1].Trim() }
        }
    }
    return [pscustomobject]$info
}

function Write-SnapTextFileUtf8 {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [Parameter(Mandatory = $true)][string[]]$Lines
    )
    $dir = Split-Path -Parent $Path
    if (-not [string]::IsNullOrWhiteSpace($dir)) {
        New-Item -ItemType Directory -Force -Path $dir | Out-Null
    }
    Set-Content -LiteralPath $Path -Encoding UTF8 -Value $Lines
}
