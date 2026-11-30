# Native browser transport candidate: review before integration

The isolated browser-transport worker implemented an immutable compiled profile
registry, owned-gesture selection and `model-profile-*` native command handling
using the existing model root/settings serialization gate. Production registration
is empty. No TV, network, keys or deployment scripts were used by that worker.

## Candidate scope

Six files differ from its snapshot baseline: `native_model_service.hpp`,
`native_replacement.cpp`, a browser-profile helper, two focused test files and an
integration document. Parent verified both existing canonical implementation files
matched the snapshot baseline before import. After the parent corrections below,
seven source/test/documentation files were imported without overwriting settings
work; original implementation backups and targeted edit plans were retained.

The worker reports eight focused Python/C++ tests and 51 JavaScript tests passing.
Its broad discovery hit two settings assertions in a snapshot taken during an
intermediate PIN correction; the corrected canonical settings workflows and
adapter tests subsequently passed (see [105](105-native-pin-authority-and-query-guards.md)).
Those stale fixture failures are not silently counted as passing candidate tests.

Parent independently compiled the candidate entry with the real ARM toolchain and
vendor DirectFB headers, using GNU C++11, `-Wall -Wextra -Werror -fsyntax-only`, in
native-UI, FMTV and legacy modes. All three passed. Syntax is not linked-binary or
on-device qualification.

## Lifetime finding and review failure

Parent identified a callback lifetime hazard for independent verification:
`callback_model_service` is an atomic raw pointer published to APM callback
threads. `profile_callback_identity()` dereferences it. Shutdown clears the old
`model_service` pointer and destroys `service_owner`, but does not retire/drain the
new callback pointer before unregistering the APM client. Atomic publication alone
does not protect object lifetime; even an atomic null store would not drain an
already-started reader. Parent resolved this before import with the teardown
regression described below, rather than assuming no callback arrives during unregister.

The independent review run `48b46b4b-e644-4958-ac5f-7b34a56e91a9` failed when
its provider flagged the request for possible cybersecurity risk. It produced no
review verdict. The review lane was stopped and the failure reported; it was not
silently retried through another route. Subsequent corrections and acceptance
checks were performed directly by the parent; no independent worker verdict is claimed.

## Parent corrections and canonical validation

- Callback identity reads hold a publication mutex for their entire access.
  Retirement takes that mutex, clears the pointer, and releases it before service
  destruction. Existing readers drain; late callbacks see null. The regression
  holds a reader open while teardown attempts retirement, then verifies safe
  destruction and repeated late callbacks.
- Native shell catalogue IDs are numeric, while profile routes use `app:ID`.
  Entry now resolves IDs only through the immutable registry. Unknown IDs/URLs
  remain denied, and catalogue data cannot register a profile.
- The worker used reply-prefix lengths 15/23 instead of 16/24, which would impose
  the ordinary 160-byte command limit on long Plex/browser replies. Prefix checks
  no longer use numeric lengths. A compiled regression exercises both long reply
  forms, excessive lengths, lookalike prefixes and absence of a model service.

Explicit unittest discovery passed **12 tests**: lifetime 1, browser 3, model
service 1, replacement 1, session 1, settings adapter 2 and workflows/raster 3.
The 51 JavaScript tests also passed. Discovery matters: several existing Python
files have no script entry point; executing those files directly only imports
classes. Earlier zero-exit direct-script checks were therefore replaced with
count-checked discovery, not counted as test execution.

The final separate linked ARM candidate, rebuilt after the framing correction,
is 2,370,656 bytes, SHA256
`7b95c32b958dc02cda92da73e76c69f02ea2b5f85b257b1b98a4d2ee85f288f5`.
The accepted binary was not overwritten. New C++ runtime requirements
`__throw_out_of_range_fmt` (GLIBCXX_3.4.20) and C++11 string `find_first_of`
(GLIBCXX_3.4.21) exist in the exact pinned TV runtime capture; live runtime and
stock startup hashes were rechecked before trial. Active diagnostics found no
new blocker in checked files; timed-out LSP checks are not claimed clean.

Render-only trial `fmtv-20261117T001152Z` produced a visible native home frame
and decoded/published 16 cached artwork assets. The captured view was the input
dock, not the app grid, so this does not prove visible cached app-card artwork.
The bounded supervisor ended the trial; the renderer reported forced ownership
loss and exit126, not a clean app-return receipt. Stock restoration was verified
on the same boot, lower services unchanged, startup override removed, and stage
removed. No app launch or settings mutation was performed. This qualifies the
reported rendering/recovery observations only.

## Qualification boundaries

Expected profile-hash string equality is not file verification. Any future trusted
sampler must actually hash descriptor-anchored bytes and verify file identity,
owner/mode and shadow-file restrictions. Build publication must bind immutable
compiled bytes to that pin. Missing privacy, consent, ownership or resource
evidence denies admission. Return qualification is per app, not inherited from
Plex because an exit vector happens to match.

The operator subsequently authorized reversible supervised trials while retaining
PIN restrictions, memory floors, OTA freeze and no reboot/reset/startup changes.
An explicitly requested Wake-on-LAN restored pinned SSH access with the same boot
ID. No browser profiles were enabled and no browser takeover occurred. Full native
replacement remains incomplete.
