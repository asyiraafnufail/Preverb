# PRD.md: PreVerb (Auto Reverse Reverb Swell VST3)

## 1. Product Overview
**PreVerb** is a lightweight C++/JUCE VST3 audio effect plugin designed for FL Studio (Windows 64-bit). It automates the creation of **reverse reverb swells (pre-verbs)** from the opening syllable of a vocal track without manual Edison recording, reversing, or timeline alignment.

## 2. Target User & Problem
- **User:** Open-format DJs, mashup creators, and remix producers working in FL Studio.
- **Problem:** Creating a clean pre-verb manually requires slicing the first syllable, routing to a 100% wet reverb, bouncing/recording in Edison, reversing the audio, filtering mud, and aligning the tail to the vocal onset.
- **Solution:** Arm the plugin on a vocal mixer channel, press Play in FL Studio, let it auto-capture the first syllable, automatically render a BPM-synced reverse reverb swell, preview/tweak it, and drag the WAV directly onto the FL Studio Playlist.

## 3. Core Workflow
1. Insert `PreVerb.vst3` on the vocal Mixer slot in FL Studio.
2. Click **ARM** in the plugin UI.
3. Press **Play** in FL Studio before the vocal enters.
4. Once input exceeds the fixed MVP trigger threshold (`-36 dBFS`), PreVerb prepends `20 ms` from the always-running circular pre-roll ring buffer (capacity `>= 50 ms`) so initial consonants are preserved, then captures `SLICE` ms of audio.
5. Capture stops automatically; a background thread runs the render pipeline in this exact order:
   `100% Wet Reverb (juce::dsp::Reverb)` -> `Reverse Buffer` -> `Trim/Pad to BPM-synced LENGTH` -> `Fade-in CURVE` -> `HPF/LPF (juce::dsp::StateVariableTPTFilter)` -> `Peak Normalize (-1.0 dBTP ceiling)` -> `5 ms micro fade-in/out`.
6. User can click **PLAY** to audition the rendered swell, click **RAW** to audition the dry recording without effects, switch waveform view (`SWELL` / `RAW`) with zoom (`1.0x` to `16.0x`), drag **Start (`S`) / End (`E`)** trim handles on the dry slice, and adjust `LENGTH`, `SIZE`, `HPF`, `LPF`, or `CURVE` (re-renders automatically from cached dry slice without re-playing the DAW).
7. User drags **DRAG WAV** directly onto the FL Studio Playlist right before the vocal clip.

## 4. Exposed Parameters & Fixed MVP Defaults
Eight parameters are exposed in APVTS and rendered as 8 rotary knobs in `docs/design-preverb.md`:
- `SLICE`: `150 ms` to `800 ms` (capture duration after threshold crossing or manual `NOW`).
- `THRESH`: `-60 dB` to `-6 dB` (default `-36 dB`, auto-capture trigger threshold).
- `LENGTH`: `1/2 Beat`, `1 Beat`, `2 Beats`, `1 Bar`, `2 Bars` (`0.5, 1, 2, 4, 8` beats in 4/4 time, synced to host BPM; fallback `120 BPM` if host tempo is unavailable).
- `SIZE`: `0%` to `100%` (default `85%`, mapped to musical reverb room size `0.50` to `0.99`).
- `HPF`: `20 Hz` to `1000 Hz` (high-pass filter cutoff).
- `LPF`: `1000 Hz` to `20000 Hz` (low-pass filter cutoff).
- `CURVE`: `0%` (early full-bar rise) to `100%` (late tight rush), default `30%`, using zero-phase RMS envelope-guided shaping.
- `OUT`: `-24.0 dB` to `0.0 dB` (default `-3.0 dB`, output trim applied after `-1.0 dBTP` peak normalization and on `RAW` preview).

Fixed internal defaults (not separate UI knobs):
- Reverb damping: `0.30`.
- Pre-roll prepend window: `20 ms` (read from a `100 ms` circular ring buffer).
- Output ceiling: `-1.0 dBTP` peak normalization with `5 ms` micro fade-in/out.
- Bounce auto-cleanup: keeps the newest `30` `PreVerb_*.wav` files in `%LOCALAPPDATA%\PreVerb\Bounces\`.

## 5. Functional Requirements (MVP)
- **FR-01:** Format: VST3 (64-bit Windows), built with CMake + JUCE.
- **FR-02:** Always-running circular **pre-roll buffer** with capacity `>= 50 ms`; prepends `20 ms` before threshold crossing to preserve attack transients and initial consonants.
- **FR-03:** Threshold-triggered auto-slice recording at `-36 dBFS` default (`SLICE`: `150 ms` to `800 ms`).
- **FR-04:** Persistent dry-slice buffer in memory allowing instant background re-rendering when `LENGTH`, `SIZE`, `HPF`, `LPF`, or `CURVE` change.
- **FR-05:** Offline/background DSP render pipeline (exact order matching Section 3):
  1. Reverb (`juce::dsp::Reverb`, 100% wet, configurable `SIZE`, fixed MVP damping `0.5`).
  2. Buffer reversal.
  3. Trim/Pad to host BPM-synced `LENGTH` (`0.5, 1, 2, 4, 8` beats; fallback `120 BPM` if host tempo unavailable).
  4. Swell fade-in envelope (`CURVE`: Linear to Exponential).
  5. High-pass & Low-pass filters (`juce::dsp::StateVariableTPTFilter`).
  6. Peak normalize (`-1.0 dBTP` ceiling).
  7. Micro fade-in/out (`5 ms`) to prevent clicks.
- **FR-06:** Dual internal audition playback (`PLAY` for rendered swell, `RAW` for trimmed dry slice without effects) mixed smoothly to output without breaking pass-through.
- **FR-06b:** Editable dry-slice trim (`Start`/`End` handles in `RAW` view, auto re-render on release, double-click reset) plus waveform zoom (`1.0x` to `16.0x`, mouse wheel + `-`/`+`/`RESET`) and horizontal pan.
- **FR-07:** Native OS file drag-and-drop (`juce::DragAndDropContainer::performExternalDragDropOfFiles`) exporting a stereo 32-bit float `.wav` stored in a persistent temp folder (`%LOCALAPPDATA%\PreVerb\Bounces\`).
- **FR-08:** FL Studio `Smart Disable` awareness (process cleanly without losing cached buffers or crashing).
- **FR-09:** Explicit UI and capture state handling (`IDLE`, `ARMED`, `PROCESSING`, `READY`, `ERROR`). Error conditions such as clipping warnings, silent/empty capture timeouts, or WAV bounce write failures must report the cause and a clear recovery action (e.g., re-arm, check input routing, or check disk permissions).

## 6. Non-Functional Requirements
- **Zero allocations or locks** on the real-time audio thread (`processBlock`).
- **Background rendering** executed via `juce::Thread` / `std::atomic` flags so UI remains responsive.
- **Memory footprint:** Lightweight (< 50 MB RAM during typical operation).