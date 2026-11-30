# Custom DirectFB launcher

A small native C launcher for the Hisense 55A7KAU / P1015 profile. It uses the
TV's existing DirectFB/Fusion services, a 1920×1080 ARGB window on layer 1,
and bitmap labels. It needs no desktop environment, browser renderer or font
service of its own. It is not replacement firmware or a media decoder.

**Status (candidate023):** runs as a supervised host-started replacement session
(`run-fmtv.py`) with stock `hisenseUI` stopped and restored on the same boot.
Verified on the 55A7KAU: Dock/Apps grid navigation, scalar settings (Volume
write/persist/restore), HDMI1/2/3 switching with physical Home return, web-app
launch and return (Plex, 9Now, and a 4-step input/app journey), and native-app
launch and return (YouTube, Netflix, Prime Video via injected trials). Physical
remote/panel verification inside native apps, hot keys, and boot-time install
remain open. Nothing is installed on the TV.
See the [port ledger](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/141-directfb-port-ledger.md),
[native-apps TV results](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/144-native-apps-on-tv.md),
[web-app native feasibility](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/143-native-versions-of-web-apps.md),
and [future wants](FUTURE-WANTS.md).

The intended flow is **DirectFB launcher → selected app → DirectFB launcher**.
It must not open the vendor Home screen as an intermediate step or use that
screen's appearance as a return signal.

**Architecture:** this app is intended to replace `hisenseUI`, not coexist with
it as another Home UI. Input and native app control must work while that GUI is
absent. The [independence investigation](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/70-directfb-without-hisenseui.md)
identifies global DirectFB input and the native source-switch boundary, plus
the IPC boundary, keepalive, graphics-master and system-key dependencies.

**Native bootstrap verified:** the standalone UID-311 C++ probe now initializes
native framework/APM client code and reads current-app/status model properties.
See [the live results](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/73-native-bootstrap-and-readonly-state.md).
The separate experimental UID-311 entry now registers, draws the native UI and
handles synthetic Right input **with stock `hisenseUI` stopped**. Two trials
completed with clean native shutdown and stock restoration on the same boot.
The initialization failure was missing Fusion/framebuffer groups (3010/3013),
not a need for root capabilities. See [the GUI-absent results](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/76-native-gui-absent-rendering-and-input.md).
These bootstrap results precede the single Plex round-trip acceptance linked above;
they do not by themselves establish a finished launcher.

Native C/C++ sources are GPL-2.0-or-later; see their headers and [COPYING](COPYING).
Vendor libraries retain their own licences and are not redistributed here.

## Local software TV

Run `node backends/directfb-launcher/emulator/cli.cjs` from the repository root,
then open **http://127.0.0.1:8778**. The [offline emulator](emulator/README.md)
runs the real C renderer with simulated native services and an explicitly labelled
Plex stand-in. It supports direct round trips and failure injection without TV
access, vendor headers or credentials. It does not prove ARM/firmware compatibility
or real Plex playback.

## Implementation

- `native_query_probe.cpp`: firmware-pinned, one-shot native bootstrap and
  read-only model-query probe, verified live as UID 311. It has no lifecycle
  control calls and is not included in the renderer build/package.
- `native_replacement.cpp`: experimental UID-311 registration/lifecycle entry,
  separate from the root-gated renderer. It logs phase-specific deadlines and
  native return values; launcher rendering does not wait for a focus callback
  that this firmware deliberately omits. Two GUI-absent rendering/input trials
  passed. It keeps only the required graphics groups and requires zero effective
  capabilities; it does not weaken the separate root loader gate. A connection-only
  `--replacement-graphics-check` mode creates no window or app registration.
- `native_app_interface.hpp`: recovered abstract callback interface, with host
  signature/vtable tests and an ARM layout cross-check. The header alone is not
  a registration adapter; see [registration constraints](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/74-native-registration-and-callback-abi.md).
- `model.c`, `draw.c`, `window.c`: six demonstration tiles, selection highlight,
  window-local held-key suppression, redraw only on changes, 20 ms event polling
  and a bounded event drain. The prototype currently exits on Back/Home/Exit,
  its explicit exit tile or focus loss; this is not the finished app-return flow.
- `main.c`, `process_gate.c`: explicit vendor-library loading, invisible-window
  validation before drawing/showing, and a seccomp gate that permits threads
  but denies process creation and exec.
- `loader_gate.c`, `loader_gate.h`, `loader_exec.c`, `loader_session.cjs`:
  masked startup and constructor/main-entry ownership handshakes. The private
  guardian environment key is `ALVIDAA_DIRECTFB_GUARDIAN_PID`. A binary built
  against a previous handshake name must not be mixed with this controller.
- `trial.cjs`, `system.cjs`, `runtime_resources.cjs`: exclusive durable journal,
  executable/mapping pins, exact process-lifetime checks, resource telemetry,
  and native service/hash/Fusion verification after cleanup.
- `cli.cjs`: separate guardian/private IPC, owner acknowledgement, disconnect
  and cancellation handling. No guessed PID signalling or vendor-process kills.
- `protocol.cjs`: dedicated fd5 `FRAME N` and
  `DONE result frames elapsedMs cleanup` receipts. Vendor stdout is not evidence.
- `native_session.hpp`, `native_session_protocol.hpp`: shared C++ handoff
  controller and bounded service protocol. Used by the host simulator and the
  native entry's opt-in `--replacement-session` suspend/resume loop. The firmware
  entry has passed two consecutive owned round trips; see [the shared controller findings](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/79-shared-native-session-controller.md).
