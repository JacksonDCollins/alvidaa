# Native UI: offline source comparisons and parity corrections

These are host-side findings following [the temporary hardware qualification](91-native-ui-memory-calibration-and-plex.md), not another TV trial or full-port acceptance. The pinned upstream snapshot is unchanged.

## Bugs found and corrected

- Auto theme parsed numeric sunrise/sunset timestamps as strings, ignoring real forecast times. A differential test now compares the archived `isNight` function with native layout throughout the day, for every theme.
- The idle saver could activate over sheets. Apps, settings, shelf editing and language selection now exclude activation; the drawer does not. The threshold is strictly greater than five minutes.
- Saver photos used an epoch-relative 20-second rotation rather than the archived entry-relative 12-second cadence. Eligible installed-app artwork is now snapshotted on entry and remains stable through feed changes. Wake consumes the dismissal input and clears the snapshot; clock-only sessions do not advance the photo sequence.
- The weather drawer omitted individual hourly forecast times, icons and temperatures. Six hours, the current icon and localized sunrise/sunset labels now have coverage, including English, German and Japanese.
- Static reference/native images exposed square shelf tiles and an extra AM/PM suffix on the main clock. Shelf geometry now uses the archived 16:9 sizing, 48px gaps, 1.2 focused scale and 560px drawer translation. The main clock uses `format|h:mm`.
- Sheet focus incorrectly inverted text onto opaque white. It now uses the archived translucent white highlight. Toggle tracks/knobs use the source dimensions and colors.

## Reproduce the comparison

```sh
node backends/directfb-launcher/fmtv/compare.cjs
node --test backends/directfb-launcher/fmtv*.test.cjs
```

The comparison requires Chromium and the normal native emulator/font build prerequisites. It creates a fresh temporary directory (or accepts a new output-directory argument), checks host reserves, and generates reference PNG/native BMP pairs for home, night, drawer, settings, apps, language, shelf editing and saver.

The reference is the archived browser page, with a fixed clock and synthetic desktop app/input catalog. Native frames come from the actual shared C renderer, using that catalog. Chromium is **only the reference viewer**, not a replacement implementation. External name resolution is blocked, feed requests are stubbed, and no TV or credentials are read. A successful run means frames were produced with readiness checks—not that their pixels match.

Eight pairs were produced successfully after these corrections. Validation passed: 179 public JavaScript tests (including the added sheet-focus/toggle regression), 20 native tests, Go decoder tests, repository checks and whitespace checks. These results do not establish pixel parity or hardware qualification of the changed presentation.

## Still open

This comparison currently covers empty-feed/static states, not populated artwork parity. Populated drawer commands have separate tests. Native sheet typography/spacing, exact text alignment, gradients/shadows and saver presentation still differ. Photo crossfade/zoom/pan, sustained hardware resource behavior, all-language hardware acceptance and unqualified device actions are not accepted by this evidence. The earlier hardware-qualified candidate is not silently upgraded by these host source edits.

No TV interruption, persistent installation, startup modification, wake, reboot, profile selection or playback was performed for this work.
