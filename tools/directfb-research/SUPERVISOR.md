# Graphics-trial supervisor — normal coexistence trials passed

The native entry point passed operator-watched attachment-only and invisible-window
trials while Home remained running. See the
[live evidence](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/29-directfb-live-trials.md).
Actual renderer stop/relaunch, real SSH-drop recovery and crash reclamation remain
untested. Do not substitute an arbitrary executable or infer general recovery
acceptance from these successful normal-cleanup trials.

## Components

- `supervisor.cjs`: bounded lifecycle policy, with injected process/filesystem
  operations for host tests.
- `tv-trial.cjs`: TV adapter and detached guardian launcher. Reuses
  `captureContext`, `processes` and `vendorOps` from
  `../launcher-host/stock-ui-restart.cjs`; it does not invoke that stock-only CLI
  or its configuration-writing main function.
- `supervisor*.test.cjs`: policy fault tests and real detached-process IPC loss.
- `tv-trial.test.cjs`: plan/executable, permissions, hashes and reserve checks.

A deployment must preserve the helper dependency tree, not copy only
`tv-trial.cjs`. The staged tree also needs `native-report.cjs`, `supervisor.cjs`,
and the restart helper's `native-trial.cjs` dependency. Phoenix fork/IPC has now
passed a separate TV-side fixture with simulated renderer actions; actual vendor
recovery and SSH-drop acceptance remain untested.

## Lifecycle

1. Require root, an explicit `--watching` acknowledgement, a valid plan and
   read-only preflight. Capture the current renderer identity, credentials and
   environment; keep the environment in memory only.
2. Fork a detached guardian with ignored terminal streams and a private IPC
   channel. It survives initiating connection loss. The owner remains connected
   while the trial runs; normal command completion waits for the guardian result.
3. The guardian acquires a non-stealable active lock and creates a new private
   journal. It repeats preflight, durably records `armed`, and waits up to five
   seconds for the owner's start acknowledgement. No renderer stop precedes this.
4. In `coexist` mode leave the original renderer running. In explicitly selected
   `handover` mode signal only the original identified renderer with SIGTERM;
   wait up to six seconds and observe another two seconds for auto-respawn.
   Never force-kill the renderer or kill vendor services.
5. Launch only the content-addressed, hash-verified probe with the fixed argument
   `--attach-only` by default, or explicitly selected `--invisible-window`.
   Its duration must be 100–30,000 ms. Monitor initiating
   connection cancellation and renderer ownership throughout the trial.
6. On failure, timeout, connection loss or signal cancellation, SIGTERM only the
   identified owned probe and wait up to two seconds. No SIGKILL escalation is
   implemented. An unverified or surviving probe blocks successful completion.
7. Attempt renderer recovery independently of owner availability, probe errors or
   journal-write errors. Accept a matching vendor auto-respawn without killing or
   duplicating it. If absent, launch through the pinned vendor path, wait up to
   30 seconds and require matching credentials plus three seconds of stability.
8. Record the outcome. Keep the journal always. Release the active lock only when
   not `recovery-blocked`; a stale/blocked lock requires manual investigation, not
   automatic stealing.

These durations bound the ordinary asynchronous policy, not kernel filesystem
hangs or a stalled Node event loop. The guardian itself being SIGKILLed, a power
loss, or shared graphics corruption is not repaired by this mechanism. There is
no automatic power cycle, partition change or global graphics reset.

## Safety checks and limits

The plan pins SHA-256 of Home JS, bootstrap, renderer executable, vendor launch
script and `secure_exec`, plus the serialized preferences string. It also pins
DirectFB, vendor Fusion/libdirect, the WM module and `/config/directfbrc`. The probe path
must be:

```text
/var/local/alvidaa/graphics-probes/<probe SHA-256>/probe
```

It must resolve to that exact regular file, be root-owned, owner-executable and
not group/world writable. The adapter checks its hash and basic ELF32
little-endian ARM EABI5 hard-float executable/PIE header. This rejects the current
relocatable `.o` file and shell scripts, but is not a full ELF audit or proof that
an arbitrary hash-pinned program is safe.

