# DirectFB replacement: input and app control without hisenseUI

## Required architecture and evidence boundary

The custom DirectFB application **replaces** `hisenseUI`; the GUI is absent in
normal operation. An SDK key listener inside that GUI is therefore the wrong
integration point. The earlier `native_keys.js` candidate is not to be deployed.
Underlying DirectFB/Fusion, system services and native app runtimes may remain.

This investigation inspected cached firmware JavaScript, startup/configuration
files and vendor DirectFB source. A read-only SSH inventory attempt at the last
known address timed out. No service was stopped/restarted, no application was
launched, and no TV configuration was changed. The findings below identify
interfaces, not acceptance of operation with the GUI absent.

A subsequent connection attempt returned `No route to host`; local neighbor
resolution for the old address failed despite the host having a route on the
same subnet. Authorized SSDP discovery and a bounded TCP check of ports 8008
and 36669 across the directly attached LAN did not establish a TV connection.
One port-8008 candidate accepted TCP but timed out during SSH banner exchange;
it was not identified as the TV or authenticated. Host-key checking stayed
strict. No wake commands, pairing changes or router/configuration changes were
attempted. An unreachable address is not proof that the TV is powered off.

After the owner's subsequent restart, pinned SSH access succeeded. The
[live native-manager inspection](71-native-app-manager-and-keepalive.md) identifies
the application service inside `systemserver`, its C++ lifecycle/input client,
and the read-only launcher configuration. The connection failures above describe
the earlier attempts, not a continuing connectivity blocker.

## 1. Independent native input

The cached vendor `include/directfb.h:2360` declares
`IDirectFB::CreateInputEventBuffer(caps, global, ...)`. Its contract says a global
buffer does not discard input for lack of focus. The implementation in
`src/idirectfb.c` selects `input_filter_global` for `global = DFB_TRUE`; that
filter (line 2610 in the cached copy) marks unfocused events `DIEF_GLOBAL` and
returns false, rather than filtering them out. This code does not call a
hisenseUI API.

This is the first candidate to test:

- Keep a native DirectFB connection and global keyboard event buffer alive
  across app handoff; use it to observe Home independently of window focus.
- Keep normal navigation on the launcher's window event buffer while visible.
  Do not process the same navigation event from both buffers.
- While an app is foregrounded, ignore its navigation in our global observer.
  Global observation is not an exclusive input-device grab.
- Track press/release/repeats across transitions. A held Home key must not
  repeatedly restore the launcher.

The header also declares `IDirectFBWindow::GrabKey(symbol, modifiers, ...)`
(line 6571), specifically for receiving one key irrespective of focus. The
cached default WM checks explicit key grabs before focused-window routing.
This is a fallback if a selective exclusive route is demonstrably necessary,
not a reason to grab the whole keyboard. Neither API has yet been exercised in
this replacement configuration. Physical IR, native app focus, actual loaded
WM behaviour and input availability with the GUI absent remain to be tested.

The current frontend is not already such a persistent input controller:
`window.c` uses window-local events and exits on focus loss. Its cleanup releases
the window and layer. That lifecycle must change before it can monitor Home
while yielding the screen. Existing supervision also needs an explicit
replacement-mode baseline, not an unexplained missing protected GUI process.

### Graphics prerequisite

Separate `systemserver`, `tvmain` and `app_man` processes were recorded in earlier
snapshots. That does not identify the DirectFB/Fusion master. As finding 25
records, this firmware's zero/null Fusion membership fields cannot establish
master identity. Verify that the shared graphics/input world survives removal
of `hisenseUI`; do not infer it from shared-pool creator IDs.

## 2. Native app lifecycle below the UI

The cached `apc-service-app.js` eventually sends app commands through
`appC.sendCMD(...)`. In the cached SDK, that wrapper:

1. Supplies a source-switch reason and monotonic Linux uptime-derived start time.
2. Packages `[wallClockMilliseconds, reason, JSON.stringify(command)]`.
3. Reaches `modeljs.invoke("kilby.sl2.action.source.switch", arguments)` through
   the source-switch helper, after UI-side checks.

The cached SDK defines UI-start-app reason 4 and UI-stop-app reason 5. These are
observed constants, **not permission to replay commands without fresh checks**.
Browser/store commands include app identity, URL, app type, resolution and app
configuration. Native applications can take other paths; one Plex success is
not evidence that all apps share a launch recipe.

This is a concrete native-binding boundary to trace. It is **not yet a usable
standalone client API**: `modeljs` is supplied by the GUI's native environment,
not available just by importing the SDK into our C program or a Node process.
We still need the implementing library, IPC endpoint, ABI/protocol, caller
registration and lifecycle notifications. The separate app manager is a
candidate service, not proof of a working external command interface.

The cached application configuration describes separate browser runtimes
(`/usr/local/scripts/start-odinbrowser.sh`) and native applications. That makes
using existing runtimes plausible without the Home GUI, but does not prove
Plex's full runtime/dependency chain works without it.

The old RemoteNow/Plex test passed through UI-hosted service code. It does not
prove GUI-independent launch, foreground/background switching, termination or
return. Direct process spawning is not a substitute for native app/resource
management. Admission must still respect app metadata, parental restrictions,
required consent and other applicable safety checks currently performed by UI
code; bypassing them is not the proposed replacement.

## Replacement-mode dependencies that cannot be ignored

The cached application configuration's `[launcher]` section points to
`/opt/hisenseUI/startgui.sh`, names process `hisenseUI`, and declares
`receive_focus=true`, `key_priority=25000`, `isKeepAlive=true` and
`restore_time_when_crash=10`. This is evidence of a restart policy to investigate,
not proof of the exact live watchdog behaviour or delay units. Merely stopping
the process does not establish that it will stay absent. Determine a reversible
supported replacement/registration mechanism; do not edit read-only partitions
or disable broad system supervision.

System keys also need verification. The cached `volume-bar` module registers
mute/volume handlers, and SDK setters reach native model properties
`kilby.sl2.i32.sound.main.volume` and `kilby.sl2.i32.sound.main.mute`. Therefore
“leave the key untouched and volume will still work” is not established with
that GUI removed. Retain native audio management and provide our own necessary
key-to-service control; do not assume loss of the visual volume bar is the only
change. The native configuration separately lists a power hotkey, but its full
standby/wake behaviour has not been verified in replacement mode.

## Next bounded checks

1. Restore read-only TV access; identify current processes, their mappings,
   local IPC endpoints and the library implementing the model binding. Obtain
   only the needed private binaries/headers for static ABI inspection.
2. Resolve GUI keepalive and graphics-master ownership before any stop test.
   Define exact rollback and a baseline that explicitly requires the GUI absent
   while retaining protected native services.
3. Run a supervised native global-input observer, then a separately authorized
   GUI-absent test. Verify physical Home delivery, focus transitions, cleanup
   and essential system controls without blanket input grabs.
4. Establish read-only native app-state queries before attempting a launch.
   Then capture a genuine DirectFB → Plex → DirectFB cycle, including app state,
   screenshots, input ownership and failure recovery, with the GUI absent.

Until those checks pass, independent input is a source-supported implementation
path and independent app control is a traced native boundary—not a completed
replacement launcher.
