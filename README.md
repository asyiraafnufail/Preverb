<p align="center">
  <img src="Assets/logo.svg" alt="PreVerb logo" width="560" />
</p>

<p align="center">
  <strong>Auto reverse reverb swell (pre-verb) VST3 plugin for FL Studio on Windows 64-bit.</strong>
</p>

<p align="center">
  <a href="https://github.com/asyiraafnufail/Preverb/releases/latest">
    <img src="https://img.shields.io/github/v/release/asyiraafnufail/Preverb?style=flat-square&color=FF5A1F&labelColor=1E1E22" alt="Latest Release" />
  </a>
  <a href="https://github.com/asyiraafnufail/Preverb/releases">
    <img src="https://img.shields.io/github/downloads/asyiraafnufail/Preverb/total?style=flat-square&color=E8E8EC&labelColor=1E1E22&cacheSeconds=300" alt="Downloads" />
  </a>
  <img src="https://img.shields.io/badge/platform-Windows%20x64-6C6C78?style=flat-square&labelColor=1E1E22" alt="Platform Windows x64" />
  <img src="https://img.shields.io/badge/format-VST3%20%7C%20Standalone-6C6C78?style=flat-square&labelColor=1E1E22" alt="Format VST3 and Standalone" />
  <img src="https://img.shields.io/badge/C%2B%2B20-JUCE%208.0.6-6C6C78?style=flat-square&labelColor=1E1E22" alt="C++20 JUCE 8.0.6" />
  <a href="LICENSE">
    <img src="https://img.shields.io/badge/license-GPL--3.0-6C6C78?style=flat-square&labelColor=1E1E22" alt="License GPL-3.0" />
  </a>
</p>

<p align="center">
  <a href="#installation">Installation</a> ·
  <a href="#workflow">Workflow</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#dsp-pipeline">DSP Pipeline</a> ·
  <a href="#building-from-source">Build</a> ·
  <a href="#license">License</a>
</p>

---

## Preview

<p align="center">
  <img src="Assets/preview.png" alt="PreVerb v1.0.0 plugin interface" width="760" />
</p>

## Overview

PreVerb automates reverse reverb swells (pre-verbs) from the opening syllable of a vocal track without manual Edison recording, reversing, filtering, or timeline alignment. Built with C++20 and JUCE 8, it runs with zero allocations and zero locks on the real-time audio thread.

## Workflow

1. Insert **PreVerb** on a vocal Mixer slot in FL Studio.
2. Click **`ARM`** and press **Play** before the vocal enters (or click **`NOW`** to capture immediately).
3. Optional: switch to **`RAW`** view to drag the **`S` / `E`** trim handles, zoom in/out with the mouse wheel, and audition **`RAW`** (dry) or **`PLAY`** (wet swell).
4. Drag **`DRAG WAV`** directly onto the FL Studio Playlist right before the vocal clip.

## Key Features

