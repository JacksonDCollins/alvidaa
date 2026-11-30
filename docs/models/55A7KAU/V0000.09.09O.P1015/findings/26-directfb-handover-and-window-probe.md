# Controlled renderer handover and invisible-window preparation

The operator clarified that the goal is to replace Home, not maintain permanent
coexistence with it, and authorized the revised controlled-handover investigation.
The controlled-handover research plan permitted temporarily
stopping only the identified renderer **after independent restoration is armed**.
This pass did not stop it or run any graphics code on the TV.

## Renderer and recovery boundaries

Read-only metadata confirmed:

- `hisenseUI` runs from `/opt/hisenseUI/bin/hisenseUI` as UID/GID 311.
- `systemserver`, `tvmain` and `/basic/app_man` are separate processes; they must
  not be stopped for a renderer experiment. Process separation alone does not
  identify the Fusion master or prove every shared service tolerates a restart.
- Home and bootstrap hashes still matched the recorded deployment. `/APPS` had
  88,092,672 bytes available, above the unchanged 64 MiB reserve.
- The inspected recovery executable hashes are:
  - `/opt/hisenseUI/startgui.sh`:
    `933c7abf16551454e6f02ed0ca2ea501a79afe9b9455707d2eb9855b8a235a38`
  - `/usr/local/bin/secure_exec`:
    `56d583ec6362d1c601d9da91d684fd30ca492c229d3e710fb36931506e63d06f`

Audited the existing `restartEngine`/`vendorOps` code: it checks renderer process
identity and credentials, uses SIGTERM without forced escalation, refuses duplicate
launches, restores through the vendor launch path using captured environment, and
checks replacement credentials and stability. Reuse those safeguards. The
standalone **stock** restart command checks stock file hashes and is not appropriate
for the customized installation; do not bypass those checks to reuse its CLI.

That restart helper is not by itself a hold-open graphics-test supervisor. A new
wrapper must arm restoration before any stop, detect auto-respawn, retain launch
context privately in memory, and survive SSH-client loss. No such live wrapper
was executed or claimed complete here. Shell-hosted Settings may be unavailable
while the renderer is deliberately stopped; restoration and visual acceptance
are required afterward.

## Installed window-manager evidence

Copied the mapped default WM module read-only into private workstation firmware
storage. File size: 51,804 bytes. SHA-256:

```text
00335df4f36f65e8049030ad6105fac5f154a7a3cc54d292504242f1d5d1562d
```

Unlike the main DirectFB library, this module retains useful local symbol names.
Static disassembly establishes:

- `wm_add_window` calls the installed focus-update and display-update functions;
  creation is not a read-only operation.
- `window_at_pointer.constprop.0` skips zero-opacity windows and tests the
  `0x1000` ghost-option bit. This matches `DWOP_GHOST` in the vendor header.
- `update_focus.part.0.isra.0` has an unchanged-target fast path. Excluding our
  window from focus selection is useful, but not proof that unrelated focus
  changes cannot occur concurrently.
- `wm_preconfigure_window` rejects a nonzero parent association but does not
  rewrite opacity/options in the inspected implementation.
- `wm_remove_window` calls the installed withdrawal implementation and removes
  grabs/list entries. Normal cleanup still differs from untested crash cleanup.

The installed `dfb_window_create` reads window-description options at offset 36
when flag `0x100` is set. The matching source zero-initializes `CoreWindowConfig`,
including opacity, and applies description options **before** invoking WM insertion.
Thus the useful first recipe is a small invisible window with `DWOP_GHOST` present
in its creation description, not a later `SetOptions` call.

Expanded the compile-only ABI report to 44 records. Candidate measurements include:

| Item | Value |
| --- | --- |
| `sizeof(DFBWindowDescription)` | 60 |
| `DFBWindowDescription.options` offset | 36 |
| `DWDESC_OPTIONS` | `0x100` |
| `DWOP_GHOST` | `0x1000` |
| `IDirectFBWindow.GetOpacity` offset | 96 |

For opacity readback, the installed constructor stores the offset-96 function
pointer resolving to `0x5e5d9` in the `/mslib` image. Its code reads the core
window's opacity at offset `0xc0` and writes one byte to the supplied output
pointer. This supports the particular readback method used by the prepared body;
it is not a blanket ABI or lifetime guarantee.

## Compile-only experiment body

Added [window-probe.c](../../../../../tools/directfb-research/window-probe.c).
It accepts an already verified slave connection and caller-selected existing layer:

1. Acquire the layer.
2. Create a 64×32 window at (32, 32), with ghost options set in the description.
3. Read opacity and fail if it is not zero.
4. Attempt hide, Destroy, window Release and layer Release in order, preserving
   the first error even if later cleanup also fails.

It does not obtain a surface, render, request focus/input, change cooperative level
or display mode, initialize DirectFB, or stop any process. It has **no main or
attachment code** and is compiled only into a relocatable ARM object. This is
preparation for an experiment, not evidence that a window has worked on the TV.

A host-only harness uses deliberately non-ABI-compatible fake interfaces to test
13 lifecycle scenarios: normal flow, each of seven API failures, multiple cleanup
failures, unexpected opacity, missing layer/window handles and null connection.
These tests establish call ordering and error handling, not vendor behavior,
hang handling, focus stability or crash reclamation.

## Validation and next step

Ten test cases passed with no skips, including the 13-scenario C harness. Both the
ABI data object and window lifecycle body cross-compiled against the original
vendor headers for ARM hard-float with `-Wall -Wextra -Werror`. Active LSP checks
for all five changed C/header/Python code files reported no diagnostics.

Next implement/review the independently supervised attachment/restoration wrapper
and its failure tests, then make fresh ownership/context checks for a bounded
live trial. Prefer keeping Home running if it is straightforward; otherwise use
the authorized renderer-only handover rather than requiring permanent coexistence.
Do not invent a throwaway entry point that skips restoration to run this body.

No TV files, startup, services, inputs or display state were changed. The TV work
was limited to process/hash/free-space reads and copying the installed WM module.
No graphics initialization, visible window or EGL execution had
been tested at this milestone.
