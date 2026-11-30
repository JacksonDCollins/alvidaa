# Native physical-source adapters: disabled until source-specific qualification

## Status and boundary

These are concrete, **host-tested adapters, not a TV-qualified switching or
return feature**. No TV/LAN access, vendor execution, installation, startup
change, reboot, key read, or canonical-tree write was performed. All changes are
new `native_source_*` files. No existing entry point, session, service, settings,
or UI file is modified. There is no app206/stock Home fallback.

Parent-approved direction: inject reviewed source-specific matchers; an absent
or incomplete `Contract` denies admission. Test matchers use conspicuously
fictional strings and are confined to `native_source_tests.cpp`. Do not deploy
those matchers or turn `qualification` into a UI-supplied flag. The profile ID is
an audit label, not proof by itself.

Verified evidence supplied by the parent is limited to type-4 source vectors and
size ABI, IDs TV/AVS/HDMI1/HDMI2/HDMI3, SDK signal-2 meaning, CEC names, current HDMI3,
and captured parental/hotel modes zero. None establishes action acceptance,
resource ownership, physical-source Home/Back, or native readmission. Plex's
empty action-result vector and Home/Exit envelopes are not source contracts.

## Offline source recovery (no binaries executed)

Read-only references were the saved SDK and `native-analysis/all-inputs-app.js`
and `app-service-app.js`. The named `native-analysis/live-tv-app.js` is absent;
the LiveTV source was instead read in memory from
`native-offline-contracts/hisenseUI.tar.gz`, member
`system-ui/apps/live-tv/js/app.js` (no archive extraction or execution).

* SDK `setCurrentSource(e,t,s)` builds `[timestamp,9,e,1]`, with optional serialized
  options. OTT has a different timestamp form; this adapter does not support it.
* `Ys` checks active timeshift: `ks() && (!Hs() || Hs() && !Fs())`, plus
  `Ps() && target === "TV"`. `ks()` is playback state 2 while not recording;
  `Ps()` tests playback state 2. `Hs()` reads permanent-timeshift expansion.
  The adapter is stricter: player and expansion must both be zero, and the
  qualified resource matcher must additionally establish recording/PVR idle.
  It does not stop recordings, synthesize consent, or dismiss PIN dialogs.
* `Ge(t)` assigns SDK-local `Be`. `getMainPlayBlock(scene)` compares that string;
  LiveTV uses it to suppress processing of main-play messages during OTT flows.
  It is **not** native graphics release or exclusive-resource ownership.
* `kilby.sl2.vint.tvservice.askRelease` is exported as `getZiggoAskRelease`, with
  an action exported as `sendZiggoAskRelease`. LiveTV uses the getter for the
  Netherlands/Ziggo main-play case. Zero/absence is a conservative policy check,
  **not** universal proof of released graphics or native readmission. No action
  to acknowledge/override this request is implemented.
* AllInputs `SET_PHYSICAL_INPUT` delegates `LiveTV.open("liveTV", ...)` or
  `LiveTV.invoke("switchOutFromOpApp", ...)`, depending on origin/OpApp state.
  Bare SDK argument recovery therefore does not recover every UI interceptor.
* LiveTV Exit may call `PVR.handleStopTimeshiftOrRecord`, then
  `ApcService.setSource("LAST")`; its Back behavior is channel/UI dependent.
  Those stock application flows do not establish an owned native return.
  They are deliberately not reproduced. No source return action is invented.

## Files and invariant ownership

Under `backends/directfb-launcher/`:

* `native_source_contract.hpp`: typed snapshot, submission, paired key and return
  receipt interfaces; canonical `source:<sourceId>` helpers and injected
  baseline/acknowledgement/pending/active/key/return matchers.
* `native_source_model.hpp`: admission, stable post-release baseline, immediate
  pre-submit policy recheck, exact four-argument invocation, request correlation,
  source-input observer proof, owned return evidence, and request-reuse rejection.
* `native_source_rpc.hpp`: opt-in P1015 native ABI transport, bounded observers,
  type-4 getter/size checks, scalar policy reads and invalidation/race rejection.
  `Resources` is an obligatory fresh owner-thread evidence provider; there is no
  default successful resource result. Loading/construction occurs only on target
  when the parent explicitly integrates it, never in host tests.
