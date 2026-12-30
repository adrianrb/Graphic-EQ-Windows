# Graphic EQ — Windows

[Português (pt-BR)](README.pt-BR.md)

Windows default-output spectrum visualizer, a native port of
[`graph-eq`](../graph-eq) (Android) to **C++17 + Win32 + GDI + WASAPI loopback**.
Version 1.3.0 also adds an optional 15-band graphic equalizer with global
processing through a virtual audio cable (VB-Cable). Version 1.4.0 adds the
option to hide the panel with a smooth fade while the mouse hovers over it.

Current version: **1.4.0**.

<img src="icon128x128.png" alt="Graphic EQ icon" width="96">

## Screens

**Main panel** — default-output spectrum, 15 bands and peak hold:

<img src="docs/screenshots/main-window.png" alt="Graphic EQ main panel" width="720">

**Equalizer window** — 15-band graphic EQ with sliders, gain values, and clip indicator:

<img src="docs/screenshots/main-window.png" alt="Graphic EQ equalizer window" width="720">

**Options** — analysis, appearance, and behavior:

<img src="docs/screenshots/options.png" alt="Graphic EQ options window" width="520">

**Context menu** — the same menu is available from the tray icon:

<img src="docs/screenshots/context-menu.png" alt="Graphic EQ context menu" width="720">

**About** — version and project information:

<img src="docs/screenshots/about.png" alt="Graphic EQ About dialog" width="400">

## What it does

- Analyzes audio playing through the default Windows output device (loopback),
  without touching or modifying the sound.
- Follows default output device changes: if you switch outputs in Windows,
  capture is reinitialized automatically in about 1 second.
- 2048-sample FFT with Hann window, recomputed every 10 ms.
- 3 to 19 logarithmic bands between 25 Hz and 16 kHz.
- -72 to -6 dB scale with +2.5 dB/octave tilt, matching the Android app.
- **Clip** LED at the top of the equalizer window, with a ~1 s latch.
- Optional 15-band graphic EQ (-∞ to +12 dB, RBJ peaking biquads) with 50 ms
  smoothing, automatic headroom, and real-time adjustment.
- With EQ enabled, the app captures the virtual cable (`CABLE Output`), processes
  audio, and renders it to the selected physical output device without changing
  the rest of the system.
- Without VB-Cable installed, the app keeps working as a visualizer only.
- LEDs with 35 ms attack, 100 ms decay, peak hold of 350 ms, and optional
  traffic-light theme.
- Frameless, always-on-top, draggable panel with adjustable background opacity
  from 0% to 100% (LEDs, text, and border remain opaque). Even at 0% the panel
  remains draggable.
- Optional **hide on mouse hover**: the panel fades out in 200 ms when the
  cursor passes over it and fades back in when the cursor leaves.
- DPI-aware UI (PerMonitorV2) with Windows visual styles; persisted sizes are
  logical (96 dpi) and scaled on app startup.
- Options for sensitivity, width, LED color, theme, peak hold, topmost, hide on
  hover, and startup with Windows; the hide-on-hover checkbox is below
  **Always on top** in the Options window.
- Tray icon, single instance, and persistent configuration in `GraphicEQ.ini`
  next to the `.exe`.
- One static `.exe`: no MinGW runtime DLLs, no network, no telemetry.

## Equalizer window (15-band graphic EQ)

When you click the **EQ button** at the top-left of the main panel (or select
**Equalizer** from the context menu), the equalizer window opens. This window
features a 15-band graphic equalizer with the following controls:

### Band sliders (one per frequency band)

- **3 to 19 bands** are supported; v1.3.0 defaults to **15 bands** logarithmically
  spaced between **25 Hz and 16 kHz**.
- Each band has a vertical slider with a draggable thumb that adjusts gain from
  **-12 dB** (down) to **+12 dB** (up). Zero dB is centered.
- **Drag the thumb** up or down to increase or decrease gain in real time.
- **Click directly on the slider track** to set the gain at that position.
- **Mouse wheel** over a band: rotates gain up/down in **0.5 dB** steps.
- **Double-click** on a band: resets that band to **0 dB** instantly.
- **Shift+double-click** or **rapid double-click**: also resets the band to 0 dB.
- The visual layout shows each band's frequency label (from the band plan) and
  the current gain value displayed below the slider.

