# SoraSleep Master

**SoraSleep Master** is a Windows standalone and VST3 mastering tool for hi-res music post-production. It is built for fast final polish, reference comparison, release QA, preset workflows, and batch rendering.

Repository description:

```text
Hi-res music mastering app and VST3 plugin with Auto Master, reference QA, batch export, presets, MIDI map support, and streaming-safe release reports.
```

## Highlights

- Standalone Windows app and VST3 plugin.
- Minimal neon-blue mastering interface.
- Source / Reference / Master comparison cards.
- QA Dashboard with OK/WARN/FIX states.
- Wave grid visualization with problem markers.
- 71 factory presets and user preset management.
- Auto Master, Auto Song, Auto Batch, and Batch Review workflows.
- Hi-res native export targets with release reports.
- MIDI map support for Suno/Basic Pitch workflows.
- Portable ZIP and Inno Setup installer packaging.

## Export Targets

- `Hi-Res 24 Native / -1 TP`: best default for hi-res source material.
- `Strict 24 Streaming / -2 TP`: safer for streaming normalization and loud masters.
- `Apple TIDAL Qobuz 24`: hi-res delivery workflow.
- `CD 16 Dither / -2 TP`: compatibility export with TPDF dither.
- `Archive 32 Float`: DAW/archive handoff, not the normal streaming target.

## Release Artifacts

After building and packaging, release files are generated under `dist/`:

```text
dist/installer/SoraSleepMaster-Setup-1.0.0-win64.exe
dist/SoraSleepMaster-1.0.0-win64.zip
```

`dist/` is intentionally ignored by git.

## Build Requirements

- Windows x64
- Visual Studio Build Tools 2022
- CMake 3.20+
- JUCE 8.0.10, fetched automatically if no local JUCE package is configured
- Inno Setup 6 for installer builds

## Build

```powershell
cmake -S . -B build-vs-msbuild
cmake --build build-vs-msbuild --config Release --target SoraSleepMasterStandalone SoraSleepMaster_VST3 SoraSleepMasterTests
```

## Test

```powershell
.\build-vs-msbuild\SoraSleepMasterTests_artefacts\Release\SoraSleepMasterTests.exe
.\tools\pluginval\pluginval.exe --validate-in-process --strictness-level 5 --output-dir .\build-vs-msbuild\pluginval-output ".\build-vs-msbuild\SoraSleepMaster_artefacts\Release\VST3\SoraSleep Master.vst3"
```

`tools/pluginval/` is ignored by git because it contains local validation binaries.

## Package

Generate brand assets:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\create_brand_assets.ps1
```

Create portable ZIP:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\package_release.ps1
```

Create Windows installer:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\build_installer.ps1
```

Verify release artifacts:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\verify_release.ps1
```

## Signing

Code signing is optional but recommended for public distribution.

With a `.pfx` certificate:

```powershell
$env:SORASLEEP_SIGNING_PFX="C:\path\certificate.pfx"
$env:SORASLEEP_SIGNING_PASSWORD="password"
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\sign_release.ps1
```

With a certificate in the Windows certificate store:

```powershell
$env:SORASLEEP_SIGNING_SUBJECT="Your Certificate Subject"
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\sign_release.ps1
```

## Documentation

- User manual: [Docs/UserManual.md](Docs/UserManual.md)
- Help page: [Docs/help.html](Docs/help.html)
- Landing page: [Landing/index.html](Landing/index.html)
- Release checklist: [RELEASE_CHECKLIST.md](RELEASE_CHECKLIST.md)
- Release notes: [RELEASE_NOTES_v1.0.0.txt](RELEASE_NOTES_v1.0.0.txt)

## VST3 Install Path

The installer places the VST3 here:

```text
C:\Program Files\Common Files\VST3\SoraSleep\SoraSleep Master.vst3
```

## License

See [LICENSE.txt](LICENSE.txt).
