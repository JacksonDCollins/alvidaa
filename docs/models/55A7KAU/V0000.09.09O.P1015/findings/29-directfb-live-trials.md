# First live DirectFB attachment and invisible-window trials

**Both normal-cleanup trials passed on the owned TV, with the operator watching.**
Home was left running throughout. No renderer handover was needed for this first
proof; permanent coexistence is still not a requirement for the eventual compositor.

This follows the [native runtime checkpoint](28-native-probe-runtime.md).
Implementation commit: `c28743b`; probe SHA-256:
`67b0e5569371c236342bf693a78af666cbeb744e45ac04786bdbddbfba8736db`.

## Trial 1: attachment only

The operator confirmed the working Home screen was visible and authorized a
five-second supervised attachment-only test. The controller verified its staged
source hashes and current plan pins, then independently armed its guardian before
starting the probe.

- Mode: `coexist`, `attach-only`; no window creation and no renderer stop.
- Journal: `/var/local/alvidaa/graphics-trials/trial-WeMfwy`.
- Probe PID/start identity: `6613:11109545`.
- Valid completion report: stage 7, status 0, mode 1; exit zero.
- No trial/recovery failure; probe exited and active lock was removed.
- Root API version/initialization, all checked slave/session options, connection
  creation and root-interface release completed successfully.
- End-to-end command took about 6.94 seconds, including guardian verification;
  the five-second limit applies to the probe phase, not the entire command.

Afterward, the operator opened native Settings, returned to Home, confirmed both
worked normally, and separately authorized the invisible-window test.

## Trial 2: invisible ghost window

- Mode: `coexist`, `invisible-window`; same five-second probe bound.
- Journal: `/var/local/alvidaa/graphics-trials/trial-LJjfyC`.
- Probe PID/start identity: `6759:11150873`.
- Created a 64×32 ghost window at (32,32), with ghost options supplied at creation.
- `GetOpacity` returned zero. Explicit hide, destroy, window release, layer release
  and root-interface release all returned success.
- Valid completion report: stage 7, status 0, mode 2; exit zero.
- No trial/recovery failure; probe exited and active lock was removed.
- End-to-end command took about 6.78 seconds, including guardian verification.

The operator then confirmed **Home stayed visually unchanged and responsive**
during and after the test. This is explicit visual acceptance, distinct from the
numeric API report. No surface painting, EGL, input acquisition, focus request,
exclusive cooperative level or display-mode change was attempted.

## Post-trial preservation checks

Both trials retained renderer identity `30468:8336107` (UID/GID 311). After the
window trial, `systemserver` 307/start 184, `tvmain` 309/start 184 and `app_man`
853/start 587 were also unchanged. These identities describe this observation,
not authority to signal those PIDs in a later session.

Home, bootstrap, preferences, vendor launch files and graphics/configuration pins
still matched. SSH remained usable. `/APPS` had **88,190,976 bytes free**, above the
64 MiB reserve. No startup, feed, launcher deployment, vendor binaries or partitions
were changed. These checks are not a fresh acceptance test of every feed feature.

Private before/after snapshots of `/proc/fusion/0/fusionees`, `refs` and `shmpools`
were captured with a 64 KiB per-file bound; none were truncated. They had 10, 24
and 4 rows respectively. Raw bytes differed: row ordering and displayed ages
(including both seconds and hours) changed. After excluding **only** those ages,
row order and whitespace formatting, all three snapshots matched.

That is useful evidence of normal cleanup in this trial, not proof of global
leak freedom, crash reclamation or definitive Fusion master/context ownership.
No actual probe mapping snapshot was captured while the short-lived client ran;
Home's observed mappings, checked file pins and ELF search precedence are the
library-selection evidence, not a claim of a sampled probe map.

## Artifacts and remaining gates

The current staged controller is the source-manifest-addressed directory ending
`controller-5222f54c4504d3c606b6eb9fbc1b24c53fb05f96b4fdc60e9a365f5fe50b1e83`.
Its `attach-plan.json` and `invisible-plan.json` are private, explicit, one-trial
plans, not startup configuration. Earlier plans remain retired. Keep both live
journals; there is no active trial lock. Exact local receipts and before/after
snapshots are in the gitignored `firmware/55a7kau-09.09o/linux-gui-recon/` directory.

The [manifest-checked teardown](28-native-probe-runtime.md#preservation-and-rollback)
still applies. Do not delete a journal, unknown artifact or a file another session
has changed merely to tidy the research directory.

Next graphics gate: a short, supervised solid-colour window with normal cleanup,
followed by the Mali/DirectFB EGL investigation. Each needs its own reviewed
probe and explicit operator-watching acknowledgement. Actual renderer stop/relaunch,
real SSH-drop recovery and deliberate crash tests have **not** been performed.
These two successful trials establish the initial attachment/window lifecycle
only; they do not establish a complete launcher or application handoff.
