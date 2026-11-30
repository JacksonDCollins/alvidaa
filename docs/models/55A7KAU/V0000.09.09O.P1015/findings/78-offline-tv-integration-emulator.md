# Offline TV integration emulator

Profile modeled: **55A7KAU / V0000.09.09O.P1015**, 2026-11-13.

The owner confirmed the TV was offline for the night and requested a local
emulator. Live work from [finding 77](77-native-app-handoff-contract.md) remains
pending. No further TV connection, wake, standby or reboot was attempted after
that instruction.

## What now runs locally

`backends/directfb-launcher/emulator/` provides a loopback browser viewer and
headless tests without vendor headers, firmware binaries, credentials or a TV.
It compiles the actual `model.c`, `draw.c` and `window.c` against a small host-only
software DirectFB interface. The result is a real 1920×1080 framebuffer, not a
JavaScript recreation of the launcher tiles.

The existing `app_session.cjs` coordinator drives the session. Its native adapter
is a **behavioral simulator** with a fixture catalogue, admission checks,
exclusive display ownership, activation observations and owned return events.
Plex is a separate, explicitly labelled stand-in process, not real Plex code.
Its process exit produces the generation- and app-bound return intent. Neither
Home visibility nor a source-state change is used as a return signal.

`launcher_run_owned_model` was added so callers can retain renderer state across
window lifetimes. Existing renderer entry points still use local state. Native
renderer tests now also verify preserved selection and invalid model rejection.

## Bug caught while integrating

The offline coordinator previously checked return generation, freshness, source
and sequence but did **not** require the return event's app ID to match the owned
app. It now requires `intent.appId === selectedId`. Regression cases reject both
foreign and missing app IDs. This coordinator was not deployed for live handoff;
this finding does not establish a vulnerability in the vendor firmware.

## Tests and visible evidence

Verification passed: **18 emulator integration tests**, **84 other launcher JS
checks** (102 total), **16 native host tests**, repository checks and whitespace
validation. CLI startup/shutdown was exercised as a subprocess as well as through
the programmatic adapter.

The host integration suite exercises:

- actual framebuffer colors and selection changes;
- held-key suppression and no redraw while idle;
- repeated launcher/app/launcher cycles, with release before launch;
- parental, consent, timeshift and resource admission failures;
- refusal to borrow a stock-owned launcher identity;
- display creation and release failures;
- rejected, timed-out, stale and foreign-app activation;
- wrong-app/wrong-generation and missing return events;
- cancellation, host-child cleanup, loopback HTTP and cross-origin rejection.

A headless demo completed one round trip and produced
`/tmp/alvidaa-tv-demo-BFqtX6/{launcher-before.bmp,launcher-returned.bmp,trace.json}`.
The returned framebuffer was visually checked: native six-tile layout, Plex still
selected. These are **host screenshots**, not TV screenshots.

The browser viewer hides a cached frame when no current renderer owns the display;
a stale screenshot is not presented as successful return.

## Running it and limits

From the repository root:

```sh
node backends/directfb-launcher/emulator/cli.cjs
node --test backends/directfb-launcher/emulator/emulator.test.cjs
node backends/directfb-launcher/emulator/demo.cjs
```

The viewer is at `http://127.0.0.1:8778`. See the
[emulator guide](../../../../../backends/directfb-launcher/emulator/README.md)
for input controls, failure injection and teardown.

This is **not an ARM SoC emulator**. It does not run the native C++ replacement
entry, LMQ, proprietary app-manager policy code or the real Plex app. Policies and
service events are explicit fixtures. The unresolved native observer check from
finding 77 is not made successful by these tests. Actual GUI-absent native launch,
app return, physical IR, playback/DRM/audio, HDMI and power behavior still need
separate on-TV acceptance.

No verified standalone OEM Plex package was identified among the already captured
files. Previously written Plex integration scripts are not that package. Inspect
the installed app when the TV returns, and keep any reusable proprietary assets
private and gitignored; authentication material remains under `server/keys/`.