* `native_source_supervisor.hpp`: non-rendering adapter over the shared
  `NativeSession` API. It **does not** own a second drawing/launch lifecycle.
* `native_source_tests.cpp`: host tests using fake IO and fictional matchers.

Unknown IDs, unknown lock-list tokens, duplicate IDs, active lock modes, listed
locked targets, consent denial, timeshift, nonzero supported release request,
missing resources, stale/racing state and wrong input fail closed. The entire
input vector is restricted to the five currently known IDs. Same-input selection
is intentionally denied: no new transition/observer evidence would qualify it.
No optional SDK options, OTT, multiview, OpApp or default-input writes are exposed.

`NativeSession` remains the only owner of preparing/releasing/baseline/launching/
activating/native/drawing. An admission denial still closes graphics via the
shared path. A failed display release cannot submit. A submission receipt is not
an ack. An ack must match generation/request, a post-baseline observer revision,
and the qualified argument matcher. Activation additionally requires a fresh
getter snapshot at/after that ack, a post-baseline **input observer** revision
whose value is the target, and a correlated active matcher. Getter equality,
focus alone and source signal presence cannot activate.

Native ownership is freshly polled and checked on notifications. Return has an
additional bounded deadline because the shared session remains `Native` during
cleanup. Only an owned qualified Home/Back pair starts the injected cleanup hook;
only its fresh correlated cleanup/focus receipt can call the shared `returned`.
Physical input remains the selected source during native readmission. Unknown
resource transitions cannot borrow Plex return logic. Failures retain the shared
blocked/teardown path rather than reopening graphics or starting stock Home.

## Required entry-point integration (parent/apps worker)

1. Generalize `NativeSession` with the approved trusted selection predicate and
   selected-route propagation through prepare/launch/observation/wait-return/
   returned. Keep default Plex42 behavior unchanged. Authorize only individual
   source routes backed by a reviewed profile; `physical()` is ID validation,
   **not** a qualification allowlist. The integrated controller now supports
   the trusted predicate, while its default remains strictly 42.
2. Construct `Rpc(existing_lmq_server, fresh_resources)`, `Model(rpc, contract)`
   and `Supervisor<NativeSession>(session, model, monotonic_ms, wall_timestamp_ms,
   begin_owned_return, return_timeout_ms)` on the existing model/session owner
   thread. Retain them through the whole temporary session; destroy RPC observers
   before destroying that server. The timestamp must be a strictly increasing
   nonzero JS-safe integer. No extra server, renderer, or native registration.
3. In the existing `Emit(action,generation,detail)` callback route source
   prepare/state/launch/wait-return to `Supervisor::event`. If consumed, do not
   also route the event to Plex. Forward phase/failure/stop and **all** display and
   close-display events to existing shared handlers. Existing display cleanup
   alone calls `session.released(generation,clean,now)`. Neither model nor remote
   receipts may attest local release. A model baseline is requested only after
   this succeeds. The same local admission/resource gate must still precede
   actual rendering after the shared display event.
4. Drain initial RPC notifications before selection and record their revision
   baseline. Thereafter drain on the owner thread, preserving order. Store every
   raw event in the private qualification evidence accumulator **before** invoking
   any matcher. For each event call
   `observed(generation,event.revision,event.key,event.value)`, then for Result
   call `acknowledgement(generation,event.request,event.revision,event.arguments)`;
   for Error call `action_error(generation,event.request,event.code)`. State
   callbacks are notifications, never calls to `session.observation` directly.
   A failed drain calls `invalidated()`. Never assign a callback a new transaction
   merely because its request is unknown. Match the pending local request; old
   or unsolicited results block. RPC generation comes from that private pending
   submission, not vendor output. Do not use Plex's action observer as evidence.
5. Serialize `Supervisor::tick()` with queue draining and session calls. Do not
   drain callbacks reentrantly inside `invoke`; result delivery can arrive before
   invoke returns, so the RPC queue must retain it until the request is recorded.
   Invoke `tick()` regularly even while native video is active. It supplies
   source return timeout/ownership monitoring only for its own active generation
   and selection. The entry point must continue ticking the shared session for
   app lifecycles; an inactive source supervisor must not inspect or block them.
