# Native settings RPC adapter — offline implementation, qualification OFF

This is a concrete C++11 transport/executor, not a second callback-only adapter.
It is **not target qualification, firmware parity, or forced-death recovery**.
No TV, LAN, SDK execution, vendor-library execution, credential read, deployment,
startup modification or commit was used to develop it.

## What is connected

- `native_settings_rpc.hpp` binds the saved vendor numeric, string, string-vector
  and action ABI to the **existing** `NativeModelService` root through a friend.
  Every model call, including the original model service methods, shares one
  recursive RPC gate. Observer queues use separate mutexes; no observer callback
  calls into the root or takes that gate. The model must outlive the transport.
- Its externally selectable vocabulary is `Contract`, never a metadata-supplied
  key. Writes rebuild/validate the fixed recipe and select a stage by index.
  Integer and string setters, and actions with positional string arguments,
  call real resolved vendor functions. Action notifications are queued against
  generation, sequence, stage **and vendor request ID**, including callbacks
  arriving synchronously during invoke. Notification existence/empty results
  are **not** acceptance or settled completion. Argument values are not logged
  or copied out of result notifications.
- Factual reads cover all scalar descriptors (numeric value/min/max), network
  link/address, the bounded source/input-lock list, and the firmware DVB-T
  channel-number list. A list is not a country/source/resource qualification.
  New scalar choices/ranges do not become writable from SDK discoverability.
- `native_settings_adapter.hpp` supplies real cached `read`, bounded `submit`,
  correlated `poll`, and acknowledged `cancel`. One worker performs RPC; the
  render thread never waits for RPC from these callbacks. Submission captures
  an expiring physical-confirmation capability and owner epoch. Execution
  rechecks policy, resources (the existing conservative model policy), source
  event revision, ranges, prior value, lease, and ownership before mutation.
  Replay, stale revision, stale epoch, stale source and unsupported IDs fail
  closed. Source-event revision is an ownership/staleness guard, **not** a numeric
  setting revision or proof that this request caused a value change.
- For the nine legacy scalar IDs only, the executor can submit one setter,
  await observed desired state, or restore the admitted original value on
  cancellation within the same owner/policy/source scope and await that state.
  A setter return, elapsed time, or a mismatched reply never completes work.
  Losing policy/ownership after mutation quarantines it, rather than claiming
  rollback or making new writes under a foreign owner.

### Deliberately disabled

`RpcQualification` defaults both facts to false. The parent-only local
`settings_qualification` in `native_replacement.cpp` is the integration seam;
there is no environment, command, JSON or UI switch. Until the parent supplies
qualified facts, **no settings worker is started and no new adapter is installed**;
the existing nine-control reader/writer lane remains intact.

1. `serializedWorkerReads` requires qualification of per-thread OSAL init,
   shared-root serialization, callback/disconnect lifetime and bounded model
   calls. The worker calls the existing `cspOsalInitThread` entry before RPC.
2. `legacyScalarObservedWrites` additionally requires qualification of ordered,
   non-optimistic readback and cancellation/restoration for those nine controls.
   This is not established by existing on-target range reads. A fresh access
   connection is used for each read, but the root may reuse a cached access;
   reconnect is **not assumed** to be authoritative backend refresh.

**Important getter evidence:** the saved `AccessNumericIntegerImpl::getValue`
reads a cached value at access offset `0x54` after state `0x40 == 1`. Neither
repeating it nor calling it after a setter proves backend settlement. The worker
write fact must stay false until post-submission backend observation and absence
of delayed/optimistic writes are independently established. Host tests establish
executor behavior with an ordered fake, not this missing vendor property.

**Numeric setter ABI correction:** `setValue(int)` returns a signed integer,
not void. The binding now propagates nonzero send failures. Static client evidence
shows no optimistic cache update, but zero only acknowledges the client send call,
not backend application or settlement. The adapter retains uncertainty after an
admitted failure; it does not fabricate a clean rejection. Numeric callbacks carry
values without setter request IDs, so ordering/completion qualification is still
missing.

All new persistent/workflow operations remain hard-disabled even if both legacy
facts are true: network configuration/scanning, PIN confirmation/change, input
locks, Bluetooth, tuning and channel editing. No qualification flag in this
implementation enables them. Source admission/scan barriers, mixed
`StringThenIntegers`, secret writes/actions, PIN verdicts/grants, pairing verdicts,
and workflow rollback/recovery are **not implemented as executable operations**.
The lower transport's non-secret string/action stage support is tested but is
not exposed as workflow permission by the installed adapter.

No PIN grant can be issued or consumed, so `revoke` is synchronously idempotent
with an empty grant set and pairing always refuses. Secret-bearing requests are
rejected **before copying any request fields**. Accepted requests copy only
fixed scalar fields and retain no borrowed secret pointer. Saved PIN/password
keys have no read path. Consequently there is no private secret transport copy
requiring deferred erasure; do not add secret execution without a scrubbed-buffer,
authoritative-verdict and recovery implementation. This is an explicit incomplete
scope, not a claim of functional PIN workflows.

