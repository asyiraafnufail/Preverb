# AGENT_PLAN.md: Execution Plan for Antigravity IDE

## Environment Constraints
- **OS:** Windows 10 Pro (Boot Camp on MacBook Pro A1989, Intel Core i7-8569U, 16 GB RAM).
- **Toolchain:** Visual Studio C++ Build Tools (MSVC), CMake, Ninja/MSBuild, JUCE (local path e.g. `C:/JUCE` or `FetchContent`).
- **Thermal Rule:** Limit parallel build jobs (`cmake --build build --config Release -j 2` or `-j 4`) to prevent CPU throttling and excessive fan noise.
- **DAW Lock Rule:** Ensure FL Studio does not hold a lock on `PreVerb.vst3` before running install/copy steps.

## Project Structure
```text
Preverb/
├── GEMINI.md
├── CMakeLists.txt
├── docs/
│   ├── prd-preverb.md
│   ├── design-preverb.md
│   └── preverb-agent-plan.md
├── Assets/
│   ├── Inter-Medium.ttf
│   └── Inter-SemiBold.ttf
└── Source/
    ├── PluginProcessor.h / .cpp      # APVTS (6 params), >=50ms pre-roll ring buffer (20ms prepend), pass-through, audition, Smart Disable
    ├── PluginEditor.h / .cpp         # 640x320 layout, 5 UI states, waveform view, keyboard focus, drag-out handler
    ├── SwellRenderer.h / .cpp        # Background thread: Reverb -> Reverse -> Trim/Pad -> Curve -> HPF/LPF -> Normalize -> Micro-fade -> WAV export
    └── PreVerbLookAndFeel.h / .cpp   # Functional Industrial Minimalism styling (2.5px arcs, WCAG AA contrast tokens)
```

## MVP Execution Phases
1. **Phase 1 (Scaffold & Assets):** Set up `CMakeLists.txt` targeting VST3 (64-bit Windows) with JUCE, and bundle `Inter-Medium.ttf` and `Inter-SemiBold.ttf` as binary resources.
2. **Phase 2 (DSP Core & Background Thread):** Implement `PluginProcessor` (APVTS for `SLICE`, `LENGTH`, `SIZE`, `HPF`, `LPF`, `CURVE`; lock-free circular pre-roll ring buffer; `-36 dBFS` trigger; pass-through; audition; Smart Disable safety) and `SwellRenderer` (exact PRD render pipeline + stereo 32-bit float `.wav` bounce to `%LOCALAPPDATA%\PreVerb\Bounces\`).
3. **Phase 3 (UI & LookAndFeel):** Implement `PreVerbLookAndFeel` (verified palette tokens, `2.5px` rotary arcs, flat `1px` buttons, `2px` focus ring, pointer cursors) and `PluginEditor` (`640 × 320 px` exact 3-row layout, vertical beat-subdivision waveform grid, all 5 UI states, keyboard navigation, and `DRAG WAV` handler).
4. **Phase 4 (Build & Verify):** Verify FL Studio is closed/unlocked, build with `cmake --build build --config Release -j 2` (or `-j 4`), run Pluginval/VST3 load check if installed, and test capture, re-render, audition, error handling, and drag-out in FL Studio.