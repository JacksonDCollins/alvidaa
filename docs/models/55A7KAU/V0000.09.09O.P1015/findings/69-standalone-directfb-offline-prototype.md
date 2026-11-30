# Custom DirectFB launcher: implementation and verification

[Source, build and safety instructions](../../../../../backends/directfb-launcher/README.md).
The implementation is a native C frontend with a separate guarded controller,
not a desktop environment or replacement firmware.

## Rendering and supervision

The frontend explicitly loads vendor DirectFB, uses force-slave/no-init-layer
mode, and creates an initially invisible 1920×1080 ARGB window on layer 1.
It validates geometry/format and draws before showing/focusing. Input is
window-local with no global grab. Rendering occurs on changes, not continuously.
The current demonstration tiles explicitly say **APP LAUNCH NOT CONNECTED**.

The masked helper, constructor/main-entry handshakes and process-creation gate
remain mandatory. The seccomp policy permits threads but denies fork/exec.
Every acquired graphics handle receives a cleanup attempt; a private fd5 receipt
reports frames, result, elapsed time and successful cleanup. A failed or missing
receipt retains the exclusive recovery lease even when the process later exits.

Interactive duration zero means no routine stop timer. Startup, first-frame,
owner-heartbeat, shutdown and recovery deadlines remain. Resource monitoring is
telemetry-only after admission; root process lifetime, executable/mapping pins,
valid counters and storage/RAM admission checks remain required.

## Build and live integration discoveries

- Zig may omit optional ARM VFP attributes on integer-only code. The builder
  checks the authoritative EABI5 hard-float ELF flags and rejects contradictory
  attributes; it does not mistake an absent optional attribute for soft-float.
- Vendor native baseline files have different service owners. Fingerprint their
  real ownership; never chown them to satisfy staged-code admission. Staged
  executable/controller files still require safe root ownership and permissions.
- `/tmp` is a non-sticky symlink on this TV. Private stages use canonical,
  root-owned sticky tmpfs `/dev/shm`. No shared-directory mode was changed.
- The native Phoenix executable is owned by its service account. A private,
  hash-verified copy permits root-owned controller staging without changing it.
- Runtime library closure must include the real vendor/RPATH variants. An early
  trial rejected `/vendor/lib/libz.so.1`. Static ELF dependency inspection added
  verified pins, rather than relaxing mapping admission.
- Mapping rejection must remain separate from exact-owned-process termination:
  a disallowed mapping is a reason to stop, not a reason to lose the ability to
  signal the already identity-verified child.
- `spawn()` returns before exec. Ownership inspection must wait for the child
  spawn event; otherwise a healthy launch can fail pre-exec identity checks.

## Live rendering/input evidence

Trial `trial-mE3Llq` rendered the actual frontend. Before/after HAL captures
verified standard Linux events written through the checked MStar IR input device:
Right moved Plex → Netflix; Down moved Netflix → Local Media; OK displayed the
honest disconnected-app notice. These were synthetic kernel-device events,
not physical IR-waveform tests or calls directly into the frontend model.
RemoteNow Right did not move the prototype and was not counted as a pass.

Back removed the prototype. Its receipt reported result 0, four frames,
1,272,096 ms and successful cleanup. Frontend RSS was approximately 6.4 MiB;
the guardian separately reached approximately 55.7 MiB and used substantial
CPU time. Frontend RSS is not total system cost or proof of a performance win.

The recovery check found a missing pre-existing Fusion member (`13837`), no new
member, and no remaining trial processes. The cause of that peer's departure
was not established. A durable, fresh-evidence reconciliation archived the exact
retired lock and recorded a new verified native baseline while retaining
`originalTrialAccepted:false`. The initial black post-exit capture was not
called a successful return. Historical recovery used the existing native Home;
that is explicitly **not** the intended application return path.

## Direct application handoff: unfinished

The intended flow is **DirectFB → selected app → DirectFB**, with the controller
remaining alive while the frontend yields display/input to the selected app.
No vendor Home command or Home-page visibility observer is part of this design.

A separate native-service launch test reached Plex's actual profile picker.
Native state reported app 42 even when the vendor Home was subsequently overlaid.
Therefore app/source state alone cannot establish screen visibility or return.
Later probes found the tested Back inputs did nothing at the profile picker;
the firmware's Exit command displayed vendor Home. That command must not be used
as the custom launcher's return mechanism. No profile, playback or DRM test was
performed.

Follow-up read-only inspection of the cached firmware clarifies Home routing:
`launcher-app.js` registers Home/Launcher keydown handlers that open `/Launcher`
through the UI router. That route declares
`sourceInfo: { sourceStatus: "HIDE", appId: "206" }`; the opening helper does
not issue an explicit Plex stop command. The native SDK dispatches keys and
returns their handling result through its native `sendResult` bridge.
RemoteNow's app-status publisher reads the app identity from the app-running
record (`getAppRunningInfo()`), not from the visible UI route. Consequently,
Home visibility plus app 42 is consistent with hiding an underlying app but
**does not prove Plex retained its process, remained active, or was suspended**.
The native implementation of the hide policy and Plex's actual lifecycle still
need tracing. This was cached-source analysis, not another live Home test.

`app_session.cjs` is an offline controller candidate requiring fresh admission,
verified graphics release, one launch submission and an authenticated,
generation-bound direct return intent. It does not reopen on stale status,
connection loss, a Home overlay or an uncertain launch response.

`native_keys.js` is an **undeployed, rejected-for-replacement-mode** SDK routing
experiment. The replacement must work with `hisenseUI` absent; see the
[independent input/app-control investigation](70-directfb-without-hisenseui.md).
The following SDK observations are historical, not the chosen implementation.
Static inspection of the private SDK identified before-dispatch listeners and
the separate native `sendResult` callback. Host replay of that exact SDK verified
that consuming a Home down/up event prevents default dispatch and supplies
`returnValue:false`; app arrows pass through, and lease expiry restores native
routing. This is not proof of live platform behaviour. No SDK hook, native Home
adapter or UI modification was installed during these checks.

Remaining work includes live key/app-exit routing, connecting the catalogue and
selection protocol, verified app handoff and return, input isolation and full
resource accounting. The frontend does not supply media decoding, audio, DRM,
HDMI or standby support. Repository cleanup and shared-loader relocation are
offline changes, not another TV acceptance run.