String/vector result lengths are checked, vector size is preflighted and checked
again, and only bounded results enter the UI cache. Vendor `getValue(string&)`
and `getVector(vector&)` own allocation and have no caller-length argument;
these checks cannot bound the vendor's internal allocation or eliminate a
size/getVector race. A parent read-only probe must qualify that behavior. No
untrusted network-fed key reaches those functions.

## Mutation admission and revocation acknowledgment

`NativeSettingsRpc::execute(..., Tag, Admission)` requires an admission callback
at the final mutation boundary, after the shared RPC gate and access attachment.
The adapter atomically reserves in-flight/uncertain work there and releases its
state mutex before invoking vendor code. A check performed only before attachment
is insufficient: ownership may be revoked while attachment blocks.

`ownership(bool, epoch)` returns **quiescence**, not permission. False means an
admitted or uncertain mutation remains outstanding. Revocation invalidates new
admission immediately without waiting for RPC; ignoring its result means only
revocation was requested. Exceptions after admission cannot become settled
rejection, and rollback cannot regain an old ownership epoch. Native graceful
release, app departure and final close check this acknowledgment as well as the
UI suspension/close result. Permission-refresh callers do not claim settlement.

Both previously reproduced host-level races have been independently re-tested
and closed; this does not establish vendor settlement or enable either fact.

## Pre-teardown lifecycle integration

`launcher_presentation.prepare_release(context, forced)` is optional (legacy
zero-initialized presentations keep their behavior). Returns:

- `1`: settled; resource release and the normal released receipt may proceed.
- `0`: retain opacity/window/surface/events/layer and UI/context; poll, wait,
  retry. No new input or drawing while cancellation is settling.
- `-1`: forced ownership loss; release owned graphics but **do not issue the
  clean-release receipt**. This is not rollback or graceful acceptance.

`window.c` invokes it **before** any teardown, including failure paths. Real
window close/lost-focus/destroy events and rendering failures carry `forced`.
Lifecycle events continue to be drained during refusal and once more after
reported settlement, without admitting gestures or drawing. A full bounded batch
is not an empty queue. Forced loss suppresses the clean receipt regardless of the
callback's response; observed destruction suppresses opacity/destroy calls.
`Presentation` connects this barrier to refusal-aware `suspend`. The native
entry wrapper also checks external application focus/cancellation on every
retry, revoking the worker owner capability before forced cleanup. The emulator
wrapper distinguishes signal-forced shutdown from ordinary handoff. Both
outgoing native app intents check suspend before dispatch. Both entry points
check close before nulling the UI pointer. A refused final native close retains
UI/adapter/root and reports forced process exit rather than freeing them or
claiming recovery. SIGKILL/crash remains outside graceful refusal: **persistent
operations must not be enabled without independent supervisor recovery**.

All live `launcher_presentation` initializers were inspected: Presentation sets
the callback explicitly; FMTV's two constructors use `calloc`; native/emulator
wrappers copy the complete initialized structure. Rebuild every consumer after
this source-interface extension (it is not a binary ABI-compatible change).

## Exact saved ABI bindings

Static `readelf -Ws`, without loading the saved library, verified these exports:

| Operation | Export suffix within `lomodelrpc` |
|---|---|
| numeric value/min/max | `24AccessNumericIntegerImpl8getValueEv`, `6getMinEv`, `6getMaxEv` |
| numeric setter | `24AccessNumericIntegerImpl8setValueEi` |
| string getter | `16AccessStringImpl8getValueERNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE` |
| string setter | `16AccessStringImpl8setValueERKNSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEE` |
| vector size | `22AccessVectorStringImpl7getSizeERi` |
| vector read | `22AccessVectorStringImpl9getVectorERSt6vectorINSt7__cxx1112basic_stringIcSt11char_traitsIcESaIcEEESaIS7_EE` |
| action | `16AccessActionImpl6invokeERjRKSt6vectorIN10lomodelapi8ArgumentESaIS4_EE` |

The full `_ZN10lomodelrpc...` spellings and exact function-pointer signatures are
in `NativeSettingsRpc`. Existing `lomodelapi::Argument` is the recovered 28-byte
ARM C++11 structure: zero reserved fields, signed-byte positional **index**, then
`std::string`; index is not an integer/string type tag. A channel attribute's
mixed SDK argument conversion must not be fabricated from that layout.

Parent-supplied static numeric observer evidence supports `changed(int)` at
vtable offset `0x0c` (instruction `4198f7f8`), value from `0x54`; this implementation
does not install that untested observer or change `native_model_interface.hpp`.
A parent-only read-only notification probe is the next evidence step.

## Smallest parent-only qualification/probe plan

No probe here sends a mutation. Use an identity-checked owner-controlled process,
no reboot reset, never a second model/MQTT owner. Store only non-secret receipts.

1. **Thread/lifetime probe:** construct transport against the existing root;
   with only `serializedWorkerReads` as the prospective fact, call worker
   `initializeWorker`, `read(Volume)`, `ownership`, `policy`; concurrently exercise
   original *read-only* service reads under the same gate. Record connect/type,
   durations, getter min/value/max, source event revision before/after, callback
   thread, invalidation and disconnect acknowledgement. Stop/join worker before
   root destruction. Bound disconnect/teardown externally without reboot. Do not
   install the new GUI adapter merely to perform this qualification probe.
