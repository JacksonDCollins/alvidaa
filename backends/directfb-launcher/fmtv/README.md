# Native Free My TV presentation

This is a DirectFB/CPU renderer, not a WebView. `controller.cjs` and `scene.cjs`
produce bounded display commands; `raster.c` uses FreeType/HarfBuzz and
`present.c` writes the owned DirectFB surface. The emulator compiles those same
C files and uses the existing shared native session controller.

## Host preview

```sh
node backends/directfb-launcher/emulator/cli.cjs --port 8778
# Open http://127.0.0.1:8778
```

The preview now defaults to Free My TV. `--legacy` selects the old six-tile
renderer. `--state DIRECTORY` selects a private preference directory;
`--assets DIRECTORY` reuses prepared assets. Preferences otherwise live under
`$XDG_STATE_HOME/alvidaa/fmtv` (or `~/.local/state/alvidaa/fmtv`). Networking is
**off by default**; `--feeds` explicitly enables the bounded public-feed adapter.
Plex is a local stand-in in the emulator, not the real TV application.

Build prerequisites are a C/C++ compiler, pkg-config, FreeType, HarfBuzz, Go,
`rsvg-convert`, and the Noto Devanagari/Thai fonts and license. The current asset
builder uses the Arch-style `/usr/share/fonts/noto/` and
`/usr/share/licenses/noto-fonts/LICENSE` paths. It also requires the pinned CJK
font and license in `~/.cache/alvidaa/fmtv-fonts/`, or `FMTV_CJK_FONT_DIR`:

- `NotoSansCJKsc-Regular.otf`, Noto CJK release `Sans2.004`:
  `2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`
- `OFL-CJK.txt`, the same release's root `LICENSE`:
  `6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2`

The builder verifies the retained upstream manifest and CJK pins, copies all
notices, compiles the image converter and records generated asset hashes.
It does not download fonts silently. The snapshot is unchanged.

## Data, storage and ownership

- Pinned original translations cover English and 24 additional languages.
  Build-time locale tables and tested cardinal rules avoid dependence on TV
  ICU. Variable Inter weights, script fallback and HarfBuzz language selection
  are native, including Devanagari, Thai and CJK.
- The existing bounded feed engine supplies recommendations, weather, quotes,
  date and price formatting. Network credentials stay out of controller views
  and scene packets. Public artwork uses the existing HTTPS allowlist.
- Preferences use private, bounded, no-follow reads and atomic writes, with
  conflict detection. An invalid preference file is preserved, not reset.
  Public feed caches are separate from preferences.
- Static fonts/assets and writable scene/artwork directories are separate.
  Image conversion is bounded, cancellable and parent-death guarded. Pause
  stops UI timers/feeds and aborts image work; app duration remains unlimited.
- A displayed-frame revision protects emulator pointer input against pending
  scene changes. UI metadata never grants an action capability.

## Firmware integration boundary

The optional ARM build uses `ALVIDAA_FMTV` and
`--replacement-fmtv-session`. It preserves the existing model service,
consent/resource gates and owned release/return state machine. This candidate
has **not** replaced the accepted trial executable.

`native_ui_service.cjs` exports `NativeUI(send, options)`. A supervisor must
prepare the immutable asset tree and private writable directories, await
`start()` before starting the native owner, forward native receipts through
`handle()`, and call `close()` during its existing owned teardown. `send` uses
the existing native command channel, not a public socket. Unexpected worker
loss cancels the native session; it does not start another launcher.

The firmware owner expects inherited read-only directory descriptors:

- **9:** root-owned static assets, not writable by the UI worker;
- **10:** private scene/artwork directory, accessible to UID 311.

The supervisor validates every static asset hash and ownership before starting
the worker. On the TV, the worker drops to UID/GID 311 with no supplementary
groups and checks its effective, permitted and ambient capabilities are zero.
Only an owned native OK press grants a short-lived, one-use `ui-select` token.
The firmware adapter currently permits only the qualified Plex identity `42`.
Inputs, other apps and advanced TV settings remain explicitly unavailable
unless separately qualified; there is no stock-Home fallback.

The private TV supervisor's RAM-only package staging and FD wiring now passed
an actual UI-only trial and two owned Plex round trips. The pre-takeover reserve
was recalibrated to 64 MiB from measurements; post-stock and pre-Plex checks
retain 192 MiB plus staging allowances. Stock was restored on the same boot and
temporary files removed. Full visual parity and sustained performance remain
open. See [finding 91](../../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/91-native-ui-memory-calibration-and-plex.md).
No persistent startup, reboot, PIN/profile or playback acceptance is implied.

## Binary protocols and tests

`FMTV2` scenes have an eight-byte magic, 32-bit command count and 32-bit frame
revision, followed by bounded records. Operations are rectangles, shaped text,
images and a locale tag. Limits: 128 KiB, 512 commands, 2048 UTF-8 bytes per
string and a per-frame work budget. Images use `FRA1`, dimensions and
little-endian straight-alpha ARGB. The rasterizer interpolates premultiplied
samples, preserves logo aspect ratios and crops/rounds artwork.

```sh
node --test backends/directfb-launcher/*.test.cjs backends/directfb-launcher/emulator/*.test.cjs
python3 -m unittest discover -s backends/directfb-launcher -p 'test_*.py'
(cd backends/directfb-launcher/fmtv/image && go test ./...)
```

Tests exercise all 25 settings catalogues through the actual C renderer,
malformed/over-budget scenes, image pixels, pointer revisions, persistence,
download cancellation, two emulator Plex cycles and owned-gesture replay
rejection. See [the port checklist](../FREE-MY-TV-PORT.md) for the remaining
acceptance work rather than treating successful compilation as full parity.
