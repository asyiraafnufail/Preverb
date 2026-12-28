# DESIGN.md: PreVerb (UI/UX Specification)

## 1. Visual Philosophy & Design Read
> Reading this as: fixed-window desktop VST3 audio utility for FL Studio DJs and remix producers, in a Functional Industrial Minimalism style, dial `ENERGY 1 / RHYTHM 2 / MOTION 1`.

- **Style:** Functional Industrial Minimalism (flat surfaces, crisp 1px borders, zero drop-shadows, zero neon glows, zero fake skeuomorphic screws/textures).
- **Theme:** Fixed dark surface tailored for FL Studio mixer workflows and long studio sessions (see Section 8 Rationale).
- **Layout:** Single-window fixed-aspect interface, optimized for fast drag-and-drop alongside the FL Studio Playlist.
- **Window Size:** `760 × 368 px` (compact, landscape, non-intrusive).

### Three Dials (antislop Part 3)
| Dial | Value | Meaning in PreVerb |
| :--- | :--- | :--- |
| **ENERGY** | `1` (Calm) | Studio-tool restraint: matte neutrals, sharp geometry, signal orange used strictly for active capture/waveform state. |
| **RHYTHM** | `2` (Balanced) | Asymmetric 3-row composition: compact top bar, dominant full-width waveform canvas, split action/knob strip. |
| **MOTION** | `1` (Minimal) | Instant crisp hover/active/focus state shifts and live meter/waveform updates only. No decorative loops or endless pulses. |

### Liveliness Levers
- **One focal point:** The full-width Waveform & Capture Area (`608 × 132 px`) carries visual weight above the header and control strip.
- **Hierarchical contrast:** High-contrast `text.primary` values (`14.60:1` to `16.17:1`) sit against restrained `text.muted` labels (`4.86:1` to `5.38:1`).
- **Whitespace as structure:** `16px` outer margins and `12px` vertical row gaps separate header, canvas, and controls without nested card boxes.
- **One deliberate accent:** `accent.signal` (`#FF5A1F`) appears only on the armed `ARM` toggle, active knob drag arc, `ARMED`/`PROCESSING` status dot, and rendered swell waveform fill.
- **Identity motif:** Crisp `1px` hairline framing paired with the vertical beat-subdivision waveform silhouette.

## 2. Color Palette & Verified Contrast
Palette discipline (R-29): matte neutral surfaces (`bg.base`, `bg.panel`, borders, `text.*`, `state.ready`) + 1 primary accent (`accent.signal`) + 1 semantic error color (`state.danger`).

| Token | Hex | Usage |
| :--- | :--- | :--- |
| `bg.base` | `#141416` | Main plugin background, and foreground text on `accent.signal` or `state.ready` fills |
| `bg.panel` | `#1E1E22` | Waveform display and recessed button/control surfaces |
| `border.subtle` | `#2E2E34` | Non-interactive 1px container dividers and waveform gridlines only |
| `border.control` | `#6C6C78` | Interactive button outlines, rotary knob track arcs, and inactive focus boundaries |
| `text.primary` | `#F0F0F2` | Plugin wordmark, active parameter values, default button text, keyboard focus ring |
| `text.muted` | `#8A8A94` | Knob labels, units (`Hz`, `ms`, `dB`), inactive states, empty-state hint |
| `accent.signal` | `#FF5A1F` | `ARM` active fill (with `#141416` text), swell waveform fill, active drag arc, `ARMED` status dot |
| `state.ready` | `#E8E8EC` | `DRAG WAV` fill highlight when render is `READY` (with `#141416` text) |
| `state.danger` | `#F25C5E` | Clipping warning, capture error text, and `ERROR` status indicator |