6. Deliver only candidate, physically owned Home/Back **pairs** as `ReturnKey`.
   Include exact envelope, selection, generation, fresh monotonic time and global
   increasing sequence. Set `Contract::max_receipt_age_ms` only to a reviewed
   bounded capture/dispatch latency; the default zero permits same-millisecond
   receipt handling only. Zero/future timestamps are always rejected. Contract matchers must inspect raw pairing/owner identity;
   neither key names nor the preexisting Plex constants suffice. Other keys stay
   on their existing route. `begin_owned_return` must use the separately qualified
   native focus/resource cleanup operation; until known, leave the contract and
   hook unavailable. It must not invoke stock Home or fabricate a successful
   return. Complete with `returned(ReturnReceipt)` only after source-side cleanup
   and the native focus/resource barrier are freshly witnessed.
7. Matchers must validate the **whole recorded event interval**, including
   competing-app changes that subsequently disappear, not just final strings.
   `Resources` supplies freshly captured native/app/process/PVR/multiview evidence
   and must fail if unknown or stale. Snapshot strings are opaque to generic code;
   stable pre-submit comparison requires a canonical representation without a
   changing receipt timestamp. Keep capture times separately in the accumulator.
   `pending` explicitly allows only qualified in-flight states; it is not
   `return true`. `returned` must account for every event during cleanup as well
   as the final exclusive-resource/focus evidence. Do not expose matchers or
   resource/receipt evidence to UI metadata or unauthenticated JSON commands.

The integrated host suite uses actual `source:HDMI1` routes with the generalized
controller, without translating them to Plex42. Seven test groups now include
Plex scheduling before and after a completed source transaction. Review exposed
an inactive-supervisor bug that blocked Plex; generation/selection scoping and
retirement now prevent source ticks/callbacks from affecting unrelated sessions.
The source model also now compiles under the existing C++11 convention. These
host checks still do not establish production or device qualification.

## Minimal parent-only staged qualification plan

This is a requested evidence plan, not authorization to change TV state here.
Use only the owner's temporary trial/restoration envelope. Establish identity-
checked cleanup and a bounded stop mechanism before any active step. If cleanup
fails, report failure; do not power-cycle, reboot, force resources, touch OTA or
read-only partitions, or use app206/stock Home as fallback.

1. **Read-only baseline:** capture firmware/boot/session/process identities,
   current input/path/app/current-status, exact input tuples and type/size counts,
   consent/parental/hotel/PVR/timeshift/recording values, OpApp/multiview/other
   playback owners, supported/absent Ziggo release state, source subscriptions and
   revision ordering. Establish which resource/focus observations genuinely prove
   sole native ownership and idle competition. Unknown means no action.
2. **Release only:** prove the existing shared native display/input/context
   release completes, with owned worker identity and all local graphics handles
   gone. Capture a fresh unchanged source/lock/resource baseline after release.
   Do not submit if release or the baseline differs. Demonstrate safe bounded
   teardown without a source action before expanding the trial.
3. **One qualified candidate switch:** parent chooses one different unlocked
   physical input with all guards idle. Invoke precisely one timestamped reason-9
   request; record returned request ID, complete action result/error arguments,
   ordered source/input/path/app/status observer events, and subsequent getters.
   Include externally verified resource/focus/competing-app evidence. Missing ack,
   unknown status, unexpected source or timeout is a failure, not a screenshot-
   inferred success. Do not auto-retry. Separately establish applicability to each
   other input; TV is not interchangeable with HDMI because of tuner/PVR paths.
4. **Owned return qualification:** while the selected physical source is active,
   capture one actual Home or Back press/release pair, owner/focus identity and
   timing. Identify the native-owned cleanup/focus operation with no stock Home.
   Capture its request/response where applicable, all intervening model/app
   transitions and process/resource cleanup, unchanged selected physical input,
   native focus restoration, and exclusive graphics readmission gate. Only then
   allow one shared-session display event and verify a clean first frame. Home
   and Back require separate envelope/routing qualification. If no such operation
   is known, stop at evidence collection: no return matcher can yet be enabled.
