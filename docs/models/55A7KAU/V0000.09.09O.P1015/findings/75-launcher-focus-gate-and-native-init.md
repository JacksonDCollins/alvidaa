# Native replacement: launcher focus exception and DirectFB initialization

Profile: **55A7KAU / V0000.09.09O.P1015**, 2026-11-13.

> **Follow-up:** [finding 76](76-native-gui-absent-rendering-and-input.md) resolves
> the device-group initialization failure and verifies GUI-absent rendering/input
> in two same-boot trials. The results below describe the earlier investigation.

## Scope and result at this stage

`backends/directfb-launcher/native_replacement.cpp` is an experimental native
UID-311 entry point, separate from the root-gated renderer. It uses the verified
framework bootstrap and recovered callback ABI, registers the configured
`launcher` identity only after its original owner has stopped, and attempts a
forced-slave DirectFB connection. App launching remains disconnected.

**The focus gate is fixed and verified live. Rendering is still blocked:**
`DirectFBCreate()` returns **DFB_INIT**, before a window or first frame exists.
Do not describe this as a working GUI replacement or GUI-absent input acceptance.

## What was wrong with the focus gate

The initial replacement waited for `AppInterface::onGetFocus()` after requesting
focus. That was an incorrect startup prerequisite for this firmware's launcher.

Static inspection of the privately pinned `systemserver` shows:

- `ApplicationManager::requestFocus`, at `0x1841fc`, resolves the configured name
  and looks up its registered application proxy.
- The comparison at `0x184440` is against the literal **`launcher`**. The literal
  load is at `0x184434`, with its word at `0x1846f0`; the resolved string is at
  `0x383798`.
- The launcher branch skips `ApmFocusManager::handleGetFocus` at `0x184580`.
  Other names can take that callback-producing branch. The already-focused
  path also need not produce a fresh callback.
- Client `AppManagerClient::requestFocus` forwards through its service interface
  and returns the result. Its own wrapper does not contain a condition wait;
  the indirect transport call is not thereby proved nonblocking.

The replacement now admits this specific role's renderer after a successful
focus-request return. It **does not manufacture an `onGetFocus` notification**,
claim exclusive focus, remove native policy checks, or generalize this exception
to other apps. Failed requests, cancellation and stopped lifecycle state remain
rejected. Host regression tests cover those conditions.

Stage receipts now distinguish registration, the focus call, graphics creation,
renderer entry/return, and unregister. Native return values are recorded. The
signal-handler deadline writes a fixed phase-tagged receipt using `write`, not
stdio, before exiting 124. This distinguishes a blocked native call from an
unregister timeout without relying on vendor logging.

## Live results

Private evidence is under
`firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/`.

### First trial: `takeover-20261113T083828Z`

Stock GUI stopped; bootstrap and registration-call return receipts arrived.
There was no focus callback or first frame. The child exited 124; the three
lower service identities were unchanged before recovery. Those older receipts
were insufficient to localize the timeout precisely.

The old controller requested a reboot. A changed boot ID, restored stock script
hash, stock processes, and disappearance of the temporary mount/payload verified
that recovery. **Wake-on-LAN causality is unproven:** the owner subsequently
reported pressing Power at the same time as the WOL attempt. The private summary
has been corrected; neither WOL necessity nor unattended wake is established.

### Focus fix: `takeover-20261113T112734Z`

ARM binary: 43,264 bytes, SHA-256
`d3473c5c121dbbe82f3cdc23021e97c4920a5b951db46ab0094776f7b05e940c`.

Observed sequence:

1. Original GUI stopped; native bootstrap completed.
2. Registration returned **0**.
3. Focus request returned **0**; the launcher-specific render gate opened.
4. `DirectFBCreate` returned **422552490 (`0x192fa3aa`)**.
5. Unregister returned **0**; child exited **126**.

The matching vendor `direct/result.h` defines `DR__RESULT_BASE = 422552488`,
and `DFB_INIT = DR_INIT = base + 2`. This is a general initialization error,
**not** evidence specifically of access denial or a missing Fusion master.
Vendor stdout/stderr were empty. No rendering or input test was reached.

## Cleanup without reboot

Operator policy now prohibits reboot-based test resets, including watchdog
fallbacks. The private runner and independent watchdog have no reboot or wake
commands. They stop only the lifetime-checked replacement and ordinarily unmount
only the inode-verified launch override; they never force/lazily unmount.

In the second trial, unmounting succeeded, but the stock supervisor did **not**
restore the GUI within 20 seconds. The runner reported failure instead of resetting
power. After a fresh zero-stock-owner check and verification of the original
script and `secure_exec` hashes, an explicit stock launch used:

```
/usr/local/bin/secure_exec hisenseUI /opt/hisenseUI/startgui.sh
```

This restored one UID-311 stock GUI. Follow-up checks verified:

- **same boot ID** as before the trial;
- unchanged identities for `systemserver`, `tvmain`, and `/basic/app_man`;
- original launch script restored, temporary bind mount absent;
- owned temporary payload directory removed;
- HAL screenshot showing stock Home again.

Evidence: `manual-stock-restart-112734.json`, `recovery-no-reboot-112734.json`,
and `takeover-20261113T112734Z-restored.jpg`. The trial summary preserves the initial
supervisor-recovery failure and records the later explicit-launch recovery.
Future controllers must not assume unmount alone guarantees a supervisor restart.

## Other implementation observations

The exported client `keyboardEventProc(DFBInputEvent*)` inspected at `0x42fd7bc4`
is a no-op returning zero. It is not a usable key-forwarding route on this build.
The experimental frontend instead queues observed DirectFB key events into its
renderer; APM key notifications are logged as unsupported, avoiding invented
acknowledgements and duplicate input sources. This path is host-tested, **not
verified GUI-absent on the TV** because graphics initialization failed first.

The real vendor headers redefine `__typeof__` using GNU `typeof`; the private
cross-build therefore uses `-std=gnu++11`. The ARM compilation database supplies
the real Boost/sysroot includes to clangd; host-only include diagnostics must not
be confused with the actual cross-build result.

Validation: 16 native tests, including cleanup acknowledgements, launcher focus
admission and phase-specific deadline receipts; four mocked no-reboot cleanup
tests (owned PID stop, PID reuse, foreign mount rejection, failure without reset).
The previous launcher JavaScript suite contained 84 passing tests.

## Next investigation

Isolate `DFB_INIT` without guessing its cause: compare the same UID-311 forced-slave
connection while stock GUI is present versus absent, and inspect the matching
DirectFB initialization paths/configuration. Do not remove `force-slave`, initialize
layers, assume master ownership, or weaken the original root loader gate as a
shortcut. Persistent lifecycle, system controls, physical IR, playback and
DirectFB → app → DirectFB are still unverified.