### Verified WCAG 2.x Contrast Ratios (R-25)
| Pairing | Hex Pair | Ratio | Target | Result |
| :--- | :--- | :--- | :--- | :--- |
| `text.primary` on `bg.base` | `#F0F0F2` / `#141416` | `16.17:1` | `4.5:1` normal text | PASS |
| `text.primary` on `bg.panel` | `#F0F0F2` / `#1E1E22` | `14.60:1` | `4.5:1` normal text | PASS |
| `text.muted` on `bg.base` | `#8A8A94` / `#141416` | `5.38:1` | `4.5:1` normal text | PASS |
| `text.muted` on `bg.panel` | `#8A8A94` / `#1E1E22` | `4.86:1` | `4.5:1` normal text | PASS |
| `accent.signal` on `bg.base` | `#FF5A1F` / `#141416` | `5.90:1` | `4.5:1` / `3.0:1` | PASS |
| `accent.signal` on `bg.panel` | `#FF5A1F` / `#1E1E22` | `5.33:1` | `4.5:1` / `3.0:1` | PASS |
| `bg.base` on `accent.signal` (`ARM` active) | `#141416` / `#FF5A1F` | `5.90:1` | `4.5:1` normal text | PASS |
| `bg.base` on `state.ready` (`DRAG WAV` ready) | `#141416` / `#E8E8EC` | `15.06:1` | `4.5:1` normal text | PASS |
| `state.danger` on `bg.base` | `#F25C5E` / `#141416` | `5.67:1` | `4.5:1` normal text | PASS |
| `state.danger` on `bg.panel` | `#F25C5E` / `#1E1E22` | `5.12:1` | `4.5:1` normal text | PASS |
| `border.control` on `bg.base` (non-text) | `#6C6C78` / `#141416` | `3.55:1` | `3.0:1` UI boundary | PASS |
| `border.control` on `bg.panel` (non-text) | `#6C6C78` / `#1E1E22` | `3.21:1` | `3.0:1` UI boundary | PASS |

> **Contrast rule:** Never render `text.primary` (`#F0F0F2`) on `accent.signal` (`#FF5A1F`); that pairing is `2.74:1` (FAIL). Always pair `accent.signal` button fills with `bg.base` (`#141416`) text. Use `border.subtle` (`#2E2E34`) strictly for non-interactive dividers and gridlines, never for interactive control boundaries.

## 3. Typography
- **Primary Font:** `Inter` (`Inter-Medium.ttf` 500 and `Inter-SemiBold.ttf` 600, bundled as JUCE binary resources matching `docs/preverb-agent-plan.md`).
- **Selection Reason (R-06):** Clean x-height keeps `10px` to `12px` labels legible inside a compact `640 × 320 px` VST3 window, and built-in tabular numerals (`tnum`) prevent horizontal readout jitter while turning knobs.
- **Scale & Hierarchy:**
  - Header / Plugin Wordmark: `16px`, SemiBold (`600`), uppercase, tracking `+0.06em`, `text.primary`.
  - Section / Knob Labels: `10px`, Medium (`500`), uppercase, tracking `+0.04em`, `text.muted`.
  - Parameter Values & Host BPM: `12px`, SemiBold (`600`), tabular numerals, `text.primary`.
  - Buttons: `11px`, SemiBold (`600`), uppercase, tracking `+0.04em`.

## 4. Layout Structure (`760 × 368 px` Exact Math)
Divided into 4 horizontal rows inside `16px` outer padding (`728px` inner width):
`16 (top) + 36 (Top Bar) + 10 (gap) + 28 (Waveform Toolbar) + 6 (gap) + 148 (Waveform Area) + 12 (gap) + 96 (Control Strip) + 16 (bottom) = 368 px`.

1. **Top Bar (`728 × 36 px`):**
   - Left: Logo wordmark `PREVERB` (plain bold text, no decorative icon or pill).
   - Center-Right: Functional read-only Host BPM readout in a flat `1px`-bordered (`border.control`, `3px` radius) tabular box (e.g., `128 BPM`, or `120 BPM (Fallback)` when host tempo is unavailable). Not a glowing capsule badge (R-09).
   - Right: Real-state indicator dot (`6px` solid circle, zero glow, zero pulse) + explicit uppercase status text (`IDLE` / `ARMED` / `PROCESSING` / `READY` / `ERROR`). Status is always readable without relying on color alone.

2. **Waveform Toolbar (`728 × 28 px`):**
   - Left: `SWELL` (`64px`) and `RAW` (`56px`) view toggles + muted tabular duration readout (`TRIM: 240 ms` or `LEN: 1 Bar`, plus non-blocking `HOT IN` notice when input exceeds `+1.0 dBFS`).
   - Right: Zoom controls `-` (`28px`), zoom readout (`1.0x` to `16.0x`, `42px`), `+` (`28px`), and `RESET` (`48px`).

