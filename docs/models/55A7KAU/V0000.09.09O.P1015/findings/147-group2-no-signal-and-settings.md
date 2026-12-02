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
