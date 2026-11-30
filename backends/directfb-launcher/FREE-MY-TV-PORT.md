# Free My TV → native DirectFB port

Requested scope: full feature port, using the existing source snapshot, not a
new upstream checkout. This document is an implementation checklist, **not a
claim that the port is finished**.

## Source and reuse

- `felipericardo/tv-launcher`, revision
  `f2d984c51edca1544e39f2d44cdf86b75b0b6703`.
- Existing source: `../../tools/launcher-host/third-party/free-my-tv/upstream/`.
  All 57 manifest entries verified on starting this port; 1250031 bytes total.
- MIT upstream attribution: [existing notice and license](../../tools/launcher-host/third-party/free-my-tv/README.md).
  Inter is OFL; Material Symbols are Apache-licensed. Preserve those notices in
  any future packaged native assets. Do not modify the pinned source.
- There are 24 translated catalogues, plus English. Native text must support
  their scripts; the prototype's uppercase bitmap font is not a substitute.
- Earlier web/native adaptations are references and reusable data/validation
  code, not evidence that equivalent DirectFB features work.

## Feature contract

| Feature | Native work required | Acceptance |
| --- | --- | --- |
| For You header, Explore/Movies/Shows | Focus-selects-tab behavior, three picks, loading/offline states | Compare with pinned source at fixed data/time |
| App shelf | Actual catalog, icon treatment, horizontal scrolling, stable IDs | Reordering must not change which app launches |
| Shelf editor | Toggle inclusion, reorder selected app, restore focus | Persist only owned preferences |
| All Apps | Five-column grid, boundaries and scrolling | Remote and pointer tests |
| Drawer | Inputs, shortcuts, weather, prices | Disconnected inputs and unavailable actions explicit |
| Home Settings | Language, temperature, theme, weather/quotes, per-coin toggles | Same defaults and disabled-row behavior as source |
| Localization | Original strings, plurals, date/time formatting | All catalogues; native font/shaping acceptance |
| Theme/backdrop | Auto/light/dark, sunrise/sunset behavior, artwork | Visual comparison, not approximate labels |
| Clock/no-picks mode | Localized clock/date with no network dependency | Fixed-time screenshots and offline use |
| Live content | Reuse bounded fetch/cache/image components where valid | No API keys in UI/scene messages; no arbitrary URL proxy |
| Screensaver | Idle lifecycle, available photos/clock, wake consumes input | Never overrides native sleep/protection policies |
| Preferences/migration | Owned, bounded atomic storage; existing choices retained | No clearing unrelated origin data or vendor settings |
| Native actions | App/input/settings adapters with explicit capabilities | Preserve consent, PIN, hotel and resource policies |
| App lifecycle | Same C/C++ owned release/return controller | Existing Plex round-trip tests remain green |

Advanced VIDAA picture/audio/network settings are not supplied by upstream Free
My TV. They require separate native integration; an attractive panel with guessed
hardware writes is not a port. Until qualified, actions must report unavailable,
not silently open stock Home.

## Implementation boundaries

1. Port the source's UI state and preferences independently of DOM/CSS. Reuse its
   pure localization code with verified source hashes rather than retranslating
   or substituting a small English-only list.
2. Render the interface through the native DirectFB window. No WebView, browser,
   screenshot streaming or stock `hisenseUI` dependency qualifies as this port.
   The shared software DirectFB emulator remains the offline rendering target.
3. Keep scene/display data separate from action authority. A tile, image URL or
   content record cannot authorize a native app/source/settings operation.
4. Reuse the current native lifecycle unchanged until the new UI can demonstrate
   the same release, activation, exit correlation and fresh reacquisition.
5. Add native typography, image assets and every panel before claiming visual
   parity. Preserve measured memory/storage floors and bounded asset processing.

## Current checkpoint

The controller is now connected to native C presentation and the visible
emulator. See [the implementation/preview guide](fmtv/README.md).

- `scene.cjs`, `raster.c` and `present.c` implement the home, drawer, app grid,
  settings, language and shelf-edit screens, clock, artwork and screensaver.
  FreeType/HarfBuzz provide variable typography, shaping and script fallback.
  Images preserve aspect ratios and use alpha-correct interpolation.
- Pinned catalogue files remain unchanged. In-memory date/number formatting
  hooks use generated locale tables; cardinal rules avoid the TV's missing ICU.
  All 25 settings catalogues render with zero missing glyphs in native tests.
- `runtime.cjs` connects the bounded existing feed engine, geometry-nearest
  focus, displayed-frame-checked pointer input, owned preferences, cached feeds,
  cancellable public artwork and idle lifecycle. Networking is opt-in.
- Static asset validation is separate from writable scene/cache storage.
  `native_ui_service.cjs` and `native_ui_gate.hpp` provide the worker/owner
  boundary: the worker cannot mint an owned native OK gesture or bypass Plex
  admission. Native actions remain explicitly capability-gated.
- The public suite passed 172 JavaScript tests and 20 native tests; the Go image
  decoder tests also passed. Tests include two shared-controller emulator Plex
  round trips, gesture replay rejection, every-minute screensaver geometry,
  malformed scenes, actual image pixels, persistence and download cancellation.
- A separate ARM UI candidate builds. The accepted six-tile trial executable,
  its two-cycle real-Plex evidence and TV startup configuration remain unchanged.

### Supervised trial preparation and resource gate

The complete ARM package now passes a packaged-worker startup check. The
private trial harness has RAM-only source/asset staging, directory FDs 9/10,
bounded upload, and owned-worker/package cleanup integrated with restoration.
The authorized UI-only attempt stopped at the unchanged memory admission floor,
before creating a stage or touching stock Home. Subsequent read-only checks
confirmed unchanged stock identity/startup, no override and no RAM stage.
See [finding 90](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/90-native-ui-trial-resource-admission.md).
That blocker was subsequently resolved with an operator-authorized, measured
64 MiB pre-takeover reserve; post-stock and pre-Plex checks remain at 192 MiB
with additional staging allowances. UI-only trial `20261115T110937Z` and two-cycle
Plex trial `20261115T111217Z` passed on the TV: three renderer lifetimes/releases,
owned launcher generations 2 and 3, inspected screenshots, zero trial errors,
and same-boot stock restoration with complete stage removal.
See [finding 91](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/91-native-ui-memory-calibration-and-plex.md).

### Offline implementation delivery

The operator requested implementation rather than more visual-comparison work,
and selected offline-only delivery. The remaining native rendering features are
now implemented: photo crossfade/zoom/pan, gradients, measured text alignment,
drawer icons, shelf viewport preservation, branded app sheets and widget layout.
A separate ARM executable and a complete 151-file offline bundle were produced;
the earlier hardware-qualified binaries were preserved. See
[finding 93](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/93-native-ui-offline-feature-build.md).

Run the current implementation locally:

```sh
node backends/directfb-launcher/emulator/cli.cjs --port 8778
```

### Device work deferred by the offline-only choice

- Extend the successful native UI/Plex trials with long-duration memory and
  font/image performance measurements; two bounded cycles do not establish
  sustained behavior across every screen and language.
- Qualify additional app/input/TV-settings adapters rather than guessing their
  policies. Physical remote, profile/PIN/playback and persistent startup remain
  outside the accepted milestone and need their previously deferred consent.

These deferred device activities do not block the offline build. They are not
claimed complete, and unqualified TV actions remain disabled.