3. **Waveform & Capture Area (`728 × 148 px`):**
   - Full-width rectangular panel (`bg.panel`, `1px` `border.subtle`, `4px` corner radius).
   - **Zero-crossing center line:** `1px` horizontal line in `border.subtle`.
   - **Vertical beat-subdivision grid markers (`SWELL` view):** Subtle `1px` vertical lines in `border.subtle` spaced to match the active `LENGTH` beat subdivision (`0.5, 1, 2, 4, 8` beats). Functional musical time ruler (R-07), not decorative graph paper.
   - **Waveform silhouette (`2048` peak bins):** Solid `accent.signal` fill in `SWELL` view; solid `text.primary` fill in `RAW` view.
   - **Real-time Playhead Cursor:** `1.5px` vertical `text.primary` line moving across the waveform during `PLAY` (`SWELL` view) and `RAW` (`RAW` view).
   - **Interactive Trim (`RAW` view):** Dimmed regions outside `[S, E]` + draggable `2px` `accent.signal` Start (`S`) and End (`E`) handles (`#141416` text on `#FF5A1F` tab). Drag release triggers background re-render; double-click resets handle.
   - **Zoom & Pan:** Mouse wheel zoom (`1.0x` to `16.0x`, anchored at cursor), `Shift+Wheel` or background drag to pan, subtle `3px` viewport indicator bar at bottom edge when zoomed in.

4. **Control Strip (`728 × 96 px`):**
   - **Left Group (`212 px` wide, action buttons in 2 rows with `8 px` vertical gap so every button meets `44 px` height):**
     - Row 1 (`6 px` gap): `ARM` (`142 × 44 px` toggle; solid `accent.signal` + `#141416` text when armed, no pulse) and `NOW` (`64 × 44 px` instant manual capture without waiting for threshold).
     - Row 2 (`6 px` gaps): `PLAY` (`64 × 44 px`, auditions rendered swell; shows `STOP` while playing), `RAW` (`56 × 44 px`, auditions trimmed dry slice without effects; shows `STOP` while playing), and `DRAG WAV` (`80 × 44 px`, native OS file drag handle; `state.ready` `#E8E8EC` fill with `#141416` text when `READY`, disabled otherwise).
   - **Horizontal Gap:** `12 px` separating actions from DSP knobs.
   - **Right Group (`504 px` wide, 8 equal rotary knob slots at `63 px` each):**
     - `SLICE` (`150 ms` to `800 ms`): capture duration.
     - `THRESH` (`-60 dB` to `-6 dB`): auto-capture trigger threshold (default `-36 dB`).
     - `LENGTH` (`1/2 Beat`, `1 Beat`, `2 Beats`, `1 Bar`, `2 Bars`): output swell length synced to host BPM.
     - `SIZE` (`0%` to `100%`): reverb room size / decay character (default `85%`, damping `0.30`).
     - `HPF` (`20 Hz` to `1000 Hz`): high-pass filter cutoff.
     - `LPF` (`1000 Hz` to `20000 Hz`): low-pass filter cutoff.
     - `CURVE` (`0%` early full-bar rise to `100%` late tight rush, default `30%`).
     - `OUT` (`-24.0 dB` to `0.0 dB`, default `-3.0 dB`): output volume trim after `-1.0 dBTP` normalize.

## 5. UI & Capture States (R-27)
All 5 states must display explicit cause and next action in text, never color alone:

