# P1015 software TV emulator

A **host-only behavioral emulator** for the 55A7KAU/P1015 launcher integration.
It runs the real C/C++ launcher renderer, layout, and window lifecycle against a
software DirectFB adapter, plus the shared **C++ `native_session.hpp` controller**
also compiled into the ARM native entry. JS transports service responses and
runs an owned stand-in process for Plex.

**No TV connection, root access, firmware binaries, credentials, npm packages or
vendor headers are required.** This is not an ARM/MediaTek emulator and does not
execute `native_replacement.cpp`, LMQ or the proprietary app-manager libraries.

## Run it

Requirements: Node.js 20+, a C11 compiler (`cc`, or set `CC`) and a C++11 compiler
(`c++`, or set `CXX`). Linux is verified. From the repository root:

```sh
node backends/directfb-launcher/emulator/cli.cjs
```

Open **http://127.0.0.1:8778** (use the exact printed address). The listener is
loopback-only. `--port 0` selects an available port; `--port 8779` selects another.
`cli.cjs` launches the native alvidaa UI by default (`--alvidaa`); pass `--legacy`
for the minimal 6-tile diagnostic screen.

- Arrow keys/buttons navigate the native C/C++-rendered screen.
- Enter/OK on **Plex** requests simulated admission, closes the renderer and
  starts the stand-in process.
- Escape or **Exit app → DirectFB** exits that owned process. Its exit generates
  an app- and generation-bound return event; the launcher is recreated.
- Only Plex is connected. Other app tiles and vendor settings report unavailable.
- Ctrl-C stops owned host children and deletes the private temporary run folder.
- Nothing installs on the TV or changes firmware/startup/network settings.

The viewer never displays a cached launcher image as a current display when the
launcher no longer owns resources. The Plex panel is explicitly a **stand-in**,
not a screenshot or execution of the real Plex app.

## Headless integration and screenshots

```sh
node --test backends/directfb-launcher/emulator/emulator.test.cjs
node backends/directfb-launcher/emulator/demo.cjs
```

The demo performs a complete simulated launcher → app → launcher cycle, then
cleans up its processes. It prints a fresh `/tmp/alvidaa-tv-demo-*` directory
containing `launcher-before.bmp`, `launcher-returned.bmp` and `trace.json`.
Delete that output directory when no longer needed.

The live viewer also exposes `GET /frame.bmp` (latest published C-rendered frame)
and `GET /state` (explicitly simulated state and bounded event log). These are
host diagnostics, not TV APIs. Cross-origin control requests are rejected.

## Failure injection

For example:

```sh
node backends/directfb-launcher/emulator/cli.cjs --fault parental
node backends/directfb-launcher/emulator/cli.cjs --fault wrong-return-app
```

Available faults:

| Fault | Expected behavior |
| --- | --- |
| `parental`, `consent`, `resources`, `timeshift` | deny admission; no launch |
| `stock-owner` | refuse to borrow an occupied launcher identity |
| `create`, `release` | display failure/uncertain cleanup blocks launch |
| `admission-timeout` | stalled service request times out without hanging cleanup |
| `reject` | one launch submission, no retry |
| `activation-timeout`, `stale-state`, `wrong-app` | block without covering an app |
| `wrong-generation`, `wrong-return-app` | reject the return event |
| `missing-return` | remain without a launcher until cancellation; never infer return from source/Home state |

The tests cover real framebuffer pixels, navigation/held-key behavior, idle
redraw suppression, repeated round trips, ownership ordering, denied admissions,
failed cleanup, missing/stale/foreign events, cancellation and local HTTP access.
All event records are marked `simulated: true`.

## Evidence boundary and real Plex

The simulator's policy decisions and events are **fixtures**, not recovered
implementations of the entire firmware policy engine. Passing these tests proves
host renderer/coordinator behavior under those contracts; it does not prove ARM
ABI compatibility, actual firmware admission, physical IR, graphics-master
behavior, playback, DRM, audio, HDMI, standby or wake behavior.

No verified standalone OEM Plex app package was identified in the already
captured files. The archived launcher/Plex integration scripts are not that app.
When the TV is available, inspect its installed entry/package and reuse suitable
web assets privately if feasible. Do not put proprietary bundles or authentication
state in Git; credentials remain under `server/keys/` and are not loaded here.

The ARM entry now has an opt-in suspend/resume session loop and a bounded service
pipe protocol. Its real Hisense service provider still needs binding/qualification;
the existing live trial runner deliberately does not enable the new mode.

The physical GUI-absent Plex round trip remains pending. The read-only native
model probe and its unresolved initial-observer behavior are separate work;
this emulator does not turn those failed checks into a pass.
