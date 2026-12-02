# Group 2: remote control hot keys (2026-12-02)

Work on the 55A7KAU (`V0000.09.09O.P1015`) GPU build.

## Live key & APM capture (`fmtv-20261202T100325Z`)

Before wiring handlers, every physical button on the 55A7KAU remote was pressed
once during an owned interactive session while stock `hisenseUI` was stopped:

1. **APM does not hijack focus for dedicated app buttons when `launcher` is focused.**
   In `/usr/local/etc/apm/application-config-eu-au.ini`, `[launcher]` has
   `key_priority = 25000` and `receive_focus = true`, and `/usr/local/etc/apm/app_key_map.ini`
   does not restrict it. Every dedicated app button arrived directly in
   `TrialApplication::onKeyEvent` (`DIET_KEYPRESS` / `DIET_KEYRELEASE`) with zero
   `focus-lost` events.
2. **All captured symbols match `/usr/local/etc/apm/application-config-eu-au.ini` `[appHotkey]`:**
   - `0xF068` (`DIKS_SOURCE`) — Input / Source
   - `0xF012` (`DIKS_MENU`) — Settings / Menu
   - Dedicated app buttons observed live:
     - `0xF081` → `"1"` (Netflix)
     - `0xF099` → `"2"` (Prime Video)
     - `0xF082` → `"3"` (YouTube)
     - `0xF0E0` → `"47"` (Deezer)
     - `0xFA03` → `"216"` (Tubi)
     - `0xFA09` → `"101"` (Stan)
     - `0xFA0A` → `"225"` (ABC iview)
     - `0xFA16` → `"291"` (Kayo)
     - `0xFA1A` → `"295"` (Disney+)
     - `0xFA7C` → `"284"` (VIDAA+)
     - `0xFA7E` → `"233"` (Kidoodle)
     - `0xFB0A` → `"1456"` (Binge)
   - Holding a button sets DirectFB's `DIEF_REPEAT` bit (`0x400`, observed as
     `flags = 1785 = 761 | 0x400`).
3. **Volume + / Volume - / Mute under CEC/eARC audio:**
   With an eARC soundbar connected, `systemserver` intercepts `DIKS_VOLUME_UP`
   (`0xF04C`), `DIKS_VOLUME_DOWN` (`0xF04D`), and `DIKS_MUTE` (`0xF04E`) before
   `onKeyEvent`, routes them to the soundbar, and sends `notifyAppEventMessage`
   with `type = "CECVolKey"` (`status = "VOL_UP"` / `"VOL_DOWN"`). Stock
   `system-ui/apps/volume-bar/js/app.js` only updates the OSD on `CECVolKey` and
   does not write TV speaker volume; when internal speakers are active and key
   events reach the UI, it writes `kilby.sl2.i32.sound.main.volume` /
   `kilby.sl2.i32.sound.main.mute`.

## Native implementation

- **`backends/directfb-launcher/native_hotkeys.hpp`**: explicit DirectFB hex
  lookup table covering Source, Settings/Menu/Setup, Picture, Sound,
  Volume+/Volume-/Mute, all 12 live-captured app buttons, plus the remaining
  standard `[appHotkey]` entries from `application-config-eu-au.ini`.
- **`backends/directfb-launcher/native_ui_gate.hpp`**: added
  `NativeUiGate::observe_hotkey(generation, now)` issuing a single-use,
  generation-bound, 1500 ms token for physical app hotkey dispatches (leaving
  `observe()` unchanged).
- **`backends/directfb-launcher/native_settings_controller.hpp`**: added
  `Controller::stepContract(Contract, direction)` restricted to `Volume` and
  `Mute` so remote volume/mute keys step through the qualified adapter without
  navigating away from the current page.
- **`backends/directfb-launcher/alvidaa/shell.{hpp,cpp}` & `c_api.{h,cpp}`**:
  added `Shell::hotkey()` and `Shell::notifyText()`:
  - `Source`: jumps to the Home Dock, or cycles inputs when already on Dock.
  - `Settings`: opens TV Settings (or toggles back to Dock from top-level
    Categories).
  - `Picture` / `Sound`: opens TV Settings directly into that category.
  - `VolumeUp` / `VolumeDown` / `Mute`: steps via `stepContract` and toasts the
    confirmed device value.
  - `App`: checks whether the app ID is in the live installed catalog; if not
    installed, displays `"<App> is not installed"` with zero launch action;
    otherwise launches through `Action::Launch` with `physical = true`.
- **`backends/directfb-launcher/native_replacement.cpp`**:
  - Routes hotkeys from both APM (`onKeyEvent`) and DirectFB (`input`) through
    a bounded queue with 500 ms cross-path deduplication and `DIEF_REPEAT`
    (`0x400`) filtering on non-volume keys.
  - Extends `source_home_key` into `source_overlay_key` so Source, Settings,
    Picture, Sound, and App hotkeys wake cleanly from a physical input and then
    dispatch once the launcher resumes drawing.
  - Latches `CECVolKey` events in `notifyAppEventMessage` into a non-mutating
    `Volume +` / `Volume -` toast.
  - Keeps `navigation_only`, `plex_trial`, `settings_trial`, `source_trial`,
    and `journey_trial` completely isolated from hotkey dispatch.

## Verification status

- **Hardware capture verified:** live key delivery, exact symbols, `0x400`
  repeat flag, non-hijack APM routing, and CEC soundbar volume interception
  (`fmtv-20261202T100325Z`, clean same-boot stock recovery).
- **Host tests & build verified:** `test_native_hotkeys.py`,
  `test_native_ui_gate.py`, `test_native_replacement.py`, full `test_native_*.py`
  suite, `./scripts/check.sh`, and ARMv7 cross-compile (`alvidaa-gpu-armv7`)
  all pass.
- **Deferred (backlog in `TODO.md`):** end-to-end live physical-remote test of
  the wired hotkey handlers on 55A7KAU (Source cycling, Settings toggle,
  installed/uninstalled app buttons, `CECVolKey` toast, and wake-from-input).
