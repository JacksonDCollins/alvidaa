# DirectFB native launcher (experimental — replacing `hisenseUI`)

**Status:** Draft / seeking collaboration. Verified in supervised host-started
sessions on **55A7KAU (`V0000.09.09O.P1015`, MTK9602 / ARMv7)** at
`candidate023`. Nothing is installed permanently on the TV; stock `hisenseUI`
is restored on the same boot when a session stops.

## Why a DirectFB backend?

Lanes 1–3 keep stock `hisenseUI` (or Cobalt) running as the UI host. This
prototype explores a **direct C/C++ DirectFB launcher** that runs as UID 311
with `hisenseUI` stopped, talking straight to the TV's existing DirectFB/Fusion
graphics layer and native model/APM services — no browser, no DOM, no Vue
runtime.

It implements the `alvidaa` Home layout (inputs dock, second view, 7-column
Apps grid, Home settings, scalar TV settings) in C++ (`backends/directfb-launcher/alvidaa/`)
using the same visual design as `tools/launcher-host/native-alvidaa.js`.

![DirectFB native alvidaa launcher dock rendered by the C/C++ software TV emulator](../img/directfb-launcher-dock.png)

## Try the runnable example locally (no TV required)

Requirements on Linux:
- **Minimal demo (`demo.cjs` / `cli.cjs --legacy`):** Node.js 20+, `cc` (C11), `c++` (C++11).
- **Full native alvidaa UI (`cli.cjs`):** add `pkg-config`, `freetype2` and `harfbuzz` dev headers, `go` (1.23+, stdlib only), and `rsvg-convert` (`librsvg`).
  - Debian/Ubuntu: `sudo apt install build-essential pkg-config libfreetype-dev libharfbuzz-dev golang librsvg2-bin`
  - Arch: `sudo pacman -S base-devel pkgconf freetype2 harfbuzz go librsvg`
  - Fonts: the pinned `Inter` font is already in the repo; Noto Devanagari/Thai and CJK fallback fonts are optional and picked up automatically if installed.

```sh
# 1. Headless end-to-end launcher -> app stand-in -> launcher cycle (Node + C/C++ only):
node backends/directfb-launcher/emulator/demo.cjs

# 2. Interactive browser-viewed software TV running the C++ alvidaa DirectFB UI:
node backends/directfb-launcher/emulator/cli.cjs
# Open http://127.0.0.1:8778

# 3. Emulator regression suite (19 tests):
node --test backends/directfb-launcher/emulator/emulator.test.cjs
```

The emulator runs the real C/C++ renderer and shared `native_session.hpp`
controller against a software DirectFB shim (`emulator/display.c`) with
simulated P1015 services and an explicitly labelled Plex stand-in.

## What works on the 55A7KAU (`candidate023`)

Full evidence and open risks live in the
[DirectFB port ledger](../models/55A7KAU/V0000.09.09O.P1015/findings/141-directfb-port-ledger.md)
and [native-apps TV results](../models/55A7KAU/V0000.09.09O.P1015/findings/144-native-apps-on-tv.md).

| Area | Status on 55A7KAU |
| --- | --- |
| Dock, second view, 7-column Apps grid, navigation | Verified (TV trials + physical-remote owner sessions) |
| Scalar TV settings (Volume write/persist/restore) | Verified on TV; other scalar controls share the same path |
| HDMI1/2/3 switching + physical Home return | Verified (TV trials + owner session) |
| Web apps (Plex, 9Now, 4-step input/app journey) | Verified (TV trials + owner session) |
| Native apps (YouTube, Netflix, Prime Video) | Verified via TV state trials (panel view + physical Home/Back inside native apps untested) |
| Refused launches (Vudu, TV Browser, system pages) | Keeps launcher open with notice |
| GPU rendering (GLES3, drawn straight onto the window, the default; CPU only with `ALVIDAA_GPU=0`, no fallback) | Verified on TV (status, navigation with/without `glFinish`, HDMI3 source switch, Plex launch/exit + `glProgramBinary` reopen; <=2/255 capture parity with CPU; faster than CPU on first draws, async swap 20–23 ms / `glFinish` 95–104 ms on Apps focus moves; see [finding 145](../models/55A7KAU/V0000.09.09O.P1015/findings/145-gpu-renderer-on-tv.md)) |
| Boot-time install, hot keys | Not implemented yet |

Related research included in this PR:

- [Native app launch contracts](../models/55A7KAU/V0000.09.09O.P1015/findings/142-native-app-launch-research.md)
- [Native versions of web apps (feasibility)](../models/55A7KAU/V0000.09.09O.P1015/findings/143-native-versions-of-web-apps.md)
- [Roadmap & future wants](../../backends/directfb-launcher/FUTURE-WANTS.md)

