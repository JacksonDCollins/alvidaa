# Group 2: physical-input "No signal" hint and choice-type settings (2026-12-02)

Work on the 55A7KAU (`V0000.09.09O.P1015`) GPU build. Stock `hisenseUI` was
restored cleanly after each trial on the same boot.

## Physical-input "No signal" hint

### Stock behaviour
- `hisenseUI/static/js/sdk.js` (`ja()`) reads `kilby.sl2.vstr.source.input.name`
  (4-tuples `[id, status, rename, type]`) and computes `hasSignal = (status == "2")`.
- `system-ui/apps/live-tv/js/3931.js` waits 2 s after `currSourceHasSignal`
  turns false, shows a floating "No Signal" card that repositions every 5 s to
  prevent burn-in, and closes it immediately on signal return.
- A read-only model probe on 55A7KAU confirmed `kilby.sl2.i32.video.signal.status`
  (`i32`, `0..1`, `0` on unplugged `HDMI3`) alongside `kilby.sl2.vstr.source.input.name`.

### Native implementation
- `NativeModelService::source_signal()` reads `kilby.sl2.vstr.source.input.name`
  for the active input and also checks `kilby.sl2.i32.video.signal.status == 1`
  so live video (including tuner inputs) is never covered.
- `native_source::SignalTracker` (`native_source_signal.hpp`) debounces signal
  loss for 2 s, advances burn-in drift across a 9-position cycle every 5 s,
  hides immediately on signal recovery, and fails closed on transient RPC errors.
- While a physical input has signal, the launcher window stays hidden
  (`opacity = 0`) and `alvidaa::Shell` stays suspended (zero GPU/EGL surface
  held). When no signal persists for >= 2 s, `SourceOsd` resumes the shell in
  no-signal overlay mode, renders the dark drifting card, and raises window
  opacity to `255` without needing partial transparency over live video. Signal
  recovery drops back to `opacity = 0` and re-suspends the shell; Home restores
  the full launcher.

### TV verification (`fmtv-20261202T092217Z`, `--source-trial --source-input HDMI3`)
- Switched to unplugged `HDMI3` (`source-osd-transparent`, `mode: "opacity0"`).
- After 2 s on active `HDMI3`, fired `source-osd-no-signal` (`shown: true`) and
  rendered the overlay on GLES3 (`first_ms=24.57`).
- Injected Home at 5 s restored the full launcher (`source-osd-restored`) and
  passed `source-trial-verified` with clean `hisenseUI` recovery (`sameBoot: true`,
  `stageRemoved: true`).
- Owner interactive check (`fmtv-20261202T094853Z`) also confirmed the `No signal`
  card on unplugged `HDMI2`, discrete position stepping, and physical Home return.

## Choice-type Picture & Sound settings

### Stock behaviour and 55A7KAU model probe
A read-only loopback model probe on 55A7KAU (`V0000.09.09O.P1015`) plus verbatim
inspection of stock `system-ui/apps/setting/js/` (`app.js` modules `TF/z`, `wesS`,
`eGW/`, `+T8w` and chunks `7101.js`, `8696.js`, `8329.js`, `9969.js`, `7123.js`)
confirmed:

- **Picture Mode** reads `kilby.sl2.i32.video.enum.picture.adjustment` (`0..11`) and
  writes via action `kilby.sl2.action.video.set.picture.adjustment` with arguments
  `[value, "1", "1"]`. The choice labels depend on `kilby.sl2.i32.video.hdr.flag`
  (`0` SDR, `1` HDR, `2` Dolby Vision, `3` HDR10+).
- **Sound Mode** reads/writes `kilby.sl2.i32.sound.enum.adjust` (`0..5`: Standard,
  Speech, Late Night, Music, Theatre, Sports).
- **Additional Picture enums/toggles & sliders:** Colour intensity (`0..100`),
  Tint (`-50..50`), Colour temperature (`0..3`), Aspect ratio (`0..15`), Adaptive
  contrast (`0..3`), Noise reduction (`0..4`), MPEG noise reduction (`0..4`),
  Colour space (`0..1` on 55A7KAU, up to `5` on wider models), HDMI gamma (`0..9`),
  Overscan (`0..1`).
- **Hardware capability gates (fail closed):**
  - `kilby.sl2.i32.video.autodimming.video` exists (`0..4`), **but**
    `kilby.sl2.i32.video.local.dimming.supported` reads `0` on 55A7KAU.
    `NativeSettingsRpc::read()` gates `LocalDimming` on `supported != 0`, so
    55A7KAU reports `Unavailable` instead of exposing a dead control.
  - `kilby.sl2.i32.video.enum.low.blue.light.level` is gated on
    `kilby.sl2.i32.video.low.blue.light.flag` (`0` = unsupported, `1` = 3-option
    Off/On/Auto, `>= 2` = 5-option Off..Very High; reads `2` on 55A7KAU).
- **Additional Sound enums/toggles:** Digital audio output (`spdif.mode`, `0..6`),
  Digital audio delay (`spdif.delay.time`, `0..25`), Surround sound, Dialogue
  clarity, Bass boost, TruVolume, and HDMI eARC (`0..1` toggles).
- **Deliberately excluded:** `kilby.sl2.sound.dolby.atmos` (multi-effect DTS-VX
  mutual-exclusion logic in stock), `kilby.sl2.i32.sound.audio.out` (headphone
  path), and all Network, Bluetooth, Channels, Parental/PIN, and System controls.

### Native implementation
- `native_settings_contracts.hpp`: added the Picture/Sound contracts, ordered
  `PictureMode` at the top of Picture and `SoundMode` near the top of Sound, added
  `pictureSoundScalar()`, and admitted evidenced `Colour` (`0..100`) and `Tint`
  (`-50..50`) slider bounds in `scalarDomain()`.
- `native_settings_rpc.hpp`: populates stock-verified `Snapshot::choices` filtered
  to the model's live `[min, max]`, switches `PictureMode` choices by `hdr.flag`,
  and enforces the `local.dimming.supported` and `low.blue.light.flag` gates.
- `native_settings_adapter.hpp`: added a separate `pictureSoundScalarObservedWrites`
  qualification flag (default `false`; enabled in `native_replacement.cpp`),
  choices-aware revision bumping, and `StepType::Action` execution with
  `pollAction()`/`releaseAction()` and bounded readback settlement (2500 ms for
  actions, 1500 ms for numeric setters). Non-Picture/Sound contracts and all
  workflows remain refused.
- `native_settings_controller.hpp` and `alvidaa/shell.cpp`: resolve choice labels
  in `Screen::Items`, `Screen::Confirm`, and direct-step notices, and enable
  stock-style Left/Right immediate stepping on admitted Picture/Sound rows.

### TV verification
- Automated `--settings-trial` (`fmtv-20261202T094018Z`) passed with clean stock
  recovery (`sameBoot: true`, `stageRemoved: true`).
- Owner interactive physical-remote check (`fmtv-20261202T094853Z`) confirmed
  Picture Mode, Sound Mode, Picture/Sound choices & toggles, and `Local dimming`
  reporting `Unavailable`, all working as intended, with clean watchdog recovery
  back to stock `hisenseUI` on the same boot.

