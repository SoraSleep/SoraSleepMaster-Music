param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
)

$ErrorActionPreference = 'Stop'

$items = @(
    @{ Name = 'Standalone EXE'; Path = 'build-vs-msbuild\SoraSleepMasterStandalone_artefacts\Release\SoraSleep Master Standalone.exe' },
    @{ Name = 'VST3 Bundle'; Path = 'build-vs-msbuild\SoraSleepMaster_artefacts\Release\VST3\SoraSleep Master.vst3' },
    @{ Name = 'Portable ZIP'; Path = 'dist\SoraSleepMaster-1.0.0-win64.zip' },
    @{ Name = 'Installer EXE'; Path = 'dist\installer\SoraSleepMaster-Setup-1.0.0-win64.exe' },
    @{ Name = 'Landing Page'; Path = 'Landing\index.html' },
    @{ Name = 'Help Page'; Path = 'Docs\help.html' },
    @{ Name = 'User Manual'; Path = 'Docs\UserManual.md' },
    @{ Name = 'App Icon'; Path = 'Assets\Brand\sorasleep-master.ico' }
)

$results = foreach ($item in $items) {
    $path = Join-Path $Root $item.Path
    [pscustomobject]@{
        Item = $item.Name
        Exists = Test-Path $path
        Path = $path
        Length = if (Test-Path $path -PathType Leaf) { (Get-Item $path).Length } else { $null }
    }
}

$results | Format-Table -AutoSize

$missing = $results | Where-Object { -not $_.Exists }
if ($missing) {
    throw 'Release verification failed: missing required artifacts.'
}

$signedTargets = @(
    (Join-Path $Root 'build-vs-msbuild\SoraSleepMasterStandalone_artefacts\Release\SoraSleep Master Standalone.exe'),
    (Join-Path $Root 'dist\installer\SoraSleepMaster-Setup-1.0.0-win64.exe')
)

foreach ($target in $signedTargets) {
    $signature = Get-AuthenticodeSignature $target
    [pscustomobject]@{
        Target = Split-Path $target -Leaf
        SignatureStatus = $signature.Status
        Signer = if ($signature.SignerCertificate) { $signature.SignerCertificate.Subject } else { '' }
    } | Format-Table -AutoSize
}

Write-Output 'Release artifact verification complete.'
