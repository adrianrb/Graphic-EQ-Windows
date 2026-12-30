# Manual test — Graphic EQ 1.4.0

[Português (pt-BR)](SMOKE_TEST.pt-BR.md)

Host tests (`make test`) cover DSP, bands, envelope, scaling, sample conversion,
resampler, and the 15 biquads. The items below must be run on Windows with the
release `.exe`.

**Prerequisites:** Windows 10/11 x64, `GraphicEQ.exe` 1.4.0, an audio player,
and for DPI a monitor with a different scale than the primary (if possible).
For the equalizer: VB-Cable installed and `CABLE Input` set as the Windows
default output.

## Capture and device switching

- [ ] Open the app with the default output active and play music: LEDs react to the sound.
- [ ] Switch the default Windows output during playback (speaker ↔ headset).
- [ ] Confirm capture resumes in ~1 s without restarting the app.
- [ ] Pause the player: status becomes `NO AUDIO` after ~1.5 s and LEDs drop to zero.
- [ ] Disable all output devices and open the app: status shows `NO CAPTURE`, no hang;
      re-enable a device and confirm recovery.

## Downmix

- [ ] Play normal stereo and confirm the spectrum reacts.
- [ ] Play an out-of-phase stereo signal (L = -R): the graph **must not** go silent
      (downmix uses the channel with the largest absolute value).
- [ ] Repeat with mono output if the device allows it.

## Equalizer (with VB-Cable)

- [ ] Set `CABLE Input` as the default output and open the app; click the panel's
      **EQ** button: the equalizer window opens.
- [ ] Click **EQ OFF**; choose `CABLE Output` as input and speakers as output;
      confirm sound and reacting LEDs.
- [ ] Drag each slider: sound changes in real time, no clicks/pops.
- [ ] Double-click and mouse wheel: band resets/adjusts in 0.5 dB steps.
- [ ] `FLAT` resets all bands to 0 dB.
- [ ] Fine-tune sliders with keyboard: arrow keys nudge the selected band by 0.1 dB,
      shift+arrow keys nudge by 1 dB. Center-click or double-click rapidly resets
      the band to 0 dB.
- [ ] Save/load EQ presets via the menu: `Save EQ preset` / `Load EQ preset` stores/
      restores all 15 band gains to `.ini` for recall on next startup.
- [ ] `EQ ON/OFF` toggle: pressing the button engages/disengages the 15-band processing
      while preserving all slider positions for instant recall.
- [ ] High gains (+12 dB) do not distort beyond expected clipping; the **CLIP** LED
      lights for ~1 s.
- [ ] Close and reopen the app: gains, devices, and EQ state persist.
- [ ] Without VB-Cable (or with missing `CABLE Output`), enabling EQ shows a warning
      and the app keeps working as a visualizer.
- [ ] Change the physical output in the selector while EQ is on: audio continues on
      the new device.
- [ ] With EQ on, the display shows the post-EQ signal; when turned off, it returns
      to default-output loopback.

## DPI and multi-monitor

- [ ] Test at 100%, 150%, and 200%: text, LEDs, and border are sharp, no clipping.
- [ ] Move the panel between monitors with different DPIs: it keeps logical width and
      redraws at the monitor's physical size.
- [ ] Open Options at each scale: controls and fonts are usable, width slider stays
      within screen limits.
- [ ] With `W=520` in `.ini`, switch 100% ↔ 150% and restart: physical width follows
      scale, logical width remains 520.

## Opacity and rendering

- [ ] Opacity 0%: background invisible, LEDs/text/border visible.
- [ ] At 0% opacity, drag the panel by its body: it remains draggable.
- [ ] Opacity 100%: LEDs and peak have no black outline or transparent "holes".
- [ ] Toggle traffic-light and simple themes; confirm colors and white/colored peak.

## Hide on mouse hover

- [ ] Enable **Esconder ao passar o mouse** in Options: moving the cursor over the
      panel fades it out in ~200 ms; moving the cursor away fades it back in.
- [ ] If the cursor leaves during the fade-out, the panel returns smoothly without
      staying hidden.
- [ ] Dragging is not interrupted by the hover fade; the panel is clickable again
      when the option is unchecked.
- [ ] `HideOnHover` persists in `GraphicEQ.ini` across restarts.

## Start with Windows

- [ ] Enable **Start with Windows** and confirm
      `HKCU\Software\Microsoft\Windows\CurrentVersion\Run\GraphicEQ`.
- [ ] Disable it and confirm the value is removed.
- [ ] Deny access to the `Run` key via regedit permissions, try enabling, and confirm
      the checkbox reverts with a warning (the app must not lie in `.ini`).

## UI, persistence, and single instance

- [ ] Open a second instance: the existing window gets focus.
- [ ] Test double-click (Options), right-click (menu), tray, and `Alt+F4`.
- [ ] Change bands, sensitivity, color, peak, topmost, and opacity; close and reopen:
      values restored from `GraphicEQ.ini`.
- [ ] Drag the panel, exit, and reopen: position restored; if the monitor is gone,
      the window reappears visible.

## Portability and metadata

- [ ] Extract `GraphicEQ-1.4.0-win64-portable.zip` (en-US) or
      `GraphicEQ-1.4.0-win64-portable-pt_BR.zip` (pt-BR) to a clean folder and run it.
- [ ] Confirm it does not ask for MinGW DLLs and uses Windows visual styles.
- [ ] Check About and `.exe` properties show version 1.4.0.
- [ ] Test with an exclusive/ASIO app: expected behavior is that this app's audio is
      not captured.

## Quick regression

- [ ] Size menu (75%–250%) and min/max width still work.
- [ ] Resize/move leaves no desktop trails and does not lose opacity.
- [ ] CPU usage is stable when idle and while audio is playing.
