# SoraSleep Master Release Checklist

## Build
- [ ] Run `tools/create_brand_assets.ps1`
- [ ] Configure CMake after asset changes
- [ ] Build `SoraSleepMasterStandalone`, `SoraSleepMaster_VST3`, and `SoraSleepMasterTests` in Release

## Validation
- [ ] Run `SoraSleepMasterTests.exe`
- [ ] Run pluginval strictness level 5 on the VST3
- [ ] Open the standalone app
- [ ] Load a hi-res WAV/AIFF and confirm the QA Dashboard populates
- [ ] Export `Hi-Res 24 Native / -1 TP`
- [ ] Export `Strict 24 Streaming / -2 TP`
- [ ] Confirm export reports include resolution profile, platform profile, LUFS, true peak, and release readiness
- [ ] Run a small AUTO BATCH test and review OK/WARN/FIX summary

## Package
- [ ] Run `tools/package_release.ps1`
- [ ] Confirm `dist/SoraSleepMaster-1.0.0-win64.zip` exists
- [ ] Confirm package includes the standalone EXE, VST3 bundle, README, CHANGELOG, LICENSE, and Brand assets
- [ ] Run `tools/build_installer.ps1`
- [ ] Confirm `dist/installer/SoraSleepMaster-Setup-1.0.0-win64.exe` exists
- [ ] Run `tools/verify_release.ps1`
- [ ] If a code-signing certificate is available, run `tools/sign_release.ps1`
- [ ] Install on a clean Windows profile or test machine when possible
- [ ] Confirm standalone shortcut launches
- [ ] Confirm VST3 is installed under `C:\Program Files\Common Files\VST3\SoraSleep`
- [ ] Confirm uninstall removes installed app and VST3 bundle

## Notes
- Keep `dist/` out of source commits.
- Treat `32-bit Archive WAV` as a DAW/archive handoff target, not a normal streaming release target.
- For strict streaming delivery, prefer `Strict 24 Streaming / -2 TP`.