## Running on a rooted 55A7KAU (supervised, reversible)

The cross-build and TV runner scripts live in `backends/directfb-launcher/tv-runner/`:

```sh
# One-time: download the Bootlin ARMv7 toolchain (GCC 8.4, glibc 2.30) and build
# static zlib/FreeType plus HarfBuzz and Boost 1.68 headers (about 500 MB, gitignored):
python3 backends/directfb-launcher/tv-runner/setup-arm-runtime.py \
  --output firmware/55a7kau-09.09o/arm-runtime

# Cross-build the ARMv7 binary (writes to gitignored firmware/directfb-launcher/):
python3 backends/directfb-launcher/tv-runner/build-fmtv.py \
  --native-ui \
  --arm-runtime firmware/55a7kau-09.09o/arm-runtime \
  --vendor-headers /path/to/private-vendor-directfb-headers

# Run an interactive physical-remote session (restores stock hisenseUI when stopped):
python3 backends/directfb-launcher/tv-runner/run-fmtv.py \
  --execute --interactive \
  --candidate firmware/directfb-launcher/alvidaa-candidate \
  --host <tv-ip> --port <ssh-port> --key server/keys/tv_root_ed25519
```

No vendor binaries, vendor headers, keys, or firmware dumps are included in the
repository. All safety/recovery rules apply: no writes to read-only partitions,
no reboot-based resets, explicit stock `hisenseUI` restoration on exit.

## Where collaboration would help most

1. **Rendering performance & GPU path:** Stage 1 CPU optimizations (bounded
   image/pre-scaled icon caches, persistent HarfBuzz/FreeType glyph & shaping
   caches, order-preserving scene diff + dirty-rect redraw) are now implemented
   in `backends/directfb-launcher/fmtv/raster.c` (bit-for-bit parity verified
   on x86_64 with `7.7x–48x` warm frame speedups). Stage 2 adds a GLES3
   backend in `fmtv/gl_raster.c`: it loads the TV's EGL/GLES libraries with
   `dlopen` and draws every frame in full straight into the back buffer of an
   EGL window surface on the launcher window, then swaps (no offscreen buffer,
   no readback; unchanged frames skip the swap). It is the default in the
   native-UI build; `ALVIDAA_GPU=0` selects the CPU renderer. There is no
   fallback: a GPU failure fails the draw, the UI exits with the failing step
   and EGL/GL error on stderr, and the trial supervisor restores stock. On the
   55A7KAU the CPU stage draws the Apps grid in about 170 ms first time and
   about 20 ms per focus move (it was about 700 ms per frame; add ~17.5 ms
   present). The earlier GPU designs (offscreen with readback, then offscreen plus a
   full-screen copy to the window) were no faster than that on the TV. The
   window-only redesign has now been verified on the 55A7KAU across status,
   navigation (with and without `glFinish`), HDMI3 source switch, and Plex
   launch/exit: uploads fell from ~400 ms to 59–69 ms, draw calls averaged
   2.2–2.9 per frame, `glProgramBinary` dropped reopen startup from ~90 ms to
   2.7–6.5 ms, and first draws beat CPU even with `glFinish`; the main remaining
   cost is full-screen 1080p fragment work (~75–80 ms on Mali for an Apps-grid
   focus move when measured with `glFinish`, vs 20–23 ms async swap; see
   [finding 145](../models/55A7KAU/V0000.09.09O.P1015/findings/145-gpu-renderer-on-tv.md)
   and [FUTURE-WANTS.md](../../backends/directfb-launcher/FUTURE-WANTS.md)).
2. **Replacing the Node (`phoenix`) supervisor** with a tiny C++ root helper
   while keeping the UI binary unprivileged (UID 311).
3. **Testing on other SoCs / VIDAA versions** (MTK9618, MTK9655, HiSilicon) to
   see which DirectFB/Fusion groups and model-service contracts transfer.
4. **Physical-remote validation** inside native apps (YouTube, Netflix, Prime
   Video) and remote hot keys (Netflix, Source, Menu, Power).

## Licensing note

Original sources under `backends/directfb-launcher/` are **MIT** (matching this
repository's root [LICENSE](../../LICENSE)). The optional GCC 15+ cross-build
compatibility shim (`backends/directfb-launcher/runtime_compat/cxa_call_terminate.cpp`)
is adapted from GCC `libsupc++` and retains its original FSF
`GPL-3.0-or-later WITH GCC-exception-3.1` license alongside `COPYING3` and
`COPYING.RUNTIME`.
