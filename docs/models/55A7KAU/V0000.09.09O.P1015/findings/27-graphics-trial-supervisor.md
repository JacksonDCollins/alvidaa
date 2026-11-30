# Detached graphics-trial restoration supervisor (host-tested)

Implemented the next control component after the
[invisible-window preparation](26-directfb-handover-and-window-probe.md).
The [supervisor operating notes](../../../../../tools/directfb-research/SUPERVISOR.md)
document the complete plan contract and limitations. No supervisor or graphics
code was deployed or run on the TV in this pass.

## Implemented behavior

- A detached Node guardian owns the trial, independently of its initiating SSH
  process/IPC connection. It durably records `armed` and requires a start
  acknowledgement before a renderer stop is possible.
- Explicit `coexist` and `handover` modes. Handover uses only SIGTERM against the
  original renderer's checked identity/credentials. It detects vendor auto-respawn
  instead of killing a replacement or starting a duplicate.
- Reuses the existing renderer capture/list/vendor-launch primitives, not the
  stock-only restart CLI. Original environment stays in memory/private IPC and
  is used only for renderer restoration, not logged or passed to the probe.
- Fixed, content-addressed, SHA-256-pinned native probe path. Root-owned, executable,
  non-group/world-writable regular file; no symlink resolution escape. Basic ARM32
  EABI5 hard-float executable/PIE-header checks reject scripts and the current
  compile-only relocatable object.
- Trial preflight pins Home/bootstrap/vendor launch files/renderer and preferences,
  and requires 65 MiB free to leave journal headroom above the 64 MiB reserve.
- Bounded probe duration, cancellation on owner loss or renderer ownership change,
  and SIGTERM only to the exact identified owned probe. No forced escalation or
  vendor-service killing.
- Cleanup and renderer restoration are attempted despite probe, owner or journal
  failure. Matching auto-respawn is accepted without interference. A restored
  renderer must have matching credentials and remain stable for three seconds.
- A persistent private journal and non-stealable lock. Stuck/unverified probes,
  unsafe recovery files, duplicate engines, changed credentials or failed/stuttering
  relaunch leave `recovery-blocked`, retaining the lock for investigation.

## Important recovery separation

Trial checks and recovery checks are deliberately different. A deleted/changed
probe, user preference change or newly low free-space condition aborts the trial
but does not prevent a renderer restoration attempt. Changed Home/bootstrap or
vendor launch/renderer bytes still block automatic launch. The supervisor does
not overwrite files to resolve concurrent edits.

Similarly, an error writing the `restoring` journal phase must not skip the actual
restore attempt. An error after probe spawn must retain the child handle so cleanup
can still be attempted. Owned probe identity is recorded for manual investigation
if it cannot be stopped.

## Validation performed

- **37 new Node tests**: policy fault paths, plan/filesystem/executable preflight,
  and a real detached-process IPC-disconnect fixture.
- **6 existing renderer restart tests**: the reused primitives remain unchanged.
- **10 existing Python/C harness tests**: ABI tooling and invisible-window
  lifecycle checks still pass. No skips in these runs.
- Node syntax checks and repository checks are run before committing.
- Active LSP probes reported no findings for the six new JavaScript files, but
  the server returned **inconclusive**, not confirmed-clean. Do not substitute
  that result for the executable tests.

The real IPC fixture forks a detached host child, performs a simulated renderer
stop, disconnects the owner's actual IPC channel, and verifies restoration plus
final evidence after the disconnect. Renderer actions are in-memory doubles and
temporary marker files: **no real renderer is stopped in this test**. This proves
that the control policy can continue after connection loss on the workstation,
not that TV Phoenix fork/IPC, actual SSH loss, vendor relaunch or graphics cleanup
has passed acceptance.

## Remaining boundary before live execution

The native body still has no attachment entry point. Implement a reviewed wrapper
that checks configuration results, uses the verified existing Fusion world with
`force-slave`, selects the intended layer and releases its root interface. Confirm
runtime loader/libc compatibility before linking the executable. The supervisor
runs that future native probe as a root child with a minimal explicit environment;
this does not settle the final launcher's process identity or buffer transport.

Then validate the staged dependency tree and the detached guardian on the TV,
make fresh ownership/context checks, and arrange an operator-watched bounded
trial. `--watching` must not be supplied automatically on the operator's behalf.
First test normal cleanup; crash injection remains a separate acceptance step.

A guardian SIGKILL, power loss, kernel I/O hang, or shared graphics corruption is
not repaired by this mechanism. There is no automatic reboot, startup edit,
partition write, global graphics reset or claim of visible UI recovery merely
because a replacement process exists.
