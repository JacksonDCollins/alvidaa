# Native source switching (stock VIDAA bar)

Owner decision (G004 "sources"): input switching is enabled at the bar stock
VIDAA itself uses. The single production switch is
`native_source::switching_enabled` in `native_source_contract.hpp`.

- **Request**: the SDK normal start for an external input,
  `kilby.sl2.action.source.switch` with `[timestamp, "9", <input>, "1"]`
  (reason 9, StopAppFlag true -> PhysicalSource::startApp). The false-flag
  requestResource route is not used.
- **Success**: a fresh read of `kilby.sl2.str.source.input.current` taken after
  the correlated send equals the requested input ID (exact string compare with
  the ID from `kilby.sl2.vstr.source.input.name`), within 10 s. The early action
  acknowledgement and PLAY_ACTIVE are logged, never required.
- **Return**: Home while the input is shown returns to the launcher through the
  shared `NativeSession` return to Drawing at the next generation; the main loop
  then regains launcher focus and redraws in the same process. There is no
  source release call (`releasePathForResource` is a no-op).
- **Dropped**: resource-grant, hardware-completion, acknowledgement-schema and
  release/cleanup receipts, the receipt `Contract`, `ReturnKey`/`ReturnReceipt`
  and the two-phase return commit.
- **Kept**: one shared model root and vendor gate (borrowed `Rpc`), consent/EULA,
  any parental or hotel mode refuses every switch, the target must be listed and
  absent from both lock lists (unknown lock encodings fail closed), no PVR/
  timeshift and no pending askRelease, a 192 MiB MemAvailable floor, final
  nonblocking owner admission after all blocking reads, the `Uncertain`
  reservation barrier (no retry), and source/app lifecycle mutual exclusion.
  Signal presence is not required: the live P1015 read reported signal code 0
  for every input, including the current one (finding 99).

## Wiring

1. `Shell::activate` on a Dock input tile sends `Action::Input` (kind 1) to
   `native_replacement.cpp::native_action`, which requires a physical owned
   Select gesture, owned Drawing, settings quiescence and UI suspension, consumes
   the `ui_gate` token, then calls `Supervisor::select`.
2. `Supervisor::select` runs `Model::prepare` (fresh policy read) **before** the
   shared session leaves Drawing. A refusal resumes the UI with the notice
   "Input is unavailable or locked"; locked tiles are already refused by Shell.
3. The session releases graphics; `Baseline` re-reads admission; `Launching`
   submits through the final-boundary transaction below; `Activating` polls the
   current source every 200 ms; a match moves the session to `Native`.
4. `source_tick` (every `wait_ms`) drains only this transport's private queue,
   fails on an action error for our request, arms Home while the input is shown
   and calls `Supervisor::home` on a physical Home press/release pair received
   through APM `onKeyEvent`.
5. The Plex broker (`native_service.cjs`) ignores `source:*` session rows and
   model events for that generation; source lifecycles never pass through it.

Any post-admission failure blocks the shared session; the process exits and the
existing controller recovery restores stock.

## Bounded TV trial

`run-fmtv.py --execute --source-trial [--source-input HDMI1|HDMI2|HDMI3|AVS|TV]`
starts `--replacement-fmtv-source-trial` (production UI and source stack).
After the first frame the controller sends `ui-source-trial 1 <input|->`; the
native process then emits `source-trial-initial`, activates the Dock tile with an
injected Select gesture, emits `source-trial-submitted` and `source-trial-active`,
holds 5 s with graphics released, injects Home through `source_home` (labelled
`injected-test-input`; a physical Home is only logged as `source-home-key`),
waits for the generation-2 redraw, emits `source-trial-returned` and
`source-trial-completed`, then closes its own window for the ordinary
release/unregister exit (code 0). The default input is the model's current input
when it is a listed external input. Raw `input.current` changes are logged as
`source-model-event`.

## Transport/lifetime contract

- Production construction is `native_source::Rpc(NativeModelService&, Resources)`.
  The old server-pointer constructor is gone. `Rpc` never opens a library, calls
  a root factory, destroys a root, or closes the owner's library. Its ABI uses
  `native_model_interface.hpp`'s actual `lomodelapi` types, with the existing
  offset-to-top and observer RTTI checks. The injected borrowed-root constructor
  is an internal host-test seam, not a command/UI API.
- `NativeModelService` retains its one root and one recursive vendor-call gate.
  The gate now has shared lifetime, so a retired borrower may outlive the model
  owner without keeping a reference to destroyed owner storage. Settings still
  use that same gate; no settings/Plex decision logic changed.
- Source attachment, temporary connections/getters, invocation, disconnect and
  owner revocation are under that gate. Callbacks take only the bundle's event
  mutex, never the vendor gate. No event mutex is held across vendor calls.
  Invalidated/overflowed owner evidence also invalidates the borrowed lease.