2. **Numeric notification/ordering:** parent-owned read-only probe, fixed
   `kilby.sl2.i32.sound.main.volume` (type 1), attach candidate
   `ObserverNumericInteger`, verify runtime vendor RTTI separately from actual
   backend delivery. Existing cache entries do not promise an initial replay;
   a quiet wait is inconclusive. Retain observer storage through process exit
   until disconnect lifetime is independently established; a quiet interval is
   not destruction proof. The read-only RTTI discriminator passed on target,
   without observing a numeric callback. Then, separately and only with owner
   consent/recovery, investigate access reuse and backend notifications around one reversible legacy
   scalar write/restore. Receipt must contain owner epoch, UI generation/sequence,
   fixed ID, source guard revision, stage (apply/restore), connection identity,
   baseline notification sequence, later notification sequence/value, setter
   return time, independent backend outcome, invalidation/disconnect and restored
   state. Until this proves no later side effects, keep write qualification false.
   Use `controls[0].key` as the source of truth; it is
   `kilby.sl2.i32.sound.main.volume` in this snapshot.
3. **Other implemented factual reads:** first query exact runtime type, then
   bounded read only: scalar descriptor keys (1); `kilby.sl2.i32.network.enum.link`
   (1); `kilby.sl2.str.network.ip-address` (2);
   `kilby.sl2.vstr.source.input.name` (4, groups of four);
   `kilby.sl2.str.parental.lock.inputSource` (2, complete token set);
   `kilby.sl2.vstr.get.dvbt.channel.number` (4). Capture sizes/alignment, source and
   country applicability without declaring setters qualified.
4. **Missing verdict mappings, types only first:** SDK identities include
   `kilby.sl2.vstr.parental.lock.pin.request` (vector string candidate) and
   `kilby.sl2.action.parental.lock.pin.request.confirm` (action candidate).
   `kilby.sl2.i32.parental.lock.pin.ui.notice` is ruled out as a verdict: static
   analysis establishes persisted Boolean UI configuration with a registered
   setter, initialization/restoration/reset writers, and no challenge identity.
   Neither its value nor a fresh transition authenticates a PIN.
   Do **not** read vector contents until source inspection excludes stored/input
   PINs. Need challenge identity/lease, optional argument semantics, retry/lockout
   and authoritative accept/reject mapping correlated to vendor request plus UI
   generation/sequence. A PIN-change receipt must also have a short-lived,
   single-use authorization scoped to ChangePin and independent recovery.
5. **Still-disabled network/Bluetooth/tuning classes:** identify, do not start:
   network scan `kilby.sl2.i32.network.enum.access-points.search`, link/interface
   state `kilby.sl2.i32.network.enum.link` /
   `kilby.sl2.i32.network.enum.interface.state`; AP vectors
   `kilby.sl2.vstr.network.access-points.ssid` / `.bssid` and
   `kilby.sl2.vint32.network.access-points.encrypted` / `.signal` (integer-vector
   ABI is not implemented here). Bluetooth `kilby.sl2.vstr.bluetooth.device.list`,
   `.pairing.info`, `.pairing.passkey` need schema/privacy review before contents.
   Tuning `kilby.sl2.action.source.channel.search`,
   `kilby.sl2.str.source.channel.search.apm.app.state`,
   `kilby.sl2.i32.channel.search.running` need a source-admission timestamp receipt,
   scan identity, stop/finish acknowledgement and preservation/restoration of
   prior channel data. No guessed idle sample is admission or completion.
   For every class, require a separately supplied recovery contract covering
   cancellation, rollback, lost connection/ownership and forced process death
   **before** adding an executable qualification path.

## Host checks

```sh
python3 -m unittest discover -s backends/directfb-launcher -p test_native_settings_adapter.py
python3 -m unittest discover -s backends/directfb-launcher -p test_native_settings.py
ALVIDAA_SETTINGS_TEST_ASSETS=/tmp/alvidaa-native-assets \
  python3 -m unittest discover -s backends/directfb-launcher -p test_native_settings_workflows.py
python3 -m unittest discover -s backends/directfb-launcher -p test_native_model_service.py
```

The new tests compile C++11 with warnings-as-errors, call the actual RPC argument
builder using injected ABI functions, and exercise bounded reads, fixed integer/
string/action arguments, early/stale/mismatched observer events, no setter-return
success, observed completion, policy denial, revocation/replay, unsupported
workflows and invalid secret pointers (rejected without dereference), cancellation
and nonblocking callbacks while RPC is blocked. The real `window.c` plus host
DirectFB fake proves retention of all four renderer resources on refusal, polling
until settlement, no clean receipt after forced loss, and legacy behavior. The
existing 92-failure window regression also passes with emulator headers.

Teardown: remove these source changes after a successful settings close, stop/join
the worker, destroy transport, then destroy model root. No installed artifact was
created. Unknown target latency/cache/disconnect semantics, unavailable recovery
and disabled workflows are remaining prerequisites, not success claims.
