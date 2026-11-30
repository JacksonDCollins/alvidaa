# Non-Plex native profile lifecycle — host implementation, not TV qualification

This isolated CURRENT-source implementation extends the existing session/broker
without enabling another production app. **Only Plex42 remains qualified.**
A catalogue of 50 apps is display metadata, not 50 launch permissions. No TV,
LAN, vendor SDK execution, keys, or canonical working-tree access was used by
this worker. Parent-provided sanitized read-only evidence is identified below.

## Offline contracts recovered

The saved firmware hashes match the existing Plex pins:

- `sdk.js`: `7d4ffed168b771ef7c9705825e5c9ad9ae2278907a36b2d52e75ad80f8f348a7`
- `537.js`: `a32da977444d521a7b4c81ea1fac0a5c859468d6db059d26f755d4c5549e1e48`
- app-service `app.js`: `30ea3242fef4fe087a3c09cf20646279ac2755a5f06004d34e43f6a1b071d5f6`

App-service `Se()` maps `appInfo.unifiedAppName` to runtime appId and parses
`appInfo.openMode` as storeType. It does NOT use the cloud tile ID as runtime ID.
`537.js`'s `At()` runs interceptors before dispatch. Its default class `ot`
uses `browserType`, with these explicit storeType mappings:

| storeType | engine type | resolution |
| --- | --- | --- |
| 93 | netrange | 720P |
| 95 | opera | 720P |
| 97 | hbbtv | 720P |
| 98 | store | 720P |
| 99 | store | 1080P |
| 100 | hibrowser | 1080P |
| 101 | oppapp | empty |
| 102 | googleassistant | empty |

These are classification contracts, NOT tested engines. Unknown modes and
TVS/local/native routes are not generalized into browser launches. In particular
YouTube3 dispatches to native class `ze` (also38/193/188), not `ot`. Netflix1,
Amazon2 and other explicit native/browser-special cases are rejected by the
profile factory. `it()`'s JS/UI routes are rejected too; native GUI cannot host
those scenes/workers. Source routes belong to a different adapter.

SDK `sendCMD()` stamps wall-clock request time, obtains monotonic starttime,
and sends `[timestamp, reason, commandJSON]` through the source-switch wrapper.
That wrapper and `At()`'s interceptors cannot be bypassed merely because the
lower source-switch action exists. No new native invocation is added here.

## Candidate evidence and blockers

Parent-provided sanitized metadata: YouTube3, Netflix1 and Amazon2 have no
`/opt/webengine/configs/<id>_config.json`; absence does not establish their native
configuration contracts. Disney295 is a better **classification** candidate:
`At()` has no special Disney dispatch, so it takes `ot`; its catalogue mode99
maps to store/1080P. But it is **not an admissible profile**:

- Immutable profile UID313/GID401, mode0440, 373 bytes, SHA256
  `5e0fb0f2ee88ac4e70e9ad9882fbd4eb0c71499576b5cd801683b2c426115f85`.
- Profile OpenType `web`, OpenMode `1080P`, NeedDownload true,
  SupportBackgroundMode true; Preferences.mainWindow contents not qualified.
- Runtime295 catalogue: packaged0, configUrlDownload1, multiviewType3.
- Matching downloaded-config index record and mutable shared-data shadow
  `/APPS/hisenseUI_shared_data/appconfig/295_config.json`, UID311/GID901,
  mode0660. The immutable profile is therefore not proof of effective config.

Do not enable Disney using the immutable hash alone. Parent subsequently supplied
simpler candidates1671 (9Now),1404 (Britbox),162 (DAZN),293 (NBA),309 (Filmzie).
**Preferred next qualification candidate: 9Now1671**, which has mode99,
packaged0/configUrlDownload0 and exact URL `https://hisense.ctv.9now.com.au/`
without query, fragment or credentials. Its immutable UID313/GID401/mode0440
profile has SHA256
`5751800fccecbf51b505ddaf3d397eed5cb67e0e4c9e6a8bb67f25b2d110cd3a`,
ConfigVersion1, OpenType web, OpenMode1080P, NeedDownload false and only the five
standard keys (including Resolution). The summary reports no shadow, but exact
checks of both lookup paths, index/package absence and multiview/game metadata
are still required before a candidate-specific checker. No candidate's messages
or owned exit have been qualified; no candidate is enabled by this implementation.
No guessed native start/exit probe is justified.

## Exact caller API

Implementations live in `backends/directfb-launcher/`.

1. `NativeSession(Emit, timeoutMs=15000, Allow={})` keeps the existing
   `Emit(action,generation,detail)` signature. Default Allow admits **only `42`**.
   A trusted predicate can additionally authorize `app:<runtimeId>` or
   `source:<sourceId>`. It must NOT consult mutable catalogue availability.
   Selected routes are bounded to80 ASCII identifier characters and echoed in
   `prepare`, `launch`, `wait-return`. `state`/`return` must carry that exact route.
   Generation, newer-revision activation, timeout, increasing return sequence,
   and OWNED freshness protections remain. `selection()` exposes the route.
