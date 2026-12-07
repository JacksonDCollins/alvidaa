# Deskbox native Home (`deskbox-home`)

A console-style lane-3 Home. Like the other variants it replaces only the
`/Launcher` route component; the route swap, the SDK adapter, the
install/rollback machinery and the switch script are the shared ones.

Verified on one unit: **43Q60QUV, `V0000.09.60L.Q0623`** (the ID the firmware
reports for the unit sold as 43Q6QV; operation-ui stock
bundle sha256 `5c9e0aea…720d3`, the same bundle and switch script as the
`65a85qevs` profile). Everything else below is tested in the VM harness only.

## Files

| File | Role |
| --- | --- |
| `deskbox-home.js` | the component; sets `root.AlvidaaNativeComponent`, factory `variant = "deskbox-home"` |
| `build-native-deskbox-home.cjs` | builder: `build(stockFile, output, expect)`, `PARTS`, marker `ALVIDAA_DESKBOX_NATIVE_HOME_V1` |
| `native-home-deskbox.test.cjs` | load-time and behaviour smoke test (fake SDK, no vendor code) |
| `variants.json` | the `deskbox-home` entry |

Parts: `native-platform-75u8qtuk.js` (apps, inputs, launch, settings),
`deskbox-home.js`, `native-entry.js`.

## What is on screen

Fixed 1920×1080 design, scaled to `innerWidth` with one `transform`.

| Zone | Content |
| --- | --- |
| top bar, 72px | status (`Connected`, or the last error/toast), the TV model, and the clock + date centered on the screen |
| upper zone | the wallpaper; nothing else |
| apps row | favorites (first 11 apps when none are pinned): 11 visible 148×148 cards, gap 14; the focused card grows with `scale(1.18)` from the bottom center and its name shows above it |
| dock | 4 visible 427px cards, gap 20: physical inputs that have a signal (with a `Signal` badge), then All Apps, Inputs (HDMI / TV), TV Settings, Wallpaper, Remote Keys |
| chevrons | 32px from each screen edge when cards are hidden left/right (apps row, dock, wallpaper picker) |

Both rows share one stage: 76px side margins, 1768px usable width
(11 × 148 + 10 × 14 = 4 × 427 + 3 × 20 = 1768).

Overlays (all opaque, no blur):

- **All Apps:** 6 × 5 grid on the same stage. Only the visible rows plus one
  margin row are rendered (keyed cells on a `translateY` track inside a clipped
  viewport); the margin row is added 250ms after the first paint. Up from the
  first row focuses a *Favorite / Remove* button.
- **Inputs:** TV, HDMI and AV ports; OK switches.
- **Wallpaper:** bottom panel with live preview above it. Six offline
  wallpapers (Dynamic, Emerald Carbon, Midnight Blue, Emerald Aurora, Deep
  Crimson, Pure OLED Black) plus local images. *Dynamic* tints with the focused
  item, applied once the focus rests 120ms. Thumbnails are drawn at thumbnail
  size; cached image data is released when the panel closes.
- **Remote Keys:** shows the keyCode and KEYMAP name of any button live, and
  binds a key to `toggle_favorite`, `open_library`, `open_inputs`,
  `open_settings` or `open_quick`. The same key again unbinds it. Arrows, OK,
  Back/Exit, Home, power and volume cannot be bound.

## Model and language

Both are read once when the factory runs, every lookup guarded:

- **Model:** `_V_SDK_.biz.hisfactory.getProductType()`, the getter the stock
  launcher's own `getModelName()` wraps. Missing, empty or throwing: `VIDAA TV`.
- **Language:** `_V_SDK_.biz.language.getCurrentLanguageInfoState().value.code`
  (ISO 639-2, e.g. `eng`, `por`; the stock launcher reads the same state), then
  `sdk.i18n`, then `navigator.language`. The first code found decides:
  Portuguese (`por`, `pt`, `pt-BR`) uses pt-BR, anything else uses English.
  All UI text, weekday/month names and the date format come from the
  `STRINGS` table; both languages carry the same keys (the test checks this).

Checked on the TV: `getProductType()` returns `43Q60QUV` on the unit sold as
43Q6QV, and the top bar shows that string.

## Keys

- Keys are consumed in `sdk.key.beforeKeydownDispatch` (returning `false`
  stops that one dispatch) and only for keys the Home handles: arrows and OK,
  Back/Exit with an overlay open, and user bindings. Their key-up is consumed
  too. A window capture listener only logs (`deskbox.keylog`, last 15 keys) and
  calls `preventDefault` on keys already consumed.
- Volume, mute, channel, power, Home, INFO and SOURCE always pass to the system.
- Auto-repeat is ignored for OK and toggles, so one press is one action.
- **3-line key** (`MENU_SRC` 409, `TOOLS`/`SETTINGS` 567): the system handler
  ignores it on the launcher, so the Home pushes the stock quick-settings route
  `/<MODULE_ROUTE_MAP.setting>/setting/quickSetting?vk=T` itself, after adding
  `/\/setting\/quickSetting$/` to the Launcher route's `meta.coveredBy` so the
  bar renders as a cover over the Home. First focus goes to the bar's first
  entry through its list's `focus2(0)` (fallback: three Left key events). If the
  route is not registered, the full Settings page opens instead. A user binding
  on 409/567 takes precedence.