### Device selection

- **Right-click the "Entrada" (Input) area** on the left side of the window: opens
  a device menu listing all available capture devices. Select `CABLE Input` (or
  another microphone/line-in) to capture audio for EQ processing.
- **Right-click the "Saída" (Output) area** on the right side: opens a device
  menu listing all available rendering devices. Select the physical output
  (speakers, headphones, etc.) where the processed audio will be played.
- If **VB-Cable is not detected**, enabling the EQ shows an informational dialog
  with instructions to install VB-Cable, set `CABLE Input` as Windows default
  output, and choose `CABLE Output` as the EQ input device.
- Device choices are saved in `GraphicEQ.ini` and persist between sessions.

### EQ ON/OFF toggle

- **Top button (EQ ON/OFF)**: engages or disengages the entire 15-band equalizer
  processing.
- When **EQ is ON**: the app captures `CABLE Output`, applies all 15 biquad filters
  with the current slider gains, and renders the processed signal to the selected
  physical output device. The main panel display switches to show the post-EQ
  signal.
- When **EQ is OFF**: the app reverts to default-loopback mode; the main panel
  shows the unprocessed standard output. All slider positions are preserved for
  instant recall when re-enabling.
- The button toggles state persistently (saved in `GraphicEQ.ini`).

### FLAT button

- **Bottom button (FLAT)**: resets **all 15 band gains to 0 dB** simultaneously.
- After pressing FLAT, the setting is saved to `GraphicEQ.ini` and the display
  updates immediately.
- Useful for quickly returning to a neutral response after experimenting with
  extreme gains.

### Clip indicator

- **Red LED** at the top-right of the equalizer window.
- Illuminates (and latches for ~1 s) when any band's gain causes clipping
  (output exceeds 0 dBFS).
- The latch holds the "CLIP" text visible for approximately 1 second after the
  clipping event stops, then fades.
- Helps identify if any slider is set too high for the current material.

### Status bar

- Top-center text shows current state: sample rates (capture vs render), whether
  EQ is enabled, device names, and any error messages (e.g., "VB-Cable not found").

### Keyboard support

- After clicking a band to focus it, **arrow keys** nudge the gain by **0.1 dB**,
  **Shift+arrow keys** nudge by **1 dB**.
- **Home/End** keys can reset focused band to +12 dB / -12 dB.
- **Esc** closes the equalizer window and returns to the main panel.

All slider gains, device selections, EQ ON/OFF state, and FLAT history are
persisted in `GraphicEQ.ini` next to the executable, and restored on the next
startup.

## Important

By default this program is a **visualizer**. It only reads the default Windows
output through WASAPI loopback and does not change the audio being played.

The equalizer is optional and requires a virtual cable. The expected routing is:

```
Windows (default output) -> CABLE Input -> CABLE Output -> Graphic EQ -> speakers
```

In this mode the app is no longer just a visualizer: it applies the 15 filters
and renders the result to the selected physical output device. The display uses
the post-EQ signal. Without the cable, EQ stays disabled and behavior is
identical to the 1.2.0 visualizer.

Loopback only receives data while audio is playing. When the player is paused,
the panel goes silent (expected behavior). Apps using exclusive mode or ASIO may
not be captured by shared loopback.

The downmix picks, per sample, the channel with the largest absolute value
(preserving sign). This avoids an out-of-phase stereo signal (L = -R) showing up
as silence.

## Usage

- **Drag** the panel with the left mouse button to move it.
- **Double-click** to open Options.
- **EQ button** at the top-left of the panel (or the menu) opens the equalizer.
- In the equalizer, drag sliders; double-click or use the mouse wheel to
  adjust/reset a band. `FLAT` resets all bands to 0 dB and `EQ ON/OFF` starts or
  stops processing.
- **Right-click** opens the menu: Options, Equalizer, Size, Always on top, About,
  Exit.
- The **tray icon** opens the same menu.
- `Alt+F4` exits.

Options are applied immediately. The **Save** button writes the `.ini`; closing
with `X` only hides the Options window. The program also saves when dragging,
resizing, or exiting.