- `native_model_service.hpp`, `native_service.cjs`: actual P1015 model transport
  and a default-deny broker candidate. The separate
  `--replacement-firmware-session` entry permits native launch commands only
  after the shared controller's local graphics release. The broker requires
  post-baseline source/status notifications, not submission alone. Owned return
  joins an explicit exit, its matching result, the addressed stopped route,
  model notifications and fresh getters, with native revalidation before drawing.
  The qualified exit profiles are deliberately narrow: launcher or physical-HDMI3
  last-source, with existing input HDMI3. Other profiles fail closed. Fresh native
  browser/AirPlayBridge idle checks disambiguate the shared daemon-start status. Read-only
  `--replacement-service-check` never invokes actions. The pinned installed Plex
  configuration enters through read-only fd7; private APM messages use fd8.
- `native_app_message.cjs`: scoped installed-cache replies for Plex's permitted
  ads handshake, plus strict stopped-route and observed Exit-envelope decoding.
  Exit waits for a complete press/release pair, suppresses duplicates, and is
  serialized behind an in-flight reply. No system-key mapping is guessed.
- `native_repeat.test.cjs`, `native_exit_keys.test.cjs`: repeat-generation and
  key/exit failure coverage. Offline tests do not prove physical IR delivery.
- `app_session.cjs`: earlier offline direct-handoff controller, retained with
  regression coverage but no longer driving the emulator. It requires fresh app
  admission, verified display release before one launch submission, and a fresh
  generation-bound return intent. It does not infer return from app/source state.
- `native_keys.js`: **rejected for replacement mode; do not deploy.** This earlier
  session-scoped SDK key-routing experiment depends on `hisenseUI`.
  It routes Home/Launcher/Exit before default dispatch while a short owned lease
  is fresh; app navigation remains native while an app is active. It uses no
  global input-device grab and no Home-page visibility hook. Its dispatcher
  behaviour was also replayed against the privately cached vendor SDK on the
  host, which is not live hardware acceptance.

The shared C++ session controller drives the real frontend in the host emulator.
Its ARM entry compiles and two consecutive Plex handoffs passed under one process.
Automatic Exit handling passed with synthetic kernel input; physical-remote IR
behavior has not yet been tested.
The rejected SDK key-routing module remains disconnected.

## Safety and resource policy

Cleanup attempts every acquired-handle release while preserving the first
failure. Missing or failed cleanup receipts retain the recovery lease.
Mapping-policy rejection must never prevent stopping an identity-verified
owned process. Process inspection waits for the spawn/exec boundary.

Interactive `durationMs: 0` has **no routine session time limit**. Startup,
first-frame, 30-second guardian-heartbeat, shutdown and recovery watchdogs
remain. The `interactive` resource profile is telemetry-only after admission;
valid counters, process identities and the initial RAM floor remain mandatory.
Persistent reserves are 65 MiB on `/APPS` and 32 MiB on `/var/local`.

No persistent boot/autostart changes, image mounts or layer reconfiguration are
part of this implementation. The separate replacement experiment temporarily
overrides the stock launch script without overwriting firmware. The vendor
libraries and private build products are not committed.

**No reboot-based test resets**, including watchdog fallbacks. Stop only owned
processes, ordinarily remove only owned temporary mounts, and restart stock GUI
without creating a second owner. Unmounting alone did not trigger a supervisor
restart in these trials; an explicit, checked `secure_exec` stock launch did.
The private cleanup helper now submits at most one such launch after a bounded
wait, sharing an exclusive restart claim with its watchdog.
Report failed recovery rather than escalating to a power reset.

## Offline build and verification

From the repository root:

```sh
node --test backends/directfb-launcher/*.test.cjs backends/directfb-launcher/emulator/*.test.cjs
python3 -m unittest discover -s backends/directfb-launcher -p 'test_*.py'
python3 backends/directfb-launcher/build.py \
  --output firmware/55a7kau-09.09o/directfb-launcher/build-NEW
```

The output must be new. Original vendor headers default to
`firmware/55a7kau-09.09o/linux-gui-recon/vendor-source`; use `--headers` to select
another verified private copy. The builder checks 8 GiB free host disk and
4 GiB available RAM, hashes inputs, and verifies ARM hard-float ELF, GLIBC
requirements, constructor gates and absence of RPATH. It does not deploy.

Native host tests cover the renderer, navigation, 92 injected API failures,
cleanup, focus loss, cancellation, geometry rejection, real seccomp fork/exec
refusal and gated startup. Host mock rendering is not a TV screenshot.

`package.cjs BUILD CACHED_BASELINE OUTPUT TARGET [CACHED_PHOENIX]` builds a fresh
private package with its exact dependency closure. A cached baseline is not
current TV readiness evidence. For this TV use a fresh root-owned stage directly
under canonical sticky tmpfs `/dev/shm`, such as
`/dev/shm/alvidaa-directfb-0123456789ab`; `/tmp` is a non-sticky symlink here.
The optional private Phoenix copy avoids changing vendor executable ownership.

```sh
node backends/directfb-launcher/verify_package.cjs PACKAGE MANIFEST_SHA256
node backends/directfb-launcher/cli.cjs --check-plan PACKAGE/plan.json
```

Actual staging/execution requires explicit live authorization and fresh checks.
Execution uses `cli.cjs --execute PLAN --watching`. Never overwrite an existing
stage, manufacture gate tokens or reuse recorded PIDs.

## Teardown and remaining verification

Owner cancellation requests supervised cleanup; wait for the final receipt.
A recovery-blocked result is not permission to delete its lock. Reconciliation
requires fresh evidence and a durable record; it cannot retroactively make a
failed trial successful. Inactive RAM stages disappear on normal TV restart.

See the [port ledger](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/141-directfb-port-ledger.md)
and [native-apps results](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/144-native-apps-on-tv.md)
for the current verified scope, open risks, and earlier [prototype findings](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/69-standalone-directfb-offline-prototype.md).