2. `createAppProfile({appId,url,storeType,profileSha256,verify,messages,
   ownedReturnContract:'source-switch-owned-v1'})` creates an immutable capability.
   There is no production registry or default non-Plex capability. Do not load
   factory arguments from catalogue/IPC. `verify(profile)` must synchronously
   return exactly true only after checking the pinned firmware, exact effective
   config bytes/permissions, all lookup shadows, package/index/catalogue matches,
   supported configuration options, and qualified messaging/return behavior.
   Factory branding rejects JSON/spread copies at the service boundary.
3. `profileMetadataMatches(profile,catalogue,index,packages,shadowsAbsent)`
   implements the conservative exact-runtime-ID/exact-URL/mode, unpackaged,
   no-download/no-index/package-override predicate. Duplicate runtime IDs deny.
   Shadow absence must come from checked filesystem reads, not missing metadata.
   This predicate does not read/hash files and is NOT the whole `verify` callback.
4. `new NativeService(send,{profile,qualify,now,messages,allowExit})` uses the
   profile messages instead of the legacy messages option. `qualify()` retains
   responsibility for the live renderer/sole-owner/role guarantees. Both it and
   `profile.verify()` are rechecked. Legacy construction without `profile` keeps
   all existing Plex command bytes/guards, including default-deny admission.
5. Generic model commands use a disjoint prefix:

   ```text
   model-profile-snapshot GENERATION ROUTE
   model-profile-launch GENERATION ROUTE TIMESTAMP
   model-profile-app-snapshot GENERATION ROUTE
   model-profile-app-reply GENERATION ROUTE SEQUENCE REPLY_HEX
   model-profile-exit-snapshot GENERATION ROUTE
   model-profile-exit GENERATION ROUTE TIMESTAMP
   model-profile-return-snapshot GENERATION ROUTE
   model-profile-return GENERATION ROUTE REVISION
   ```

   The existing Plex-only model adapter cannot consume this protocol. Parent must
   add an explicitly trusted route-to-profile adapter, never fall back to Plex,
   never re-resolve URLs/profiles from tiles, and enforce the native ABI, fresh
   generation/revision snapshot, live policy and local display-release guards
   immediately before invocation. Source adapters use their own command family.
6. Keep existing `native-model-*`, `native-exit-submitted`, `native-app-replied`
   receipt schemas, adding `route` and `generation` to **every** generic receipt.
   Generic activation additionally requires the matching launch request's empty
   successful action result at a revision newer than its baseline (not merely
   submission/notification); legacy Plex acceptance semantics are unchanged.
   Private app events also need those fields. Demultiplex before calling a broker;
   do not label delayed subscription callbacks with the latest generation.
   A generic snapshot additionally requires:

   ```json
   {"appPolicy":{"route":"app:<runtimeId>","generation":1,"revision":3,
     "profileSha256":"<pinned effective config SHA256>","privacy":true,
     "consent":true,"resources":true,"ownership":true,"profile":true}}
   ```

   All fields are required, strict booleans, and bound to that snapshot's exact
   generation/revision/profile. `policy` and `profileProvided` must also be true.
   The trusted adapter must obtain these from real native state and qualified
   interceptor equivalents: timeshift/PVR, parental restrictions, privacy terms,
   app consent, resource/memory eligibility, role/ownership and effective profile.
   Unknown values or prompts deny; this code implements no consent/privacy UI.
   Do not emit canned true values. The broker checks this on **every** generic
   snapshot (prepare, baseline, activation, message, exit and return).
7. Messages implement `request(route)`, `reply(request)`, `exitProfile(route)`,
   `stoppedRoute(route)` and optionally `exitKey`/`homeKey`. For a separately
   qualified browser/ads envelope, `createBrowserMessages({appId,allowAds:false,
   readCache,readExitProfile})` reuses the recovered bounded APPMessage parser.
   Ads support is explicitly opt-in; default denies an ads request rather than
   inventing a reply. It matches runtime app ID and keeps deduplication, queue
   bounds, generation checks and fresh-owned-snapshot gating. Do not reuse the
   Plex exit-profile reader unless that exact profile was separately qualified.
8. `source-switch-owned-v1` means the **existing exact correlated stop family**:
   matching browser ownership/session, explicit exit snapshot/profile, distinct
   exit request ID, empty successful result, app-specific stopped APM route,
   newer current/status notifications (`None`, exit timestamp, target stopped),
   then matching fresh getters. Only then does broker ask adapter for
   `model-profile-return`. Adapter must independently verify its native app
   registration/focus OWNED evidence and send `return GENERATION ROUTE SEQUENCE 1`
   to the controller. Neither stop submission, Home, focus alone nor stock Home
   restoration is return evidence. Unsupported return families require separate
   qualification/design; do not assert this contract for them.

