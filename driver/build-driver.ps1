<#
.SYNOPSIS
  Stellt das SnapScan-Windows-Treiberpaket (Staging) zusammen.
.DESCRIPTION
  Kopiert die gebaute SnapScanWIA.dll und die INF in driver\package\
  und erzeugt (falls die SDK-Tools vorhanden sind) einen CAT-Katalog
  per makecat.exe. Das Paket ist danach UNSIGNIERT, sofern kein
  Zertifikat explizit angegeben wird. Dieses Skript erstellt niemals
  selbst Zertifikate und aendert keine Systemeinstellungen.
  Vorher die Bibliothek bauen (siehe README.md).
.EXAMPLE
  powershell -File driver\build-driver.ps1 -Configuration Release
.EXAMPLE
  # Testsignierung (nur Testmodus): PFX liegt AUSSERHALB des Repos.
  powershell -File driver\build-driver.ps1 -Configuration Release `
      -CertificatePath C:\Temp\SnapScanTest.pfx -CertificatePassword <pw>
#>
[CmdletBinding()]
param(
    [ValidateSet('Debug', 'Release')]
    [string]$Configuration = 'Release',
    [string]$CertificatePath = '',
    [string]$CertificatePassword = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$staging = Join-Path $PSScriptRoot 'package'
$dllSource = Join-Path $repoRoot "build\$Configuration\$Configuration\SnapScanWIA.dll"
$inxSource = Join-Path $PSScriptRoot 'SnapScanWIA.inx'

if (-not (Test-Path -LiteralPath $dllSource)) {
    throw "SnapScanWIA.dll nicht gefunden: $dllSource`tBitte zuerst bauen (README.md)."
}
if (-not (Test-Path -LiteralPath $inxSource)) {
    throw "INF-Vorlage nicht gefunden: $inxSource"
}

New-Item -ItemType Directory -Force -Path $staging | Out-Null
Copy-Item -LiteralPath $dllSource -Destination (Join-Path $staging 'SnapScanWIA.dll') -Force
Copy-Item -LiteralPath $inxSource -Destination (Join-Path $staging 'SnapScanWIA.inf') -Force
Write-Host "Staging: $staging"
Write-Host "  SnapScanWIA.dll ($(Get-Item (Join-Path $staging 'SnapScanWIA.dll') | Select-Object -ExpandProperty Length) Byte, $Configuration)"
Write-Host "  SnapScanWIA.inf"

function Find-SdkTool([string]$Name) {
    $roots = @(
        (Join-Path ${env:ProgramFiles(x86)} 'Windows Kits\10\bin'),
        (Join-Path $env:ProgramFiles 'Windows Kits\10\bin')
    )
    foreach ($root in $roots) {
        if (Test-Path -LiteralPath $root) {
            $hit = Get-ChildItem -LiteralPath $root -Recurse -Filter $Name -ErrorAction SilentlyContinue |
                Where-Object { $_.DirectoryName -match 'x64$' } |
                Sort-Object FullName -Descending |
                Select-Object -First 1
            if ($hit) { return $hit.FullName }
        }
    }
    return $null
}

$makecat = Find-SdkTool 'makecat.exe'
$signtool = Find-SdkTool 'signtool.exe'
$catPath = Join-Path $staging 'SnapScanWIA.cat'
$cdfPath = Join-Path $staging 'SnapScanWIA.cdf'
$dllStaged = Join-Path $staging 'SnapScanWIA.dll'

function Invoke-SignTool([string]$File) {
    $signArgs = @('sign', '/fd', 'SHA256', '/f', $CertificatePath)
    if ($CertificatePassword) { $signArgs += @('/p', $CertificatePassword) }
    $signArgs += @($File)
    & $signtool @signArgs
    if ($LASTEXITCODE -ne 0) { throw "signtool fehlgeschlagen fuer $File (Exit $LASTEXITCODE)" }
}

# Reihenfolge ist wesentlich: erst DLL signieren (Hash aendert sich),
# dann Katalog ueber die signierte DLL + INF erzeugen, dann CAT signieren.
if ($CertificatePath) {
    if (-not $signtool) { throw "signtool.exe nicht gefunden, Signierung nicht moeglich." }
    if (-not (Test-Path -LiteralPath $CertificatePath)) { throw "Zertifikat nicht gefunden: $CertificatePath" }
    Invoke-SignTool $dllStaged
    Write-Host "DLL mit angegebenem Zertifikat signiert (vor der Katalogerstellung)."
}

if ($makecat) {
    $cdfLines = @(
        '[CatalogHeader]',
        'Name=SnapScanWIA.cat',
        'PublicVersion=0x0000001',
        'EncodingType=0x00010001',
        'CATATTR1=0x10010001:OSAttr:2:6.0',
        '[CatalogFiles]',
        '<hash>File1=SnapScanWIA.dll',
        '<hash>File2=SnapScanWIA.inf'
    )
    $cdfLines | Set-Content -Encoding ASCII -LiteralPath $cdfPath
    Push-Location $staging
    try {
        & $makecat -v 'SnapScanWIA.cdf'
        if ($LASTEXITCODE -ne 0) { throw "makecat.exe fehlgeschlagen (Exit $LASTEXITCODE)" }
    } finally {
        Pop-Location
    }
    if ($CertificatePath) {
        Invoke-SignTool $catPath
        Write-Host "CAT-Katalog erstellt und signiert: $catPath"
    } else {
        Write-Host "CAT-Katalog erstellt: $catPath (UNSIGNIERT)"
    }
} else {
    Write-Warning "makecat.exe nicht gefunden - kein CAT erstellt. Das Paket bleibt unvollstaendig/uninstallierbar."
}

if ($CertificatePath) {
    Write-Host "Paket mit angegebenem Zertifikat signiert. ACHTUNG: Ein selbstsigniertes"
    Write-Host "Testzertifikat wird nur im Testmodus mit installiertem Vertrauen"
    Write-Host "(TrustedPublisher) akzeptiert. Siehe docs/driver_signing.md."
} else {
    Write-Host ""
    Write-Host "ZUSTAND: UNSIGNIERT. Auf Windows 11 x64 wird die Installation"
    Write-Host "ohne gueltige (WHQL-)Signatur abgelehnt. Das ist beabsichtigt:"
    Write-Host "keine Umgehung (Testmodus/Secure Boot/Integritaet) wird hier angeboten."
}
Write-Host "Naechster Schritt: driver\validate-driver.ps1"
