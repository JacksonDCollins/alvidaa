# Native settings: reviewed UI lifetime and remaining transport proof

The second isolated settings implementation has 62 fixed contract IDs and native
C++ workflows. Independent follow-up review found no concrete blocker in its
cancellation/lifetime corrections, scoped PIN flow, lock-set preservation,
Bluetooth consent, narrow AUS DVB-T recipes, channel attributes or wireless
validation. This is host review, not full settings parity or device qualification.
The reviewed UI, adapter and entry-point changes are now imported into the
canonical backend, with device qualification flags still false.

The reviewer exercised controller/extended workflows, seven source groups,
raster/C API lifecycle tests, and an additional stale-versus-matching completion
case under C++11 with strict warnings. A stale completion did not unlock close;
a matching settled completion did. Direct C++ owners still must obtain successful
suspend before destruction. Adapter context must outlive successful close.

The critical caller obligation was that `window.c` tears down graphics inside
`launcher_run_owned_ui()`. Checking the new suspension result only after that
function returns is too late. Graceful release needs a pre-teardown cancellation
barrier and continued polling. Forced ownership loss and process death are not
solved by this barrier; persistent operations remain disabled until independently
qualified recovery exists. The recovered implementation below now supplies the
entry-point barrier and fixed-contract transport, not complete workflow execution.

## Numeric observer ABI: static evidence, not a target result

Static ARM disassembly of the saved `libmodel-rpc-client.so` shows
`AccessNumericIntegerImpl::initObserverNotificationReLocks` at `0x4198f6a4`:

- Its virtual call at `0x4198f7f8` uses vtable offset `0x0c`.
- `r0` is the observer and `r1` is the integer loaded from access offset `0x54`.
- `AccessNumericIntegerImpl::getValue` reads the same offset at `0x4198eb24`.

This supports a candidate `changed(int)` method after the already recovered
base destructor/destructor/invalidation slots. **A numeric callback has not yet
been exercised on target.** No numeric observer has been enabled on this evidence
alone. Private disassembly is retained with the device-contract research receipts.

The getter also checks its cached-valid state before returning that field.
Consequently, repeated `getValue()` on an existing access is not independent
backend acknowledgement of a setter. Reconnection/refresh semantics, optimistic
setter-cache behavior and authoritative post-submission notification still need
qualification. Source-string revisions guard ownership, not numeric mutation
completion. Shared-root threading and destruction likewise need explicit
serialization and qualification, not assumptions from internal mutex calls.

## Adapter worker timeout and parent recovery

The adapter implementation worker timed out after 1800000 ms without a completed
handoff. The parent preserved its changed files and baseline manifest in
`/tmp/alvidaa-adapter-timeout-source.tar.gz`, with a hash inventory at
`/tmp/alvidaa-adapter-timeout-checkpoint.json`. No candidate was deployed.

Saved logs show two adapter/release-barrier tests, the legacy scalar and model
suites, and all three workflow tests with assets passing. Earlier launcher
failures came from missing vendor headers in the isolated snapshot. Supplying
that read-only header fixture allowed all five launcher tests to pass, including
92 injected window failures. The parent also compiled the actual candidate
`native_replacement.cpp` with the real ARM compiler/vendor headers using strict
C++11 syntax checking: passed. This is not a linked build or target run; the
worker's incomplete host-header stub is not equivalent to this check.

The recovered adapter explicitly leaves new workflow execution disabled and
requires separate facts for threaded reads and ordered legacy scalar settlement.
Focused review reproduced two P1 defects before import: revocation could finish
while transport attachment was blocked and still be followed by a setter; and
the release-refusal loop stopped consuming DirectFB lifecycle events, allowing a
late lost-focus event to be followed by a clean-release receipt. Default-false
qualifications prevent exposure of the new write path, not the need to fix it.

The parent corrected the isolated candidate's release loop to drain lifecycle
events without accepting gestures or drawing, including a second drain after
settlement. A full bounded batch is not treated as an empty queue. Forced loss
suppresses the clean receipt independently of the presentation's answer, and a
seen destroy event suppresses window opacity/destroy operations. Targeted host
regressions pass for late lost-focus/close/destroy, event backlog, failed event
reads, forced refusal and loss queued by the final suspension attempt. All five
launcher tests, including the 92 injected failures, still pass. Active LSP probes
for the two changed C files were inconclusive, not confirmed clean.

The separate mutation-fix lane now reserves mutation admission after RPC
attachment, under the adapter state mutex but without holding that mutex across
vendor calls. `ownership()` returns an explicit quiescence acknowledgment:
revocation is immediate, but admitted or uncertain mutation keeps that result
false. Exceptions after admission cannot become settled rejection. The parent
combined both fixes in the isolated adapter candidate and updated the native
caller to check quiescence before graceful release, app departure and final close.

Independent follow-up review closed both P1 host-level findings, including their
original reproductions: revoked attachment produced zero writes; late focus loss
was consumed and produced no clean-release receipt. Updated caller acknowledgment
checks were also reviewed. All 32 imported files matched the reviewed candidate
hashes before subsequent documentation updates; unrelated canonical changes were
preserved. Canonical adapter (2), scalar boundary (1), workflows/raster (3 with
packaged assets), launcher (5), model service and replacement tests pass. Active
LSP checks returned no diagnostics, but only 3 of 11 paths were confirmed clean;
8 remained inconclusive. This is not a claim of complete static-analysis coverage.

A separate linked ARM build is retained at
`firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/native-settings-reviewed-candidate-001/`:
2,333,132 bytes, SHA256
`0475df31a0b7bff81cd0fe5871ec1fe7fb7e261670c2ccadfd5a1322bb4146b9`.
The previous accepted candidate is untouched. The new binary adds
`GLIBCXX_3.4.19` for `std::chrono::_V2::steady_clock::now()`. A read-only TV capture
verified that exact export in `/lib/libstdc++.so.6`, matching its existing pin
`2aee41a630f8fac81b138b08929e1a483da75f117d612858f6f9d257a1fb03b8`.
Stock/lower-service identities were unchanged; no TV files were written. The
private receipt is `server/keys/native-device-contracts/runtime-steady-clock-pin.json`.
This establishes symbol availability, not execution of the new candidate on TV.

Write qualifications remain false and the new candidate has not been deployed.
Partial implementation and passing host checks do not complete the full settings
replacement; new persistent workflows still lack executable, qualified adapters.

## Embedded broker dependency trap

Importing the generalized app broker added a top-level relative require for
`native_app_profile.cjs`. The standalone supervisor evaluates embedded source,
so its former loader cannot resolve this new sibling from a TV filesystem.
This would fail before takeover, even for the unchanged Plex-only configuration.

The profile dependency is now lazy for legacy Plex, and current packaging embeds
one shared profile module through an explicit dependency map. Missing relative
dependencies fail closed; profile capability identity survives embedding and
plain object copies remain rejected. All 56 focused app/broker tests pass,
including two new embedded-loader regressions. Supervisor JavaScript and packager
Python syntax checks pass. No generic app profile was enabled or launched.
