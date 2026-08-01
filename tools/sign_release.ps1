param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$PfxPath = $env:SORASLEEP_SIGNING_PFX,
    [string]$PfxPassword = $env:SORASLEEP_SIGNING_PASSWORD,
    [string]$CertificateSubject = $env:SORASLEEP_SIGNING_SUBJECT,
    [string]$TimestampUrl = 'http://timestamp.digicert.com'
)

$ErrorActionPreference = 'Stop'

function Find-SignTool {
    $cmd = Get-Command signtool -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }

    $kits = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin' -Filter signtool.exe -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.FullName -match '\\x64\\signtool.exe$' } |
        Sort-Object FullName -Descending |
        Select-Object -First 1
    if ($kits) { return $kits.FullName }

    throw 'signtool.exe was not found. Install Windows SDK or add signtool to PATH.'
}

$signTool = Find-SignTool
$targets = @(
    (Join-Path $Root 'build-vs-msbuild\SoraSleepMasterStandalone_artefacts\Release\SoraSleep Master Standalone.exe'),
    (Join-Path $Root 'dist\installer\SoraSleepMaster-Setup-1.0.0-win64.exe')
)

foreach ($target in $targets) {
    if (!(Test-Path $target)) {
        throw "Signing target missing: $target"
    }
}

if ($PfxPath) {
    if (!(Test-Path $PfxPath)) {
        throw "PFX certificate not found: $PfxPath"
    }

    foreach ($target in $targets) {
        & $signTool sign /fd SHA256 /tr $TimestampUrl /td SHA256 /f $PfxPath /p $PfxPassword $target
        if ($LASTEXITCODE -ne 0) { throw "signtool failed for $target" }
    }
}
elseif ($CertificateSubject) {
    foreach ($target in $targets) {
        & $signTool sign /fd SHA256 /tr $TimestampUrl /td SHA256 /n $CertificateSubject $target
        if ($LASTEXITCODE -ne 0) { throw "signtool failed for $target" }
    }
}
else {
    throw 'No signing certificate configured. Set SORASLEEP_SIGNING_PFX + SORASLEEP_SIGNING_PASSWORD, or SORASLEEP_SIGNING_SUBJECT.'
}

foreach ($target in $targets) {
    & $signTool verify /pa /v $target
    if ($LASTEXITCODE -ne 0) { throw "signature verification failed for $target" }
}

Write-Output 'Release binaries signed and verified.'
