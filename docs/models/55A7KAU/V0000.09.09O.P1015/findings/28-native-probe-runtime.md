# Native attachment entry point and TV runtime checks

> This is the pre-trial checkpoint. Subsequent operator-watched attachment and
> invisible-window results are recorded in [findings 29](29-directfb-live-trials.md).

Following the [supervisor](27-graphics-trial-supervisor.md), added
`tools/directfb-research/native-entry.c` and a bounded diagnostic channel.
**No DirectFB initialization, window creation or renderer stop has occurred in
this pass.** The executable has run only its no-graphics runtime check and
unguarded-invocation refusal paths.

## Native entry point

- Runtime-check mode prints libc version/pointer size and returns before vendor
  `dlopen`. Only libc and libdl are linked dependencies.
- Graphics modes require root, an explicit parent-PID environment marker matching
  the live parent, diagnostic fd 3, and existing `/proc/fusion/0`. The marker is
  an accidental-invocation guard, not a security boundary against root.
- Opens the installed `/mslib/libdirectfb-1.4.so.0.2.0`, checks required exports and
  `DirectFBCheckVersion(1,4,2)`, and supplies its own one-element initialization argv.
- Checks each option result: `session=0`, `force-slave`, `no-init-layer`,
  `no-sighandler`. Attachment-only is the default trial mode. The optional invisible
  window mode calls the existing tested body using `DLID_PRIMARY` (the configured
  primary layer, not a claim about physical display ownership).
- Releases the root interface, preserves failures and checks cancellation between
  operations. SIGTERM requests cooperative cancellation; a stuck library call
  remains a supervisor-blocked case, not permission to force-kill TV services.
- Emits only fixed 16-byte numeric diagnostic packets on fd 3. Vendor stdout/stderr
  remain discarded. The supervisor caps received bytes and requires a complete,
  valid matching-mode report as well as exit zero. This is API/process evidence,
  not visual acceptance or proof of full ABI compatibility.

## Actual TV checks

The copied libc identifies itself as GNU libc 2.31. Its symbol-version table also
contains 2.32 labels; that alone does not establish general 2.32 compatibility.
Built with Zig 0.17.0 targeting `arm-linux-gnueabihf.2.17`. The stripped executable
is **6,388 bytes**, ARM EABI5 hard-float, uses `/lib/ld-linux-armhf.so.3`, and imports
only GLIBC_2.4-versioned symbols from libc/libdl.

Probe SHA-256:
`67b0e5569371c236342bf693a78af666cbeb744e45ac04786bdbddbfba8736db`.

Staged under `/var/local/alvidaa/graphics-probes/<sha256>/probe`, with checked
ownership, permissions, canonical paths, exact hashes and existing-trial exclusion.
Running `--runtime-check` returned zero and:

```text
ALVIDAA_RUNTIME_OK libc=2.31 pointer=4
```

This also passed with the final trial library environment. Direct execution of
`--attach-only` and `--invisible-window` without the guardian marker returned 65;
an unknown option returned 64. These paths return before vendor loading.

The existing detached IPC fixture also ran under the TV's Phoenix executable.
After actual IPC disconnection, the child recorded `aborted`,
`OWNER_DISCONNECTED_OR_CANCELLED`, and its **synthetic** `fixture-replacement`.
Its renderer operations are test doubles: no actual Home stop/restart occurred.
This validates Phoenix fork/IPC continuation, not actual SSH loss or vendor recovery.

## Library-search trap found before attachment

A simple first-match scan of `LD_LIBRARY_PATH` suggested `/mslib` Fusion. That
was **not an observed dynamic load**: the DirectFB ELF has legacy DT_RPATH
`/lib:/vendor/lib/utopia:/vendor/lib:/vendor/lib/directfb`, whose precedence also
matters. The `/mslib` Fusion file differs from the previously audited vendor copy
(62,772 versus 64,748 bytes); do not infer equivalent behavior from names.

Fresh Home mappings instead show:

- `/mslib/libdirectfb-1.4.so.0.2.0`
- `/vendor/lib/directfb/libfusion-1.4.so.0.2.0`
- `/vendor/lib/directfb/libdirect-1.4.so.0.2.0`
- vendor default WM, MStar MI graphics driver and devmem system module.

Aligned the explicit trial library path vendor-first, retained the absolute
DirectFB path, and pinned the vendor support libraries, WM and `/config/directfbrc`
in the plan. The configuration specifies devmem, the vendor module directory and
input-event layer 1. It does not establish Fusion master or active-context ownership.
The first staged plan was retired before any graphics execution; the corrected
controller passed read-only preflight. Actual probe mappings still need checking
when graphics initialization is authorized.

## Preservation and rollback

Home remained PID 30468/UID 311/start-time 8336107. `systemserver` 307, `tvmain` 309
and `app_man` 853 were unchanged in the fresh snapshot. These are observations,
not reusable authority to signal a PID. Home/bootstrap/preferences hashes matched
the prior baseline. `/APPS` still had 88,092,672 bytes free.

Only additive private research artifacts and retirement of our own earlier plan
were written under `/var/local/alvidaa/graphics-probes/`. No startup, deployment,
preferences, feed, partitions or vendor files were modified. Private manifests,
source hashes, copied libraries and trial receipts are under
`firmware/55a7kau-09.09o/linux-gui-recon/`.

Teardown: confirm no active graphics trial or process using these artifacts;
verify the recorded manifests/hashes, then remove only the known probe/controller
files and empty directories created by this pass. Preserve any live-trial journal
or unknown/concurrently changed file. Removing these artifacts needs no Home
restore and changes no startup behavior.

## Validation and control-path fix

49 Node tests and 11 Python/C harness tests passed without skips, including
18 new native-entry scenarios. The real cross-link used the original vendor
headers with `-Wall -Wextra -Werror`. Repository checks passed. Active diagnostics
confirmed ten changed files clean and left two inconclusive, with no reported
findings; a reserved-name lint hit on the standardized `_POSIX_C_SOURCE` feature
macro was marked false-positive, not worked around.

A synthetic EMFILE spawn test exposed a control-path hazard: an unsuccessful
spawn may have no stdio array. The adapter must still await its error promise,
not throw while accessing the missing channel and leave an unhandled rejection.
Fixed and tested this before graphics execution; no real TV EMFILE was observed.
The updated controller passed TV preflight, and both superseded plans were retired.

## Remaining gate

An operator-watched, five-second **coexist / attachment-only** trial is prepared.
It must arm the guardian first and leave the current renderer running. No automatic
handover or escalation is authorized by an attachment failure. Hidden-window,
visual recovery, real SSH-disconnect recovery and EGL tests remain separate.
