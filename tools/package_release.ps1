param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$Configuration = 'Release'
)

$ErrorActionPreference = 'Stop'

$version = '1.0.0'
$packageName = "SoraSleepMaster-$version-win64"
$distRoot = Join-Path $Root 'dist'
$packageDir = Join-Path $distRoot $packageName
$standaloneExe = Join-Path $Root "build-vs-msbuild\SoraSleepMasterStandalone_artefacts\$Configuration\SoraSleep Master Standalone.exe"
$vst3Dir = Join-Path $Root "build-vs-msbuild\SoraSleepMaster_artefacts\$Configuration\VST3\SoraSleep Master.vst3"
$brandDir = Join-Path $Root 'Assets\Brand'

if (!(Test-Path $standaloneExe)) {
    throw "Standalone EXE not found: $standaloneExe"
}

if (!(Test-Path $vst3Dir)) {
    throw "VST3 bundle not found: $vst3Dir"
}

if (Test-Path $packageDir) {
    Remove-Item -LiteralPath $packageDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $packageDir | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $packageDir 'VST3') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $packageDir 'Brand') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $packageDir 'Docs') | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $packageDir 'Landing') | Out-Null

Copy-Item -LiteralPath $standaloneExe -Destination $packageDir -Force
Copy-Item -LiteralPath $vst3Dir -Destination (Join-Path $packageDir 'VST3') -Recurse -Force

$brandFiles = @(
    'sorasleep-master-logo.svg',
    'sorasleep-master-icon.svg',
    'sorasleep-master-logo-1400x420.png',
    'sorasleep-master.ico',
    'favicon.ico',
    'favicon-32.png',
    'favicon-256.png'
)
foreach ($file in $brandFiles) {
    $source = Join-Path $brandDir $file
    if (Test-Path $source) {
        Copy-Item -LiteralPath $source -Destination (Join-Path $packageDir 'Brand') -Force
    }
}

Copy-Item -LiteralPath (Join-Path $Root 'Docs\UserManual.md') -Destination (Join-Path $packageDir 'Docs') -Force
Copy-Item -LiteralPath (Join-Path $Root 'Docs\help.html') -Destination (Join-Path $packageDir 'Docs') -Force
Copy-Item -LiteralPath (Join-Path $Root 'Landing\index.html') -Destination (Join-Path $packageDir 'Landing') -Force

@"
SoraSleep Master $version
========================

Included:
- SoraSleep Master Standalone.exe
- VST3\SoraSleep Master.vst3
- Brand assets: logo, app icon, favicon

Recommended export target:
- Hi-res source: Hi-Res 24 Native / -1 TP
- Strict streaming: Strict 24 Streaming / -2 TP
- CD/distributor compatibility: CD 16 Dither / -2 TP

Quick test:
1. Open SoraSleep Master Standalone.exe
2. Load a WAV/AIFF file
3. Pick a preset or use AUTO MASTER
4. Export and read the generated report next to the rendered WAV
5. For batch workflows, use AUTO BATCH and review OK/WARN/FIX summary

Notes:
- 24-bit native export preserves the source sample rate.
- 16-bit export applies TPDF dither.
- Strict/CD targets apply a -2 dBTP final render guard.
"@ | Set-Content -LiteralPath (Join-Path $packageDir 'README.txt') -Encoding UTF8

@"
SoraSleep Master $version Changelog
===================================

- Minimal neon-blue mastering UI with Source / Reference / Master compare.
- Wave grid visualization with problem markers.
- QA Dashboard with OK/WARN/FIX states.
- 71 factory presets plus user preset management.
- Auto Master, Auto Song, Auto Batch, Batch Review.
- Hi-res native export targets and export reports.
- MIDI map support for Suno/Basic Pitch workflows.
- VST3 and standalone Windows builds.
"@ | Set-Content -LiteralPath (Join-Path $packageDir 'CHANGELOG.txt') -Encoding UTF8

@"
SoraSleep Master
Copyright (c) 2026 SoraSleep.

This package is provided for private testing/release preparation.
"@ | Set-Content -LiteralPath (Join-Path $packageDir 'LICENSE.txt') -Encoding UTF8

$zipPath = Join-Path $distRoot "$packageName.zip"
if (Test-Path $zipPath) {
    Remove-Item -LiteralPath $zipPath -Force
}
Compress-Archive -Path (Join-Path $packageDir '*') -DestinationPath $zipPath -Force

Write-Output "Package folder: $packageDir"
Write-Output "Package zip: $zipPath"
