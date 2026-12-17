# Download only after the user has accepted Epson's terms in Setup or via CLI.
[CmdletBinding(DefaultParameterSetName='Online')]
param(
    [Parameter(Mandatory=$true)][string]$Destination,
    [Parameter(ParameterSetName='Online')][switch]$AcceptEpsonLicense,
    [Parameter(Mandatory=$true,ParameterSetName='Offline')][string]$Package
)
$ErrorActionPreference = 'Stop'
. "$PSScriptRoot\snapscan-common.ps1"
$target = Join-Path $Destination 'esfw41.bin'
if (Test-Path -LiteralPath $target) { throw 'Destination already exists.' }
$tmp = Join-Path $Destination ([guid]::NewGuid().ToString('N'))
[IO.Directory]::CreateDirectory($tmp) | Out-Null
try {
    $archive = Join-Path $tmp 'epson12204.exe'
    if ($PSCmdlet.ParameterSetName -eq 'Offline') {
        [IO.File]::Copy($Package, $archive)
    } else {
        if (!$AcceptEpsonLicense) { throw 'Review https://epson.com/SoftwareLicenseAgreement before passing -AcceptEpsonLicense.' }
        & "$env:SystemRoot\System32\curl.exe" --disable --fail --silent --show-error --max-time 90 --max-filesize 24000000 --output $archive https://ftp.epson.com/drivers/epson12204.exe
        if ($LASTEXITCODE) { throw 'Epson download failed.' }
    }
    if ((Get-SnapSha256 $archive) -ne '7a9c5ec866657ed04690357006bbe825e01341776805e36abae7608c311541bb') {
        throw 'Unexpected Epson package SHA-256.'
    }
    $tar = "$env:SystemRoot\System32\tar.exe"
    & $tar -xf $archive -C $tmp ModUsd.cab
    if ($LASTEXITCODE) { throw 'Missing ModUsd.cab.' }
    & $tar -xf (Join-Path $tmp 'ModUsd.cab') -C $tmp Esfw41.bin
    if ($LASTEXITCODE) { throw 'Missing Esfw41.bin.' }
    $fw = Join-Path $tmp 'Esfw41.bin'
    if ((Get-SnapSha256 $fw) -ne 'fe200d47179276e52e24a9bf826a567ea202ae800cd1dbcaaeba472e497ab5e9') {
        throw 'Unexpected firmware SHA-256.'
    }
    [IO.File]::Move($fw, $target)
} finally {
    Remove-Item -LiteralPath $tmp -Force -Recurse
}