- Owner destruction revokes the lease and retires source attachments **before**
  disconnecting its original observers and destroying its sole root. Revocation
  publishes an atomic revocation request **before waiting** for the gate, then
  drains already admitted calls. A blocked pre-admission read therefore cannot
  launch merely because destruction is waiting behind it. Revocation is
  idempotent. A borrower
  surviving owner destruction refuses reads/invocation/drain and cannot disconnect
  through the destroyed root. Adapter-first destruction is also supported.
- Source callbacks reach only a self-contained observer/event bundle, never
  `Rpc`, `Resources`, `NativeModelService`, UI or session objects. Retirement
  marks the bundle inert, clears queued evidence, then disconnects without
  holding the event mutex. Callback addresses that have escaped are deliberately
  retained until process exit, including failed attachments. **Neither disconnect
  nor root destruction is established as a callback-quiescence barrier.** There
  is no static reclamation destructor; production shutdown's `_exit` does not
  require one. This trades bounded-per-attachment, cumulative process-lifetime
  memory retention for safety. Do not repeatedly create source transports as a
  session/reset mechanism. A real barrier is required before adding reclamation.
- Owners must not destroy themselves reentrantly from vendor callbacks. Ordinary
  cross-thread shutdown is serialized/drained. As with other C++ objects, callers
  must stop calling a `Rpc` before destroying that same `Rpc`; owner-before-adapter
  is supported, concurrent use-after-adapter-destruction is not. `Resources` runs
  synchronously inside `read` under the gate: it must be bounded and must not wait
  for a worker that needs the gate. No resource callable is retained by callbacks.
- Only the fixed four-textual-argument non-OTT recipe is accepted: canonical
  positive timestamp up to 2^53-1, type `9`, a supported physical input, option
  `1`, positional indices and zero reserved fields. OTT, extra return options,
  arbitrary mutation/keys and malformed arguments are refused. This is transport
  shape validation, **not authorization**; admission belongs to `Model`.
  The action result is logged only; activation is the later getter read.

These hooks retire **source** observers only. This checkpoint does not assert a
new callback barrier for the existing app/settings observers or vendor library
unloading; those remain their existing owners' responsibility. The vendor code
and callback implementation must remain loaded while callbacks can occur.

## Final-boundary submission transaction

`IO::invoke` has been removed: `Model::submit` now calls one explicit
`IO::submit(generation, now, arguments, validate, admit)` transaction. The real
`Rpc` holds the existing shared recursive vendor-call gate for its whole duration:

1. Reject unsupported recipes, missing callbacks, reentry, invalid/retired roots
   or an exhausted request-ID budget before reservation.
2. Read all source/policy fields and the resource snapshot. Temporary accesses
   are disconnected before moving on. Run the Model's local snapshot, policy,
   baseline, target and revision validation. All potentially blocking reads occur
   **before** the final owner/resource admission callback.
3. Verify local source callback revision and root/adapter revocation, then call
   `Admission(snapshot)`. This callback must be bounded/nonblocking, perform no
   vendor calls, and atomically check current ownership/resource revision and
   reserve the in-flight operation against the actual owner's revocation.
   Returning false promises that nothing was reserved. Returning true holds the
   reservation until the lifecycle returns to the launcher or fails, not until
   the send returns. A throwing callback cannot prove that
   nothing was reserved and is treated as uncertain.
4. **Dispatch admission linearizes at the final local check** after reservation:
   while holding the source event mutex, check the unchanged callback revision,
   invalidation, adapter retirement request and the root's atomic revocation
   flag. No vendor read occurs here or subsequently. A root revocation ordered
   before that atomic load or a callback ordered before that event-mutex check
   prevents dispatch. A later revocation drains the admitted call; it cannot
   retroactively turn it into a clean cancellation. Release the event mutex
   before invoking the vendor action, so inline callbacks cannot deadlock.
5. Record the send result conservatively. Only a nonzero, previously unused
   request ID with healthy transport and no already queued matching action error
   is `Submitted`; this is a correlated send, not activation.

`SubmitResult` is explicit rather than boolean:

| Status | Meaning |
| --- | --- |
| `Rejected` | This transaction did not reserve ownership and did not invoke. |
| `Uncertain` | A reservation may exist and must remain held for recovery, even if `attempted` is false. |
| `Submitted` | Invoke was attempted with a usable fresh request ID; activation is a later current-source read. |

## Host evidence

`test_native_source_rpc.py` builds the fake-DSO transport cases, the
library-lifetime regression and `native_source_tests.cpp` (12 synthetic
stock-bar lifecycle groups: round trip including same-input selection, refusal
without graphics release, post-release admission and timeouts, Home route,
submission policy, mixed lifecycles, final owner admission, admitted-failure,
reused-request and no-false-return barriers, completed-return isolation). Host
tests do not establish TV behaviour; the TV trial does.