| State | Status Dot & Label | Waveform Area Content | Control Availability |
| :--- | :--- | :--- | :--- |
| **`IDLE`** | `text.muted` dot + `IDLE` | Centered `text.muted` prompt: `CLICK ARM AND PLAY VOCAL TO CAPTURE` | `ARM` enabled; `PREVIEW` & `DRAG WAV` disabled |
| **`ARMED`** | `accent.signal` dot + `ARMED` | Live horizontal input level bar + muted text: `LISTENING FOR VOCAL (-36 dBFS THRESHOLD)` | `ARM` active (click to cancel); `PREVIEW` & `DRAG WAV` disabled |
| **`PROCESSING`** | `accent.signal` dot + `PROCESSING` | Centered `text.primary` message: `RENDERING REVERSE SWELL...` (non-blocking background thread) | `ARM` disabled briefly during render; `PREVIEW` & `DRAG WAV` disabled |
| **`READY`** | `state.ready` dot + `READY` | Rendered `accent.signal` swell waveform + vertical beat-subdivision markers | All 6 knobs, `ARM` (re-arm), `PREVIEW`, and `DRAG WAV` enabled |
| **`ERROR`** | `state.danger` dot + `ERROR` | Actionable message in `state.danger` (`#F25C5E`), e.g. `CAPTURE FAILED: INPUT CLIPPED. LOWER GAIN AND RE-ARM.` or `EXPORT FAILED: CHECK %LOCALAPPDATA%\PreVerb\Bounces\.` | `ARM` enabled to retry; `DRAG WAV` disabled until valid render exists |

## 6. Custom JUCE LookAndFeel Rules
- Override `juce::LookAndFeel_V4` in `PreVerbLookAndFeel.h / .cpp`.
- **Rotary sliders (consistent `2.5px` stroke):**
  - Background track arc: `border.control` (`#6C6C78`), `2.5px` stroke.
  - Active value arc: `text.primary` at rest; `accent.signal` on hover, drag, or active keyboard focus; `2.5px` stroke.
  - Label (`10px` `text.muted`) directly above or below knob; tabular value readout (`12px` `text.primary`) directly below knob.
  - No bulky decorative tick rings.
- **Buttons:**
  - Flat fill, `1px` `border.control` border (`border.subtle` when disabled), `3px` corner radius.
  - Distinct states: rest, hover (subtle lighter surface `#2A2A30`), pressed/active (inverted/accent fill with high-contrast `#141416` text), disabled (`text.muted` on `bg.base` with `border.subtle`, non-clickable).

## 7. Interaction & Accessibility (R-32, R-39)
- **Keyboard Navigation:** Logical `Tab` / `Shift+Tab` order: `ARM` -> `PREVIEW` -> `DRAG WAV` -> `SLICE` -> `LENGTH` -> `SIZE` -> `HPF` -> `LPF` -> `CURVE`.
- **Focus Indicator:** Visible `2px` `text.primary` (`#F0F0F2`) outline offset `1px` outside focused button or knob boundary. Never suppress focus rings without a replacement.
- **Keyboard Operation:** `Space` / `Enter` toggles `ARM` and triggers `PREVIEW`. Arrow keys increment/decrement focused rotary knobs (`Shift + Arrow` for fine step).
- **Pointer Affordances:** `juce::MouseCursor::PointingHandCursor` on enabled buttons and knobs; `juce::MouseCursor::DraggingHandCursor` on `DRAG WAV` when `READY`; `juce::MouseCursor::NormalCursor` on disabled controls.
- **Precision & Reset:** Double-click any knob to reset to its default value. `Shift + Drag` for fine adjustment.
- **Reduced Motion:** `MOTION 1` has no decorative loops, pulsing badges, or auto-scrolling effects.

## 8. Design Rationale (R-31)
- **Fixed Dark Mode (R-21):** Matches FL Studio's dark mixer environment and reduces eye strain during extended studio sessions.
- **Color Palette (R-29):** Matte charcoal neutrals keep the plugin unobtrusive while reserving `accent.signal` solely for capture state and the waveform focal point.
- **Typography (`Inter`, R-06):** High x-height maintains legibility at `10px` to `12px`, and tabular numerals prevent readout width jitter during live parameter drags.
- **Fixed `640 × 320 px` Layout:** Compact landscape footprint stays open beside the FL Studio Playlist without obstructing track lanes.
- **Vertical Beat Grid (R-07):** Directly maps the rendered swell tail to host BPM subdivisions rather than acting as decorative background texture.
- **Flat Industrial Styling (R-10, R-12, R-13):** Zero blur, drop-shadow, or neon glow keeps rendering crisp and lightweight on CPU/GPU while preserving clear 1px boundary hierarchy.