Trial preflight requires at least **65 MiB available**, leaving journal headroom
above the existing 64 MiB reserve. Recovery rechecks executable/Home/bootstrap
pins but deliberately does not depend on the probe, preferences or free-space
preflight. This prevents a missing probe or changed preference from stranding
Home. Changed recovery files, multiple engines or unexpected credentials produce
a blocked result rather than overwriting or terminating somebody else's work.

The native probe will run as the root guardian's child with a minimal explicit
PATH/library path, not the captured renderer environment. The native entry point
checks `session=0`, `force-slave`, `no-init-layer` and `no-sighandler` before
attachment; optional window work uses the configured primary layer. This does not
prove full ABI compatibility or current Fusion master/context ownership. The
supervisor passes no app credentials and selects no stock-app profile.

Restoration uses the original environment privately through the vendor launcher.
No environment values are written to journals or console output. Journals retain
phase, fixed error codes and process identities, including the owned probe's PID
and executable. Vendor stdout/stderr are discarded; a dedicated fd carries only
bounded fixed numeric diagnostics. Exit zero without a valid completion report
fails. Neither report completion nor a stable renderer PID establishes visible
recovery, focus, HDMI or Settings acceptance.

## Plan contract (not a ready-to-run plan)

```json
{
  "mode": "coexist",
  "probeMode": "attach-only",
  "durationMs": 5000,
  "probe": "/var/local/alvidaa/graphics-probes/<64 hex digits>/probe",
  "probeHash": "<same 64 hex digits>",
  "expected": {
    "home": "<sha256>",
    "bootstrap": "<sha256>",
    "renderer": "<sha256>",
    "startgui": "<sha256>",
    "secureExec": "<sha256>",
    "directfb": "<sha256>",
    "fusion": "<sha256>",
    "direct": "<sha256>",
    "wm": "<sha256>",
    "configuration": "<sha256>",
    "preferences": "<sha256 of context.prefs string>"
  }
}
```

For a future reviewed deployment, the CLI shape is
`tv-trial.cjs --plan private-plan.json --watching`. The acknowledgement must reflect
an operator actually watching the TV; do not pass it automatically. Internal
`--worker` requires the launcher's private IPC channel. There is no fake/live
switch that bypasses the TV adapter's checks.

## Validation

```sh
node --test tools/directfb-research/*.test.cjs
python3 -m unittest discover -s tools/directfb-research -p 'test_*.py'
```

The real IPC test uses a detached host child, with renderer actions implemented
as in-memory doubles and temporary marker files. It closes the owner's actual IPC
channel after the simulated stop and checks the child restores and exits. It
**does not** stop a real renderer, invoke vendor launchers, exercise an actual SSH
drop, or initialize graphics.

Captured comparisons established the pinned TV's layer-1 capture path; see the
[custom launcher findings](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/69-standalone-directfb-offline-prototype.md). Colour plans are coexist-only:
small/large/capture profiles have fixed 5/15/30-second limits for 2/10/20-second
holds. Validated opacity-stage notifications permit synchronized captures; observer
errors cannot interrupt cleanup. Captured output is not physical-panel or full
interactive acceptance.

The separate `vendor-dump` metadata mode is also coexist-only (five seconds),
pins the installed binary and vendor library aliases, allows no mutating utility
arguments, and caps stdout at 256 KiB. It records vendor metadata completion,
not the native fd-3 release attestation. Never give this utility `--runtime-check`.

The `egl-query` mode is coexist-only with a five-second deadline. It pins the
actual EGL shim/Mali loader candidates and queries client extensions without
creating a display, context, surface or window. Its four INFO records are
separate from status packets; query completion is not capability acceptance.
The live query advertised the required vendor platform and resolved its entrypoint.

The `egl-display` mode is likewise five-second/coexist-only. Its default profile
checks display initialization and cleanup; the separately compiled `fbo` profile
also pins GLES and requires shader/readback/context-cleanup flags. Profiles are
bound to immutable binaries and the plan; display-only success cannot satisfy an
FBO plan. Both profiles passed on the pinned TV using explicit MST/null-native
selection, not implicit default-platform guessing. These are separate research
profiles, not proof of the custom launcher's application handoff.

Full launcher deployment remains gated. Normal coexistence success does
not authorize automatic handover, deliberate crashes or unreviewed graphics demos.