## Cross-profile coordinator seam

A broker's profile is fixed for its lifetime. A parent coordinator may choose
only a preconstructed trusted broker; it must not turn a catalogue tile into a
new capability. To switch profiles while preserving the completed owned return:

- Construct the source and destination brokers with the same `transport` option:
  an opaque, frozen object created once for the actual TV/boot/transport lifetime.
  Do not reconstruct this identity from an IPC string or reuse it across TVs.
- Finish the source's correlated return, including the adapter's real native
  OWNED confirmation and the controller's next-generation `phase/launcher` event.
  Source getters and callback revision must still equal the final return snapshot.
- Before another selection or any other transition, call
  `source.exportContinuation({route,generation,revision,sequence,
  phase:'Drawing',focus:'OWNED'})`. The generation is the **new drawing**
  generation, revision is the exact final return snapshot, sequence is the actual
  increasing native return sequence. These are trusted adapter/controller facts,
  not UI-supplied assertions. Source rechecks qualification. No transport identity,
  incomplete return, stale generation/revision, unowned focus or in-flight state
  fails closed.
- Pass the opaque token directly to `destination.importContinuation(token)`;
  it is branded in a module-private WeakMap, not serializable. Import is single
  use, including rejected attempts, and requires exact transport identity and a
  fresh destination (no generation/pending work). It carries only the verified
  current/status baseline, revision, next generation, return sequence and message
  replay history—not the old profile's launch authority.
- Retire the source broker and route subsequent events solely to the destination.
  Any source failure/cancel/new event invalidates an outstanding token. A failed
  issuer also blocks its imported continuation. Replays, foreign transports,
  copied tokens and destination-generation mismatch fail closed.
- Then perform the normal controller selection and destination prepare/admission,
  including fresh profile-specific policy and unchanged-baseline checks. A token
  is NOT permission to skip admission or submit an action. The old stopped app
  is eligible only through this verified continuation; arbitrary stopped apps
  remain inadmissible. Default same-profile Plex repetition needs no new API.

## Parent-only staged qualification plan

1. Select a candidate by runtime ID; record exact nonsecret URL, catalogue mode,
   package/download flags, all effective profile lookup paths, immutable bytes
   and permissions, firmware hashes, profile options and absence of overrides.
   Reject ambiguity, downloaded profiles, background/multiview/game options not
   covered by the qualified route. Inspect all app-specific interceptors.
2. Add only a disabled candidate record in trusted integration code. Exercise
   the generic adapter in host fixtures first, including missing privacy/consent/
   resource readings and stale/foreign generation/identity paths. Capture real
   read-only policy getters before any action; do not synthesize permissions.
3. Only under parent-authorized guarded device trial, release owned graphics,
   pin a fresh baseline and submit the recovered exact profile-specific action.
   Capture request ID/result/error and current/status revision progression with
   matching timestamp; separately capture the private app's messages. Activation
   does not demonstrate fully loaded UI/playback/DRM/audio.
4. Qualify only observed bounded message families; unknown app-specific requests
   must not gain arbitrary reply/proxy privileges. No blanket network/API bridge.
5. Recover the candidate's real exit profile/last-source requirements before an
   exit invocation. Capture correlated stop, action result, newer getters, APM
   route and native OWNED receipt. Return to this replacement, never stock Home.
   Exercise a second generation and stale prior messages, physical Home/Exit,
   duplicate results and foreign returns before enabling the trusted predicate.
6. Removal of the opt-in capability restores exact Plex-only behavior. Preserve
   parent's identity-checked process/mount teardown; never reboot for recovery.

## Validation and remaining gaps

Synthetic profile tests run actual NativeService state transitions through launch,
message reply and correlated stop/return-request without any TV access, including
branded cross-profile continuation transfer, stale/replayed tokens and foreign
transports. The host C++ test exercises generic app and source routes, default
denial, replay, stale and foreign returns. Synthetic app900001 is NOT a production
profile. Focused Node suites (app_profile, app_message, service, plex_profile,
repeat):55 passed. C++11 controller fixture compiled with `-Wall -Wextra -Werror`
and passed. All native Node suites:86/87 passed; the one existing Home test fails
because the snapshot omits the dependency below, not an assertion regression.

The native model/entry adapter is outside this worker's edit boundary, and no
non-Plex lifecycle is claimed complete. Generic native action invocation,
app-specific policy sampling, physical messaging and OWNED return remain parent
integration/TV qualification requirements. The saved snapshot also lacks a
`tools/launcher-host/.../i18n.js` dependency used by an existing Home regression;
that broader-suite failure is not a new lifecycle failure. Editor cascade checks
cannot compile native_replacement.cpp without DirectFB headers; the independent
host controller test compiles successfully without vendor SDK execution.