5. **Negative/repeat checks:** first use host receipts to exercise missing/wrong
   request, wrong input, stale generation/revision, foreign app, lock flip, failed
   release, timeout and missing return cleanup. Never create forbidden states or
   disable safety guards on TV just to test them. A subsequent guarded repeat must
   prove new generation/request/time and no old callback/return replay. Document
   restoration, same boot, no remaining owned temporary mounts/workers, unchanged
   persistent state, and any unqualified cases before enabling a profile.

### Required sanitized receipt schema

Keep secrets out. Use actual ordered observations, not inferred success booleans.
A source profile needs an evidence bundle containing at minimum:

```json
{
  "profile": "reviewed-source-profile-id",
  "firmware": "exact-id",
  "bootIdentity": "sanitized-stable-identity",
  "sessionOwner": "pid-and-start-identity",
  "generation": 1,
  "selection": "source:HDMI1",
  "baseline": {
    "monotonicMs": 0,
    "revision": 0,
    "inputRevision": 0,
    "observedInput": "HDMI3",
    "input": "HDMI3",
    "path": "raw-value",
    "app": "raw-value",
    "status": "raw-value",
    "inputTuples": [],
    "policyReads": [],
    "resourceReads": []
  },
  "graphicsRelease": {"owner": "identity", "orderedCleanupReceipts": []},
  "preSubmit": {"monotonicMs": 0, "revision": 0, "policyReads": [], "resourceReads": []},
  "submission": {"wallTimestampMs": 0, "request": 0, "arguments": []},
  "events": [{"monotonicMs": 0, "revision": 0, "kind": "state-or-result-or-error", "key": "raw-key", "value": "raw-value", "request": 0, "arguments": [], "error": null}],
  "activeSnapshots": [],
  "returnKey": {"generation": 1, "selection": "source:HDMI1", "sequence": 1, "kind": "Home-or-Back", "press": {}, "release": {}, "owner": "identity", "monotonicMs": 0},
  "returnOperation": {"operation": "not-yet-qualified", "orderedReceipts": []},
  "returnSnapshot": {"input": "HDMI1", "policyReads": [], "resourceReads": [], "focusOwner": "identity"},
  "readmission": {"exclusiveResourceReceipts": [], "displayGeneration": 2, "firstFrameReceipt": {}},
  "restoration": {"orderedReceipts": []}
}
```

This is a field schema, **not a successful sample**. Empty arrays/zero timestamps
cannot qualify anything. Each policy/resource read needs key or operation,
type/support status, raw value, owner identity where relevant, monotonic capture
time and error. Action arguments retain index, reserved type/flags and raw value;
never flatten an empty result into acceptance. Capture the original local release
and return cleanup receipts, not just this sanitized summary. Parent review must
pin exact allowed values, event order and freshness/ownership relations before
constructing production matchers.

## Host validation and remaining risks

Run from the isolated snapshot (build output is disposable):

```sh
mkdir -p .native-source-build
c++ -std=c++17 -Wall -Wextra -Werror -pedantic -pthread \
  backends/directfb-launcher/native_source_tests.cpp -ldl \
  -o .native-source-build/native_source_tests
.native-source-build/native_source_tests
```

The tests cover normal synthetic round trip and deferred display, exact arguments,
missing profile, parental/hotel/list locks, unknown locks, release failure,
policy/source drift during release and immediately before submission, deadline
expiry during pre-submit reads, consent/resource denial, missing/foreign/
stale/duplicate/empty ack, timeout/error/invalidation, wrong source, getter-only
state, stale/foreign observer events, foreign app ownership, same-input denial,
Home/Back ownership, no key, stale key, Plex-envelope rejection, failed return
hook, missing cleanup, foreign return request, and return timeout.

Remaining qualification: runtime ABI attachment for these added observers,
input path support, exact source ack shape, actual pending/active state grammar,
recording/OpApp/multiview/competing-app/resource observations, source-specific
Home/Back envelope, cleanup operation and native focus/readmission. The RPC
multi-key reads are revision-guarded, not a vendor atomic transaction; lock and
resource reads must be qualified for the actual serialized owner environment.
Synchronous RPC stalls require the existing independent trial stop/watchdog; an
in-process deadline cannot interrupt a blocked native call. Request reuse blocks
(after submission, since the ABI assigns the ID during invoke) and must use the
owned teardown path. The adapter deliberately caps distinct submissions at 64.
No TV or integration-success claim is made by host compilation or sanitizers.
