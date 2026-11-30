# Standalone native bootstrap and read-only app-state query

## Result

**The native bootstrap gate is now verified on the TV.** A standalone ARM C++
process running as UID/GID 311 initializes the firmware's framework and
application-manager client, then reads native source/app-state properties.
It does not load `hisenseUI`, use its JavaScript SDK, or register an application.

This resolves the standalone-bootstrap blocker recorded in
[finding 72](72-replacement-bootstrap-contract.md). It does **not** verify GUI
removal, replacement app registration, focus/input ownership, app launch/return,
keepalive activation or a production shutdown contract. The original GUI
remained running during these tests.

Reviewable source:
[`native_query_probe.cpp`](../../../../../backends/directfb-launcher/native_query_probe.cpp).
This is a firmware-specific, one-shot research probe, not the replacement's
production entry point. It is deliberately outside the renderer build/package.

## Verified initialization sequence

1. Link pthread support at executable startup, as shipped native clients do.
   Do not rely solely on loading `libpthread` transitively through a later
   `dlopen`.
2. Initialize CSP OSAL once and for the current thread.
3. **Call `cspDebugInit()` before initializing the transport.**
4. Construct the firmware's `lmq::r2::tcp::Proxy`, using the native defaults
   `127.0.0.1` and port string `12321`, then initialize it.
   These strings are host and port, not an existing application's identity.
5. Obtain the native `frame::Process` handle, install the proxy's LMQ server,
   and spawn the framework task.
6. Call the native `ApmClientProxy::CreateAppManagerProxy()` factory, then
   `AppManagerClient::getInstance()`. The returned client is non-null.
7. Create a native remote-model root on that server, query metadata, connect
   read handles with a null observer, read their values, disconnect them and
   destroy the model root.

The opaque proxy allocation size, eight-byte Process handle, ARM hidden-return
convention, string type discriminator and model-access pointer adjustment were
recovered from the shipped implementations. The probe's ABI assertion requires
32-bit pointers and the 24-byte C++11 string layout. Its controller pins the
native libraries and executable before execution. These are not portable SDK
headers or a claim of compatibility with another firmware.

The native model broker explicitly supports null observers for both connection
and disconnection; no guessed observer vtable is installed. The probe's model
read interface is checked to be the primary interface before calling its getter.

## Why the query uses model RPC

`AppManagerClient::getAppStatus(caller, target, output)` is not a
registration-free query: the manager finds the **caller** in its application
registry to deliver the status notification. Using `launcher` or Phoenix as
that caller would impersonate an existing app and route the reply elsewhere.

Instead, this test uses the same native transport to read:

- `kilby.sl2.str.source.app.current`
- `kilby.sl2.str.source.app.status`

Metadata controls also distinguish the existing integer volume property (type
1) from a deliberately nonexistent property (type 0). No volume value is set.
The source/app-state properties have string type 2.

Both final accepted runs returned `sourceName: dmp` and
`appId: QDA, appStatus: paused`. These are **model-state observations**, not
proof of which screen was visible, what process survived underneath it, or a
valid return-to-launcher event. They must not replace the owned return-event
contract in `app_session.cjs`.

## Failure found and corrected

Early diagnostic attempts did not succeed:

- The initial probe aborted with `free(): invalid pointer`.
- After adding explicit startup pthread linkage, the probe faulted during
  proxy initialization. A bounded backtrace from that owned process identified
  `cspDebugCheckLevelGetFrameAndChunk`, called from the TCP proxy's connection
  path.
- Static inspection identified the no-argument `cspDebugInit()` entry point.
  Adding that initialization eliminated the observed fault and allowed the
  complete bootstrap and model queries to finish.

The first abort's precise allocation fault was not independently isolated;
explicit pthread linkage plus CSP debug initialization is the verified working
sequence. No vendor process was restarted to obtain it. Diagnostic fault
handlers were removed from the final reviewable probe.

## Final acceptance and containment

The final source was cross-built with GCC 15.3.0 for ARM hard-float, the verified
private sysroot, and `-Wall -Wextra -Werror`. It requires GLIBC 2.4 and
GLIBCXX 3.4.21 at most; native libraries remain supplied by the firmware.

- Source SHA256:
  `4dba0611fc64904f023d80de9e8dce3efc2f99c0ea9f4f8322aebeee0aba5c1f`
- Executable: 19,128 bytes, SHA256
  `bf4006c8341cd4e7ec665b9fd8675400e662be654eca0628c1cd54fef56f5806`
- Two consecutive final live runs exited **0**, with all ordered receipts,
  metadata controls and both app-state JSON values validated.
- An invalid-entry test exited **125** before native initialization, with no
  startup receipts.
- All three final runs preserved the exact identities and start times of
  `systemserver`, `tvmain`, `hisenseUI` and `/basic/app_man`.
- Every owned stage was removed after its child exited.
- Existing regression suites passed: 14 native tests and 84 JavaScript tests.
  Repository checks, new document links and source/binary hash checks passed.

Host-target clangd reports the intentional 32-bit ABI assertion when inspecting
this ARM-only source as x86-64. That target mismatch was marked false-positive;
the actual ARM cross-build with warnings as errors passed. The guard was not
removed to make a host analysis look clean.

The root controller creates a new root-owned stage under canonical sticky
`/dev/shm`, pins its contents, then starts the probe. Earlier diagnostic stages
under `/tmp` were removed; the accepted runs do not rely on that non-sticky
symlink as their staging parent.

Before loading framework libraries, the probe validates its separate fd3
receipt channel, clears supplementary groups, drops to UID/GID 311, enables
`NO_NEW_PRIVS`, and arms parent-death termination. Bounds are 12 seconds wall
clock, 5 seconds CPU, 192 MiB address space and no core dumps. The controller
has a separate 15-second fallback guarded by the owned child's start time and
executable identity. Vendor stdout/stderr are separate from machine receipts.

After disconnecting read handles and destroying the model root, this one-shot
probe uses `_exit` to terminate all remaining framework threads together. It
does not destroy the transport beneath a running task or claim that the
production persistent-process shutdown sequence is solved.

No app registration, start/stop/suspend/resume/focus request, graphics operation,
input injection, launch override, firmware configuration edit or boot change
was performed by the probe. No vendor binary was overwritten or redistributed.

## Reproduction evidence

Private evidence is in
`firmware/55a7kau-09.09o/directfb-launcher/independence-audit-002/`:

- `build-query.py` cross-builds the reviewable source against the private
  toolchain/sysroot and records source, binary and native-library hashes.
- `run-query.py` performs pinning, bounded execution, receipt/value validation,
  exact vendor-process comparisons and stage teardown; `--invalid` exercises
  early argument rejection.
- `query-trial-20261113T064642Z.json` and
  `query-trial-20261113T064645Z.json` are the final successful runs.
- `query-trial-20261113T064647Z.json` is the final rejection test.
- The earlier trial records and static disassembly retain the failure evidence.

The executable, firmware libraries, native evidence and local toolchain paths
are private build inputs, not checked-in runtime dependencies. The existing
root-gated renderer remains unchanged: this probe does not make it a drop-in
UID-311 GUI replacement.
