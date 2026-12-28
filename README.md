# PreVerb v1.0.0

Auto reverse reverb swell (pre-verb) VST3 audio effect plugin for FL Studio on Windows 64-bit, built with C++20 and JUCE 8.

## Overview

PreVerb automates the reverse reverb workflow for opening vocal syllables. Arm the plugin on a vocal mixer channel, press Play in FL Studio (or click `NOW` for immediate capture), trim the raw dry recording if needed, audition the BPM-synced swell, and drag the rendered 32-bit float WAV directly onto the FL Studio Playlist.

## Features

- **Auto & Manual Capture:** `100 ms` circular pre-roll ring buffer prepends `20 ms` before trigger (`THRESH`: `-60` to `-6 dB`, default `-36 dB`) so initial consonants stay intact. Use `NOW` to capture immediately without waiting for threshold crossing.
- **Editable Dry Slice (`RAW` view):** Draggable Start (`S`) and End (`E`) trim handles with dimmed out-of-range regions. Release triggers automatic background re-render; double-click a handle to reset.
- **Waveform Zoom & Pan:** `2048` peak bins with mouse-wheel zoom (`1.0x` to `16.0x`), `-` / `+` / `RESET` toolbar buttons, and drag or `Shift + Scroll` panning.
- **Dual Audition with Live Playhead:** `PLAY` auditions the rendered swell and `RAW` auditions the trimmed dry recording without effects. A vertical playhead tracks playback position in real time.
- **Envelope-Guided Swell Shaping:** Zero-phase `60 ms` RMS shaping prevents slow-BPM swells from dying out early. `CURVE` controls whether the swell rises early across the full bar (`0%`) or rushes late (`100%`).
- **Host BPM Sync & Safe Output:** Syncs to host tempo (`1/2 Beat` to `2 Bars`, fallback `120 BPM`), normalizes to `-1.0 dBTP`, and applies `OUT` trim (`-24.0` to `0.0 dB`, default `-3.0 dB`) so exported WAVs never exceed `0 dBFS`.
- **FL Studio Integration:** Native OS drag-and-drop WAV export (`DRAG WAV`) to `%LOCALAPPDATA%\PreVerb\Bounces\` with automatic cleanup keeping the newest `30` files. Safe for FL Studio Smart Disable and hot 32-bit float inputs.
- **Bilingual Tooltips:** Hover over any button, knob, or waveform area for English and Indonesian explanations.

## Controls Reference

### Action Buttons
| Control | Function |
| :--- | :--- |
| `ARM` | Toggles auto-capture waiting for input above `THRESH`. |
| `NOW` | Captures immediately (`20 ms` pre-roll + `SLICE` ms) without waiting for threshold. |
| `PLAY` | Auditions the rendered reverse reverb swell (shows `STOP` while playing). |
| `RAW` | Auditions the trimmed dry slice without effects (shows `STOP` while playing). |
| `DRAG WAV` | Drags the rendered stereo 32-bit float `.wav` onto the FL Studio Playlist. |

### Rotary Knobs
| Knob | Range | Default | Description |
| :--- | :--- | :--- | :--- |
| `SLICE` | `150` to `800 ms` | `350 ms` | Capture duration after trigger. |
| `THRESH` | `-60` to `-6 dB` | `-36 dB` | Auto-capture trigger threshold. |
| `LENGTH` | `1/2 Beat` to `2 Bars` | `1 Bar` | Output swell length synced to host BPM. |
| `SIZE` | `0%` to `100%` | `85%` | Reverb room size and sustain (`damping` fixed at `0.30`). |
| `HPF` | `20` to `1000 Hz` | `180 Hz` | High-pass filter cutoff. |
| `LPF` | `1.0` to `20.0 kHz` | `12.0 kHz` | Low-pass filter cutoff. |
| `CURVE` | `0%` to `100%` | `30%` | Swell shape: `0%` early full-bar rise, `100%` late tight rush. |
| `OUT` | `-24.0` to `0.0 dB` | `-3.0 dB` | Output volume trim after `-1.0 dBTP` normalization. |

Double-click any knob to reset to its default value. Hold `Shift` while dragging for fine adjustment.

## Installation (Windows 64-bit)

### Recommended: Setup Installer
1. Close FL Studio.
2. Run **`PreVerb-Setup-v1.0.0-win64.exe`** (automatically requests Administrator privileges and installs `PreVerb.vst3` to `C:\Program Files\Common Files\VST3\`, plus optional Standalone app and Start Menu shortcuts).
3. Open FL Studio, go to **Options > Manage plugins > Find installed plugins**, and load **PreVerb** on a vocal Mixer track.

### Manual / Script Install (from `.zip` or source)
1. Close FL Studio.
2. Run `scripts\install-vst3.ps1` with PowerShell:
   ```powershell
   powershell -ExecutionPolicy Bypass -File "C:\path\to\Preverb\scripts\install-vst3.ps1"
   ```
3. Rescan plugins in FL Studio.

To rebuild the Windows setup installer after building Release:
```powershell
& "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe" "installer\PreVerbSetup.iss"
```

## Building from Source

Requires Windows 10/11 (64-bit), CMake `3.22+`, Git, and Visual Studio C++ Build Tools (MSVC).

```powershell
cmake -B build -A x64
cmake --build build --config Release -j 2
.\build\PreVerbTests_artefacts\Release\PreVerbTests.exe
```

Release builds use the static MSVC runtime (`/MT`) so no separate Visual C++ Redistributable installer is required on end-user machines.

## License & Third-Party Notices

- **PreVerb** is licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)). Replace if distributing under a commercial JUCE license.
- **JUCE 8.0.6** (`https://github.com/juce-framework/JUCE`) is licensed under GPLv3 (open-source) or JUCE commercial licensing.
- **Inter** font (`Assets/Inter-Medium.ttf`, `Assets/Inter-SemiBold.ttf`) is licensed under the SIL Open Font License 1.1.
