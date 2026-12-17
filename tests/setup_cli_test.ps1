# Rauchtest fuer snapscan-setup.exe Kommandozeile (--version, --help, ungueltige Argumente).
param(
    [Parameter(Mandatory = $true)][string]$SetupExe
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

if (-not (Test-Path -LiteralPath $SetupExe)) {
    throw "Setup-EXE nicht gefunden: $SetupExe"
}

function Invoke-SetupCli {
    param([string[]]$Arguments)
    $id = [guid]::NewGuid().ToString('N')
    $outFile = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-setup-cli-$id.out.txt"
    $errFile = Join-Path ([System.IO.Path]::GetTempPath()) "snapscan-setup-cli-$id.err.txt"
    try {
        $quoted = @($Arguments | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } })
        $start = @{
            FilePath = $SetupExe
            ArgumentList = ($quoted -join ' ')
            Wait = $true
            PassThru = $true
            RedirectStandardOutput = $outFile
            RedirectStandardError = $errFile
            NoNewWindow = $true
        }
        $proc = Start-Process @start
        Start-Sleep -Milliseconds 200
        $text = ''
        if (Test-Path -LiteralPath $outFile) {
            $text = Get-Content -LiteralPath $outFile -Raw -Encoding UTF8 -ErrorAction SilentlyContinue
            if ($null -eq $text) { $text = '' }
        }
        return @{ ExitCode = $proc.ExitCode; Text = $text }
    } finally {
        foreach ($f in @($outFile, $errFile)) {
            if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force -ErrorAction SilentlyContinue }
        }
    }
}

$version = Invoke-SetupCli -Arguments @('--version')
if ($version.ExitCode -ne 0 -or $version.Text -notmatch '0\.1\.0-alpha\.1') {
    throw "Setup --version fehlgeschlagen (Exit $($version.ExitCode)): $($version.Text)"
}
$help = Invoke-SetupCli -Arguments @('--help')
if ($help.ExitCode -ne 0 -or $help.Text -notmatch 'Setup' -or $help.Text -notmatch '--validate-payload') {
    throw "Setup --help fehlgeschlagen (Exit $($help.ExitCode)): $($help.Text)"
}
$bad = Invoke-SetupCli -Arguments @('--unbekannt')
if ($bad.ExitCode -ne 2) {
    throw "Setup ungueltige Argumente: Exit $($bad.ExitCode), erwartet 2."
}
Write-Host 'snapscan-setup CLI-Rauchtest OK (--version, --help, ungueltige Argumente).'
exit 0
