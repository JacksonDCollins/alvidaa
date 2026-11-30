# Source transport is not ready for direct production attachment

Initial inspection of `native_source_rpc.hpp` found a concrete integration
gap: its opt-in `Rpc(void* server, Resources)` constructor calls
`createRemoteModelRootInterface`, and its destructor destroys that root. This is
a standalone host-tested prototype, not an adapter borrowing the native launcher's
existing root and shared recursive RPC gate.

It must not simply be constructed alongside `NativeModelService`. Production
integration needs shared-root ownership/serialization and explicit observer
retirement before the owning service is destroyed. The existing event mutex
protects the local queue; it is not shared serialization of vendor API calls.

The native UI's current action callback admits app actions and legacy scalar
adjustments, but does not wire input actions into this source supervisor. Existing
source contract tests therefore do not establish end-to-end native input switching
or owned return. No source permission was enabled and no target input was changed.

Next implementation steps, after current-build Plex lifecycle qualification:

1. Borrow the existing model root/gate without creating another owner.
2. Test attachment, failure cleanup, callback lifetime, and revocation boundaries.
3. Wire UI input intent through the source supervisor's fresh policy/resource gates.
4. Establish target-specific source acceptance and genuine native return evidence.

Generic action completion or cached input equality must not be promoted to
hardware settlement or owned return without the relevant source contract. Locked
inputs remain denied until independent PIN authorization is available.

## Snapshot implementation checkpoint — borrowed transport only

The source adapter now borrows `NativeModelService`'s existing root and recursive
vendor-call gate; it has no root factory/destroy or library ownership. Shared gate
lifetime plus owner-side revocation allows either owner/adapter destruction order
without calls through a destroyed root. Revocation drains admitted calls and
retires source attachments before the sole root is destroyed. Callback bundles
have no Rpc/model/UI/resource-callable references and become inert before
disconnect. Neither disconnect nor destroyRoot is proven to quiesce callbacks:
escaped source observer bundles are deliberately retained for process lifetime,
not freed after root destruction. This is not a newly claimed vendor barrier.

Host evidence: 16 real fake-DSO transport tests passed normally and under
ASan+UBSan; 7 existing synthetic source-contract groups passed. Relevant app,
settings, callback-lifetime and Plex host regressions ran 15 tests (14 passed,
one optional native-assets skip). These tests execute host fakes, not vendor
code; no target/ARM/network execution was performed.

No native UI source branch was enabled. In addition to target-specific
acceptance/return/resource contracts, `Model::submit` still needs an approved
atomic final-boundary admission/revalidation transaction: separately serialized
read/permit/invoke is not one ownership reservation. Production's Input action
(kind 1), browser-only session predicate, report-only Emit callback, private
source event drain and source return hook are the next explicit wiring seams.
See the [transport checkpoint and exact integration gates](../../../../../backends/directfb-launcher/native-source-integration.md).
The qualified Plex/app/settings/PIN decision paths remain unchanged.

## Admission checkpoint review correction — return completion barrier

Independent review of the subsequent admission transaction checkpoint exposed
premature completion: `Model::returned` set `finished_` before Supervisor checked
the post-read deadline and the shared session accepted the return. Both a read
finishing over deadline and a prior app return sequence 100 followed by source
sequence 1 left the session blocked but incorrectly allowed a new model prepare.
Both cases were reproduced in this snapshot (`recovery=0`, `new_prepare=1`).

Return receipt validation now leaves the admission barrier intact. Only the
Supervisor can commit completion, after its post-read deadline check and an
observed shared-session Drawing transition with the expected generation and
selection. Failure remains sticky recovery, clears pending validation and denies
new prepare. The finished guard remains for genuinely completed lifecycles, so
later unrelated app failures do not retroactively poison completed source work.
Stale/replayed return evidence cannot commit another lifecycle.

The affected source suite passed 33 tests normally and 33 with ASan+UBSan,
including 16 Model/Supervisor groups (four new return-completion groups) and the
preserved no-DT_NEEDED library-lifetime regression. No source UI/return authority
was enabled. These are host-only checks, not target settlement or return proof.

### Focused review correction — synchronous return reentry

A matcher synchronously calling `Supervisor::returned` could previously let an
inner call commit, then let the stale outer operation block that completed
lifecycle. Owner-thread RAII guards now coalesce nested Supervisor receipt calls
before any clock/tick/read/matcher callback. Model rejects recursive validation
without resetting outer state and preserves a pending candidate through session
acceptance emissions. Guards unwind on exceptions; neither nested calls nor
exceptions fabricate completion or cancellation. The finished-lifecycle guard
is unchanged, and ordinary stale/replayed receipt rejection remains covered.

The source suite passed 33 tests normally and 33 under ASan+UBSan, now including
19 Model/Supervisor groups. New groups cover the exact matcher reproduction,
clock/read/session-emission reentry with direct Model validation, and throwing
clock/matcher guard reset. The prior deadline/sequence recovery regressions and
successful-completion/unrelated-app isolation tests also remain passing. No
production source authority or target execution was added.
