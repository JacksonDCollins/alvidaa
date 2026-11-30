# Native trusted BROWSER transport (host-only, production disabled)

## Integration delta

`native_browser_profile.hpp` defines a copied, immutable `Registry` of compiled
`Profile` definitions. `production_profiles()` is **empty**. No catalogue, URL,
app ID command, manifest or file descriptor can register a profile. 9Now1671 is
only a future candidate; Netflix, YouTube, Cobalt and native dispatch are not
supported by this transport. Browser engine classification is not admission.

`NativeModelService` accepts the registry as an optional third constructor
argument. It retains the existing single model root, action observer and
recursive settings RPC serialization gate. The default two-argument Plex
construction, payload, receipts and policy remain the legacy path. No settings
adapter/controller/contracts or source adapter code is changed.

`native_replacement.cpp` gives the same compiled registry to the session allow
predicate and model service. The native UI and existing FMTV `ui-select` seam
resolve an exact registered route only after consuming the current owned UI gate
gesture. The native UI still uses its existing settings quiescence/suspension
checks. `select_owned` independently checks Drawing, generation, monotonic gesture,
registry membership, and absence of an in-flight launch. Broker profile commands
cannot select or register anything. Moving to another profile or Plex after a
launch requires a completed return, the immediately following generation and
unchanged returned getters/revision; queued events must be drained first.
No new UI tiles or production profiles are published here.

## Exact pipe contract

Existing FD 6 controller input, one ASCII line per command:

```
model-profile-snapshot GENERATION app:ID
model-profile-launch GENERATION app:ID TIMESTAMP_MS
model-profile-app-snapshot GENERATION app:ID
model-profile-app-reply GENERATION app:ID SEQUENCE LOWERCASE_HEX_JSON
model-profile-exit-snapshot GENERATION app:ID
model-profile-exit GENERATION app:ID TIMESTAMP_MS
model-profile-return-snapshot GENERATION app:ID
model-profile-return GENERATION app:ID REVISION
```

Generation and route must equal the locally gesture-selected session. The usual
phase gates apply. Extra tokens, foreign routes, stale generations, invalid
numbers and replayed sequences fail closed. FD 6 accepts at most 8352 bytes for
either app-reply command (8192 hex bytes plus bounded envelope), otherwise 160.
There is no dynamic launch URL, profile SHA or app configuration command.

FD 3 retains existing `native-model-snapshot`, `native-model-submitted`,
`native-model-event`, `native-app-replied` and `native-exit-submitted` receipts.
Profile receipts additionally contain `route` and `generation`; snapshots contain
`appPolicy: {route,generation,revision,profileSha256,privacy,consent,resources,
ownership,profile}`. All five booleans must come from fresh trusted evidence.
Mismatch/missing evidence cannot produce `policy:true` and `appPolicy.profile:true`.
Even baseline, activation and return snapshots sample profile policy; the Plex
`check_policy` behavior is unchanged. Observer revisions and actual model request
IDs remain intact, not reconstructed from broker input.

FD 8 retains existing private hex `a/b/c` callback captures and adds selected
`route`/`generation` for profiles, including exit-profile and APM callbacks. This
is an envelope, **not** ownership evidence: delayed callbacks can carry current
envelope identity. The broker's qualified messages implementation must still
check actual callback sender, app ID, session ID, outstanding request and stopped
route, and reject replay/foreign events. Do not treat mere Home/focus as return.

FDs 3/4/6/7/8/9/10 keep their existing roles; FD 7 remains Plex-only.
**There is no browser manifest FD or new profile descriptor accepted by this
binary.** No private packaging scripts were edited. FD 3 receipts and FD 8
callbacks must be routed to the broker with matching selected route; do not strip
the new envelope. Existing embedded Plex-only brokers must stay on Plex until a
trusted profile coordinator is supplied.

## Trusted publication and coordinator obligations

Before changing the empty `production_profiles()` definition, the parent/private
packager must independently qualify a specific firmware/app/return contract and
emit into compiled trusted integration:

* Canonical numeric runtime ID, exact HTTPS URL, browser storeType, exact immutable
  AppConfigs bytes, SHA-256 of those bytes, and `isGameApp` matching the parsed
  `isGameApplication` configuration field. No mutable catalogue launch data.
* A host publication check MUST compute SHA-256 over the exact compiled AppConfigs
  bytes (including newlines) and compare to the compiled expected pin. The native
  transport does not add a cryptographic implementation or dependency.
* An app-specific qualified `returnQualified`, exact `returnLast` getter bytes,
  and `returnInput == HDMI3`. The currently implemented vector is only the
  ordinary Exit-to-input subset. Matching Plex's vector is **not** qualification
  of another app. Other last-source/input/ExitBy/startAppFrom contracts need a
  separately reviewed transport change; do not coerce them into this profile.
* A trusted `sample(generation,revision)` implementation returning `Policy`.
  It must freshly establish authoritative privacy, consent, resource and
  ownership facts in that snapshot, plus actual file/profile verification.
  Expected SHA string equality alone is NOT file verification. Verify
  descriptor-anchored bytes by hashing, identity/owner/read-only mode, before/after
  stability and absence of writable shadows, downloads/index/package overrides.
  Do not echo a requested SHA or deserialize policy booleans from IPC/catalogue.
  Root reads must use this service's serialized root/gate, not create another
  root or an unsynchronized worker. Missing authoritative privacy/consent/model
  semantics deny; there are no guessed flags or prompts in this implementation.
