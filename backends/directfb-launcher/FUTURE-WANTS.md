# DirectFB launcher: future wants

Things the owner wants eventually. None is scheduled and none blocks the
current port. Add new entries at the bottom with the date.

## Replace the Node (`phoenix`) root helper with a small C++ one (2026-11-18)

Today a root JavaScript supervisor under the TV's `phoenix` runtime does the
privileged work, and the unprivileged C++ UI (UID 311) does everything visible.
The want is to drop the Node dependency without giving the UI process root.

Target shape:

- **UI binary (C++, UID 311)** takes over what needs no privilege: app-launch
  admission and private app-message replies (`native_service.cjs`,
  `native_app_message.cjs`, `native_app_profile.cjs`, `native_plex_profile.cjs`)
  and catalog/artwork publishing (`native_catalog.cjs`, `native_artwork.cjs`).
  This removes the text-line pipe between the two halves.
- **A separate small C++ helper (root)** keeps only what needs privilege:
  start the UI, watch it, restore stock `hisenseUI` if it dies
  (`takeover.cjs`, `restore-stock.cjs`, `fmtv-guard.sh` today).

Why: faster start and less memory than a Node process, one language for the
runtime, no reliance on Hisense keeping `phoenix` in later firmware, and the
same security boundary as now.

Open questions to answer first:

- How stock `hisenseUI` (UID 311) reads `/opt/webengine/configs/<id>_config.json`
  (owned by UID 313, not world-readable). If it uses a group or a service, the UI
  can too; if not, the root helper must serve those files.
- Whether trial drivers (`*-trial.cjs`) stay as host-side scripts. Probably yes.

Do it after the UI bugs from the physical-remote sessions are closed: the
rewrite touches the same app-launch path.

## Permanent boot-time install (2026-11-18)

Start the native UI at boot instead of from a laptop over SSH. This is a
persistent startup change, which is ruled out for now. It needs a teardown path
and a tested fallback to stock before it is attempted. The root helper above is
the natural place for both.

## Hardware-accelerated rendering (2026-11-18)

Owner's position: use the TV's hardware as much as possible; full CPU
rendering is a stopgap. Today `fmtv/raster.c` draws every frame on the CPU
into a 1920x1080 ARGB buffer and `fmtv/present.c` copies it to one DirectFB
surface. A full apps-grid frame takes about 0.7 s (`renderMicros` in the
2026-11-18 trial receipts), so there is no headroom for animation.

Candidates, cheapest first:

- **Redraw only what changed** (dirty rectangles) and keep static layers
  (wallpaper, tile backgrounds) in their own surfaces. Not hardware, but it
  removes most of the work and is needed by the options below anyway.
- **DirectFB accelerated blits**: keep glyphs and icons in DirectFB surfaces
  and let the vendor driver do fills, blits and alpha blending. Unknown: which
  operations this vendor build (DirectFB 1.4) actually accelerates, and
  whether its blending is correct; early trials found it unreliable
  (findings 29, 32, 33).
- **OpenGL ES on the Mali GPU through EGL**: draw the scene as textured
  quads. The paused KWin work got EGL up on this TV (findings 31, 34, 35, 53),
  so it is possible, but that path was never joined to this launcher.

First step is measurement, not a rewrite: profile one frame to see where the
0.7 s goes (text shaping, glyph rasterizing, image scaling, the fill, or the
final copy), and check what the DirectFB driver reports as accelerated. Keep
the CPU rasterizer as the reference the emulator and host tests use.

## Evaluate a QML (Qt Quick) front end (2026-11-18)

Define the UI in QML instead of the hand-written layout, focus and drawing
code (`alvidaa/shell.cpp`, `alvidaa/presentation.cpp`, `fmtv/raster.c`). Qt
Quick renders through OpenGL ES on the Mali GPU, so this is also the most
direct route to the hardware-rendering want above, with animation, scrolling
and text layout included. The C++ underneath (model service, settings adapter,
source and app launch) stays and is exposed to QML as backend objects.

History: Qt 6.12 was cross-built for this TV and KDE Plasma Bigscreen ran on
it through KWin with a custom DirectFB backend (findings 30-66). That whole
desktop stack was too heavy (about 62 GiB build tree, runtime images mounted
from TV storage) and was archived outside the repo on 2026-11-13
(`/home/jackson/alvidaa-bigscreen-archive-20261113-133021`, see its README).
A plain single-window QML app was never evaluated.

Known costs, none measured on this TV yet:

- Roughly 30-50 MB of Qt libraries and tens of MB more RAM (estimate from
  Qt's usual footprint), against today's 2.5 MB binary.
- A private `libstdc++` shipped alongside: the TV's is too old for Qt 6
  (same mismatch as finding 130).
- The runtime wants to live on TV flash, not be uploaded to RAM per session,
  which ties this to the boot-time install want.
- A Qt platform plugin for this TV's DirectFB window and EGL, under the same
  constraints the current binary obeys, plus remote-key mapping. The KWin
  work solved this inside KWin; how much is reusable is unknown.
- A rewrite of the shell and of the trial harness's injected-input hooks.

First step is a two- to three-day spike: one QML screen with the dock and
apps grid, running on the TV, with startup time, memory and frame time
measured. Decide after that. Do it after the current UI bugs are closed; the
logic underneath is the same either way.

## Remove superseded JavaScript (2026-11-18)

Once the native path is accepted, delete the old JavaScript-driven UI in
`fmtv/` (except `upload.cjs` and the image decoder, which are still used) and
the legacy packaging/trial scripts (`package.cjs`, `cli.cjs`,
`verify_package.cjs`, `trial.cjs` and friends). Audit each for remaining
callers first; they were not re-checked when this note was written.