- **TV Settings:** `me.req("setting").open("settings")`; only if that throws or
  rejects, `open("settings", { from: CMDMETHOD.MAINMENU, vk: "T" })`.
- A backdrop `div#deskbox-backdrop` (first child of `body`, outside the router
  views) shows the saved wallpaper while a setting page sits over the Home. It
  never shows over live TV or HDMI.

## Storage

`sdk.storage` (launcher prefix), `deskbox.*` keys only:

| Key | Value |
| --- | --- |
| `deskbox.favorites` | array of app ids |
| `deskbox.keymap.custom` | JSON `{ keyCode: action }` |
| `deskbox.wallpaper` | built-in id, `file:<name>` or `custom:<value>` |
| `deskbox.wallpaper.custom` | optional URL (`http(s)`/`data:`) or `/var/...` path, or a list of them |
| `deskbox.keylog` | diagnostics, last 15 `{ t, keyCode, code, name }` |

## Custom wallpapers

Put `.jpg`, `.jpeg` or `.png` files in `/var/local/alvidaa/wallpapers/`.

- Listed with `_V_SDK_.biz.file.getFilelist("local/alvidaa/wallpapers", 8)`
  (root 8 is `/var`; absolute paths fail) and read with `readWithBase64` into a
  data URL (`file://` does not render in the engine).
- Up to 12 images, about 9MB each. An unreadable image shows *Image
  unavailable* and the Dynamic background.
- SystemUI must be able to enter the directory: `/var/local/alvidaa` needs the
  execute bit for others (e.g. `711`).

## Engine constraints

Found on the 43Q60QUV engine (Cobalt, operation-ui):

- No `<svg>`, `<canvas>`, SVG data URLs or SDK icon fonts; icons are divs,
  borders and CSS gradients.
- `box-sizing` is ignored (sizes are content-box), `right:` is ignored on flex
  boxes, `clip-path` is ignored.
- Of a multi-gradient `background`, only the first radial layer rendered, so
  each layer is its own div.
- Transitions only on `transform` and `opacity` (150ms ease-out). The focused
  card grows by `transform`, never by width, so focus moves do not reflow.
- Every top-level render node has a fixed `key`. Unkeyed, Vue patched the
  rotated chevron element into a dock card, which then animated from
  `rotate(45deg)`.
- `sdk.datetime.getLocalDate()` applied the time-zone offset twice; the clock
  uses `new Date()`.

## Install and rollback

Use the shared installer. The 43Q60QUV runs the same stock bundle and the same
`switch-home-65a85qevs.sh` as the `65a85qevs` profile, but `verified` names the
43Q60QUV, so the gate needs `--force` until a `43q60quv` model profile exists:

```sh
node tools/launcher-host/native-install.cjs install deskbox-home --model 65a85qevs --host <tv-ip> --force
node tools/launcher-host/native-install.cjs rollback --model 65a85qevs --host <tv-ip>
```

Building by hand (output must stay under `firmware/` or `/tmp/`):

```sh
node tools/launcher-host/build-native-deskbox-home.cjs firmware/65a85qevs/operationui/apps/launcher/js/app.js /tmp/deskbox-candidate.js
```

The default expected sha256 is the verified bundle; pass a third argument for
another one.

## Tests

```sh
node tools/launcher-host/native-home-deskbox.test.cjs
node --test tools/launcher-host/native-install.test.cjs
```

The smoke test covers shelf and dock geometry, D-pad and system-key
pass-through, the SDK dispatch hook, quick-bar route and `coveredBy`, its first
focus and fallback, favorites, key bindings, wallpapers (built-in, local files,
custom values, release on close), the backdrop, the library virtualization,
the tint debounce, stable keys, `deskbox.*`-only storage, model and language
detection (English default, pt-BR) and source rules (no SVG/canvas/blur, no
`getLocalDate`, transitions only on transform/opacity).

## Measured on the 43Q60QUV

In-engine harness, time from action to the second `requestAnimationFrame`
after `$nextTick` (includes up to one frame of wait). Navigation calls
`handleKey`, because injected keys do not reach the component.

| Measure (ms, median where several samples) | Result |
| --- | --- |
| Home first paint (`data()` to frame) | 325 |
| Open All Apps, first / median of 4 | 192 / 144 |
| Scroll one library row, median of 10 | 64 |
| Open Wallpaper, first time | 89 |
| Apps-row step, 20 steps (mean / median / max) | 40.9 / 38.7 / 70 |

Memory over 10 open/close cycles of All Apps and of Wallpaper: SystemUI GPU
memory returns to baseline (57.2 → 78.3 → 58.3 MiB), RSS 182.4 → 211.1 →
190.7 MiB 10 s later.

## Not verified

- Every key on the physical remote; key injection does not reach operation-ui,
  so arrows, OK and bindings are covered by the harness and on-screen states.
- The quick bar opened by the physical 3-line key outside the launcher (live
  TV) after it was opened from the Home.
- Any model or firmware other than the 43Q60QUV build above.