- **Auto & Instant Capture:** Always-running `100 ms` circular pre-roll ring buffer prepends `20 ms` before trigger (`THRESH`: `-60` to `-6 dB`) to preserve initial consonants. `NOW` captures immediately without waiting for threshold crossing.
- **Interactive Trim (`RAW` view):** Draggable Start (`S`) and End (`E`) handles on the dry recording with dimmed out-of-range regions. Releasing a handle re-renders the swell automatically; double-click resets it.
- **Zoom & Pan Waveform:** `2048` peak bins with mouse-wheel zoom (`1.0x` to `16.0x`), `-` / `+` / `RESET` buttons, and background drag or `Shift + Scroll` panning.
- **Dual Audition & Live Playhead:** `PLAY` auditions the rendered swell and `RAW` auditions the trimmed dry slice without effects, tracked by a real-time vertical playhead.
- **Envelope-Guided Swell Shaping:** Zero-phase `60 ms` RMS envelope shaping keeps slow-BPM swells full from the beginning of the bar. `CURVE` directly shifts between an early full-bar rise (`0%`) and a tight late rush (`100%`).
- **Host BPM Sync & Headroom Control:** Syncs to host tempo (`1/2 Beat` to `2 Bars`, fallback `120 BPM`), normalizes to `-1.0 dBTP`, and applies `OUT` trim (`-24.0` to `0.0 dB`, default `-3.0 dB`) so exported WAVs never exceed `0 dBFS`.
- **FL Studio Compatibility:** Handles hot 32-bit float vocal stems (non-blocking `HOT IN` notice above `+1.0 dBFS`), survives Smart Disable without dropping cached audio, and auto-prunes `%LOCALAPPDATA%\PreVerb\Bounces\` to the newest `30` files.
- **Bilingual Hover Tooltips:** Hovering any button, knob, or waveform area displays concise **English and Indonesian** guidance.

## DSP Pipeline

All rendering runs off the audio thread on a dedicated `juce::Thread` with parameter-change coalescing:

```text
Dry Slice (20 ms pre-roll + SLICE ms, trimmed to [S, E])
  -> 100% Wet Reverb (juce::dsp::Reverb, roomSize 0.50-0.99, damping 0.30)
  -> Reverse Stereo Buffer
  -> Trim / Pad to Host BPM LENGTH (peak aligned to end)
  -> Zero-Phase RMS Envelope-Guided Swell Shaping (CURVE)
  -> High-Pass & Low-Pass Filters (juce::dsp::StateVariableTPTFilter)
  -> Peak Normalize (-1.0 dBTP ceiling)
  -> Output Volume Trim (OUT: -24.0 to 0.0 dB)
  -> 5 ms Micro Fade-In / Fade-Out
  -> Export Stereo 32-bit Float WAV (%LOCALAPPDATA%\PreVerb\Bounces\)
```

## Controls

### Action Buttons
| Control | Function |
| :--- | :--- |
| `ARM` | Toggles auto-capture waiting for input above `THRESH`. |
| `NOW` | Captures immediately (`20 ms` pre-roll + `SLICE` ms) without waiting for threshold. |
| `PLAY` | Auditions the rendered reverse reverb swell (shows `STOP` while playing). |
| `RAW` | Auditions the trimmed dry slice without effects (shows `STOP` while playing). |
| `DRAG WAV` | Drags the rendered stereo 32-bit float `.wav` onto the FL Studio Playlist. |

### Waveform Toolbar
| Control | Function |
| :--- | :--- |
| `SWELL` / `RAW` | Switches between processed swell view and editable raw dry recording. |
| `-` / `+` / `RESET` | Zooms waveform between `1.0x` and `16.0x` (mouse wheel also zooms at cursor). |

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

## Installation

### Recommended: Windows Setup Installer
1. Download **`PreVerb-Setup-v1.0.0-win64.exe`** from the [Releases](https://github.com/asyiraafnufail/Preverb/releases/latest) page.
2. Close FL Studio and run the installer (requests Administrator privileges to install `PreVerb.vst3` into `C:\Program Files\Common Files\VST3\`, with optional Standalone app and Start Menu shortcuts).
3. Open FL Studio, run **Options > Manage plugins > Find installed plugins**, and load **PreVerb** on a vocal Mixer track.

### Manual Script Install
If you downloaded the portable `.zip` or built from source:
```powershell
powershell -ExecutionPolicy Bypass -File "C:\path\to\Preverb\scripts\install-vst3.ps1"
```

## Building from Source

Requirements: Windows 10/11 (64-bit), CMake `3.22+`, Git, and Visual Studio C++ Build Tools (MSVC). JUCE `8.0.6` is fetched automatically via CMake `FetchContent`.

```powershell
cmake -B build -A x64
cmake --build build --config Release -j 2
.\build\PreVerbTests_artefacts\Release\PreVerbTests.exe
```

Release builds link the static MSVC runtime (`/MT`), so end-user machines do not need a separate Visual C++ Redistributable installer.

To rebuild the Inno Setup installer:
```powershell
& "$env:LOCALAPPDATA\Programs\Inno Setup 7\ISCC.exe" "installer\PreVerbSetup.iss"
```

## License

- **PreVerb** is licensed under **GPL-3.0-or-later** (see [LICENSE](LICENSE)). Replace if distributing under a commercial JUCE license.
- **JUCE 8.0.6** is licensed under GPLv3 or JUCE commercial licensing.
- **Inter** typeface (`Assets/Inter-Medium.ttf`, `Assets/Inter-SemiBold.ttf`) is licensed under the SIL Open Font License 1.1.