## Build

Requirements on Linux/WSL:

- `x86_64-w64-mingw32-g++` (GCC 12 or newer)
- `x86_64-w64-mingw32-windres`
- `make`
- `python3` (optional; only for `make dist`)

```sh
make release  # release -> output/GraphicEQ.exe
make          # alias for the release build
make test     # runs host DSP tests
make dist     # packages en-US and pt-BR portable zips in output/
make clean    # removes build/ and output/
```

Manual GUI/WASAPI/DPI test checklist: `docs/SMOKE_TEST.md`.

The default build is release: `-O2 -DNDEBUG` and link with `-s` (no debug
symbols). The `Makefile` uses `-static`; without it the executable would depend
on `libstdc++-6.dll`, `libgcc_s_seh-1.dll`, and `libwinpthread-1.dll`. To check:

```sh
x86_64-w64-mingw32-objdump -p output/GraphicEQ.exe | grep "DLL Name"
```

Only system DLLs should appear (KERNEL32, USER32, GDI32, OLE32, COMCTL32,
COMdlg32, ADVAPI32, SHELL32, msvcrt).

The icon is generated with `tools/make_icon.py` (requires Pillow) and is already
versioned in `src/res/app.ico`; the build does not need Python. `make dist` uses
`tools/make_dist.py` (Python standard library only).

## Structure

```
src/main.cpp              entry point, single instance, Alt+F4
src/app/                  ids, global state, config, version
src/audio/capture.*       default-device WASAPI loopback
src/audio/engine.*        EQ engine: capture, queue, EQ, resampler, tap
src/audio/devices.*       WASAPI endpoint enumeration/selection
src/audio/wasapi_stream.* shared event-driven capture and render
src/dsp/                  FFT, band plan, analysis, envelope, 15-band EQ
src/gfx/render.*          GDI drawing and layered window
src/ui/                   main window, equalizer, options, menu, tray
src/res/                  icon, manifest, metadata, resource IDs
tests/dsp_test.cpp        host test (FFT/bands/envelope/scale)
tools/make_icon.py        icon generator
tools/make_dist.py        portable zip packager
docs/SMOKE_TEST.md        manual test checklist (Windows)
docs/screenshots/         README screenshots
```

## Configuration

`GraphicEQ.ini` lives next to the executable and uses the `[EQ]` section:

| Key | Default | Meaning |
| --- | --- | --- |
| `X`, `Y` | top-right corner | panel position |
| `W` | `520` | logical width in 96-dpi units (260-1300) |
| `Bands` | `15` | number of bands (3-19) |
| `Sensitivity` | `50` | sensitivity (0-100) |
| `Opacity` | `85` | panel background opacity (0-100%) |
| `Color` | `16770304` | LED base color (`COLORREF` decimal; default `0x00FFE500`) |
| `Traffic` | `0` | traffic-light theme (0/1) |
| `Peak` | `1` | show peak hold (0/1) |
| `Topmost` | `1` | always on top (0/1) |
| `HideOnHover` | `0` | hide panel when the mouse hovers over it (0/1) |
| `Startup` | `0` | start with Windows (0/1) |
| `EqEnabled` | `0` | equalizer enabled on startup (0/1) |
| `EqInput` | empty | capture endpoint ID (e.g. `CABLE Output`) |
| `EqOutput` | empty | physical render endpoint ID |
| `EqGain0`..`EqGain14` | `0` | per-band gain in tenths of dB (-1200 to 120) |

With `EqEnabled=1` and empty IDs, the app tries to select `CABLE Output` and the
default physical output automatically. Gains use tenths of dB to avoid
floating-point formatting issues in the `.ini`.

Autostart uses `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`.

## Versioning

`version.txt` is the source of truth. The version also appears in
`src/app/version.h` (`APP_VERSION`), `src/res/app.rc` metadata, and
`app.manifest`; `make` fails if version.txt, version.h, or app.rc diverge.

## References

- [`../graph-eq`](../graph-eq) — canonical Android DSP/UI behavior.
- [`../VU-LED-Windows`](../VU-LED-Windows) — Win32/WASAPI skeleton and GDI
  gotchas used as a base.
