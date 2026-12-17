# Rauchtest fuer snapscan-system-check.exe (nur lesend).
param(
    [Parameter(Mandatory = $true)]
    [string]$Tool
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $Tool)) {
    throw "Tool nicht gefunden: $Tool"
}

$versionOut = & $Tool --version 2>&1 | Out-String
if ($LASTEXITCODE -ne 0 -or $versionOut -notmatch '0\.1\.0-alpha\.1') {
    throw "Versionspruefung fehlgeschlagen (Exit $LASTEXITCODE): $versionOut"
}

$helpOut = & $Tool --help 2>&1 | Out-String
if ($LASTEXITCODE -ne 0 -or $helpOut -notmatch 'system-check') {
    throw "Hilfepruefung fehlgeschlagen (Exit $LASTEXITCODE): $helpOut"
}

$report = Join-Path $env:TEMP ("snapscan-system-check-test-" + [guid]::NewGuid().ToString('N') + '.txt')
try {
    $runOut = & $Tool --report $report 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0) {
        throw "System-Check Exit $LASTEXITCODE : $runOut"
    }
    if (-not (Test-Path -LiteralPath $report)) {
        throw "Bericht wurde nicht geschrieben: $report"
    }
    $text = Get-Content -Raw -Encoding UTF8 -LiteralPath $report
    foreach ($needle in @('System-Check', 'System und Rechte', 'Scanner und USB-Treiberbindung', 'TWAIN', 'Firmware', 'Laufzeitbibliotheken', 'Bekannte Einschraenkungen')) {
        if ($text -notmatch [regex]::Escape($needle)) {
            throw "Bericht enthaelt Abschnitt nicht: $needle"
        }
    }
} finally {
    if (Test-Path -LiteralPath $report) {
        Remove-Item -LiteralPath $report -Force
    }
}

Write-Host "snapscan-system-check Rauchtest OK (--version, --help, --report)."
exit 0
