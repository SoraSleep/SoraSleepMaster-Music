# SoraSleep Master User Manual

Version 1.0.0

## What It Does
SoraSleep Master is a hi-res post-production mastering tool for WAV/AIFF songs. It provides preset-based mastering, reference comparison, QA checks, hi-res export targets, MIDI map assistance, and batch rendering.

## Quick Workflow
1. Open `SoraSleep Master Standalone.exe`.
2. Press `LOAD` or drop a WAV/AIFF file into the app.
3. Choose a preset from the `PRESET` button.
4. Press `AUTO MASTER` for adaptive mastering, or adjust the modules manually.
5. Optional: copy a reference WAV path and press `REF`.
6. Check the `QA DASHBOARD` and `RELEASE CHECK`.
7. Choose an export target.
8. Press `EXPORT`.
9. Read the generated report next to the exported WAV.

## Export Targets
- `Hi-Res 24 Native / -1 TP`: default for hi-res source material. Keeps the source sample rate.
- `Strict 24 Streaming / -2 TP`: safest streaming target for loud masters.
- `Apple TIDAL Qobuz 24`: hi-res delivery workflow.
- `CD 16 Dither / -2 TP`: compatibility export with TPDF dither.
- `Archive 32 Float`: DAW/archive handoff, not the normal streaming target.

## QA Dashboard
The right panel shows fast status chips:
- `LOUDNESS`: integrated loudness estimate.
- `TRUE PEAK`: true peak safety.
- `DYNAMICS`: crest/dynamics health.
- `PHASE`: mono compatibility.

Status colors:
- Green `OK`: ready.
- Amber `WARN`: review recommended.
- Pink `FIX`: adjust before release.

## Reference A/B
The compare strip shows:
- `A SOURCE`: loaded source file.
- `REF TRACK`: reference track if loaded.
- `B MASTER`: current master.

When a reference is loaded, the app displays loudness, true peak, and width deltas to help match the commercial reference without guessing.

## Batch Workflow
Use `AUTO BATCH` for up to 20 audio files. After processing, `BATCH REVIEW` shows OK/WARN/FIX status and opens reports for files needing attention.

## MIDI Map Workflow
Drop a Suno MIDI file or use `Extract MIDI Map from loaded WAV (Basic Pitch)` from the load menu if Basic Pitch is installed. MIDI maps help section-aware mastering and AI-artifact repair decisions.

## VST3 Install Path
The installer places the plugin here:

```text
C:\Program Files\Common Files\VST3\SoraSleep\SoraSleep Master.vst3
```

## Troubleshooting
- If export is too hot, use `Strict 24 Streaming / -2 TP` or lower the ceiling/output.
- If the QA Dashboard shows phase risk, reduce width or use mono-low controls.
- If the source is already very loud, avoid aggressive loudness drive.
- If Basic Pitch extraction fails, install Basic Pitch externally and retry, or drop a MIDI file manually.