* A trusted `replyAllowed(payload,sequence)` implementation validating the exact
  qualified reply schema and outstanding app/session request. Native braces/hex
  checks alone are not sufficient. The sampler and reply predicate are trusted
  code, not adapters that may accept arbitrary caller-supplied booleans.
* Corresponding JS `createAppProfile` capability, qualified messages/request/reply/
  exit/stopped-route rules, and a `NativeService` with the same route and SHA.
  The coordinator creates brokers only for compiled registrations, forwards
  prepare/state/launch receipts and FD 8 messages, and preserves the same frozen
  transport identity. For cross-profile/Plex switches it must export and import
  the **existing in-process single-use continuation capability** using genuinely
  owned Drawing receipt/sequence/revision. Never serialize or synthesize that
  proof from focus, a catalogue tile or a pipe command. Native fresh returned
  state checks supplement, not replace, this JS continuation protocol.

Current missing production semantics: authoritative per-app consent/privacy and
resource interceptors; descriptor verifier/shadow rules; qualified per-app APM
message schemas; app-specific normal Exit and owned return; coordinator publication
and real firmware ABI qualification. None is fabricated by the empty seam.

## Static SDK recovery

Read-only evidence: saved `native-offline-contracts/hisenseUI.tar.gz`,
`hisenseUI/static/js/537.js` class `ot.start`, `Be`, and `xe`; archive `sdk.js`
`appC.sendCMD`. The standalone saved `sdk.js` did not contain these symbols.
`native-analysis/app-service-app.js` confirms AppConfigs runtime resolution can
prefer downloaded/shared data: those paths are not authority here.

The supported subset is ordinary launcher origin (`Be` gives pid `206`), browser
name, unpackaged and no optional reload/multiview/log/extra fields. Class `ot`
builds id/name/pid/appType/url/type/resolution/reason/option/issuer/isGameApp/ExitBy;
`option` contains resolution, startby `""`, AppConfigs **string**, appStartTime,
grayURL and preload `0`. `xe()` returns `""` when no canary serviceUrl is present;
this subset requires that qualified no-canary condition. Undefined optional
properties are omitted by JSON serialization, not serialized as invented values.
`sendCMD` adds boot uptime milliseconds as `starttime` and invokes the source
switch action with `[wallTimestamp, 4, JSON]`. Native argument indices are 0/1/2;
wall timestamp also supplies appStartTime. Both stock Date samples have the same
units; using one correlated timestamp matches the existing transport contract.
Engine/resolution mapping matches the host-tested profile classification.

## Validation and limits

Run from the repository root:

```
python3 -m unittest discover -s backends/directfb-launcher -p test_native_browser_profile.py -q
python3 -m unittest discover -s backends/directfb-launcher -p 'test_native_*.py' -q
node --test backends/directfb-launcher/native_app_profile.test.cjs backends/directfb-launcher/native_service.test.cjs backends/directfb-launcher/native_plex_profile.test.cjs backends/directfb-launcher/native_service_embed.test.cjs
```

The synthetic C++ fake DSO exercises real transport argument construction and
receipts, foreign/stale policy/route/generation rejection, pin mismatch, unknown
catalogue ID denial, registry immutability, in-flight switch denial, profile reply
validation, stale model revision rejection, correlated Exit/return, and genuine
fresh continuation to default Plex. Existing Plex tests remain unchanged.
The new strict C++11 entry syntax check covers default/FMTV/native-UI branches
with explicit host DirectFB/Boost substitutes and without ARM-size assertions:
it is NOT vendor ABI validation. Snapshot editor/LSP missing `directfb.h` findings
are deferred environment findings; required includes were not removed. Real ARM
headers/link/firmware qualification remain parent-only.

Recorded host results: focused transport/Plex/session/entry/UI-gate/settings-adapter
run passed 8 tests; JS profile/service/Plex/embed run passed 51. Broad
`test_native_*.py` discovery ran 14 tests with 2 failures in untouched settings
workflow fixtures (`settings_tests/controller.cpp:71`, PinConfirm/sawSecret;
`settings_tests/extended.cpp:32`, PinConfirm) and 1 skip. No settings changes were
made to mask these findings. This isolated snapshot has no Git metadata, so Git
diff/staging inspection is unavailable; no staging command was issued.
No TV/network/vendor execution, server/keys changes, commits or subagents were used by the implementation worker.

## Parent corrections before integration

The separate review worker failed at its provider and returned no verdict. Parent
review found and fixed two concrete integration issues:

- Callback publication now holds a mutex throughout identity reads. Retirement
  clears the pointer under that same mutex before destroying the service, draining
  existing readers and making late unregister callbacks return no identity. The
  new host lifetime regression blocks a reader while retirement attempts to run,
  verifies destruction waits, and exercises callbacks after destruction.
- The native shell emits numeric catalogue app IDs. Entry now resolves those IDs
  through the immutable registry before consuming a gesture and selecting a route.
  Unknown IDs and URLs remain denied; catalogue data cannot register profiles.

Callback, browser, model-service, replacement and session tests pass after these
changes. Actual ARM C++11 syntax checks with real vendor headers also pass in
native-UI, FMTV and legacy modes. These are parent checks, not an independent
review verdict or target qualification. Production registration remains empty.
