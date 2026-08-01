param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$IsccPath = 'C:\Program Files (x86)\Inno Setup 6\ISCC.exe'
)

$ErrorActionPreference = 'Stop'

if (!(Test-Path $IsccPath)) {
    throw "Inno Setup compiler not found: $IsccPath"
}

$scriptPath = Join-Path $Root 'Installer\SoraSleepMaster.iss'
if (!(Test-Path $scriptPath)) {
    throw "Installer script not found: $scriptPath"
}

$required = @(
    (Join-Path $Root 'build-vs-msbuild\SoraSleepMasterStandalone_artefacts\Release\SoraSleep Master Standalone.exe'),
    (Join-Path $Root 'build-vs-msbuild\SoraSleepMaster_artefacts\Release\VST3\SoraSleep Master.vst3'),
    (Join-Path $Root 'Assets\Brand\sorasleep-master.ico'),
    (Join-Path $Root 'README_RELEASE.txt'),
    (Join-Path $Root 'RELEASE_NOTES_v1.0.0.txt'),
    (Join-Path $Root 'LICENSE.txt')
)

foreach ($path in $required) {
    if (!(Test-Path $path)) {
        throw "Required installer input missing: $path"
    }
}

& $IsccPath "/DMyRoot=$Root" $scriptPath
if ($LASTEXITCODE -ne 0) {
    throw "Inno Setup failed with exit code $LASTEXITCODE"
}

$installer = Join-Path $Root 'dist\installer\SoraSleepMaster-Setup-1.0.0-win64.exe'
if (!(Test-Path $installer)) {
    throw "Installer was not created: $installer"
}

Write-Output "Installer: $installer"
