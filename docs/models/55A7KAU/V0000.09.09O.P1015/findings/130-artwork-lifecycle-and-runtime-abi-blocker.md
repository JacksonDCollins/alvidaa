# Artwork lifecycle hardening and current-build startup blocker

## Corrected audit and imported lifecycle fixes

The earlier delivery audit missed private takeover.cjs: production already wired
NativeArtwork to NativeCatalog.setArtwork. No duplicate publisher was added.
The existing path now fences decode completion by cancellation epoch, rechecks
ownership/resources, waits for decoder settlement on teardown, and retains
exposed assets within the existing 192-file bound. Without reader acknowledgement,
time-based deletion could invalidate a paused reader or failed catalog replacement.
The same packaged decoder/hash, UID311 validation and 262144 KiB floor remain.

Parent review reproduced and corrected two additional defects: pending decode
must not stall fresh metadata/lock publication, and artwork admission must be
checked after blocking publication preparation, immediately before atomic rename.
The actual takeover fixture was updated to represent the new coordinator and
assert cancellation on release/exit; its initial incomplete fixture caused a
host timeout, not a passing test.

Canonical validation: **118 native JavaScript tests passed**, plus **13
Plex/takeover tests passed**. Backups: `/tmp/artwork-import-1en8adog/backup/`.
Logs: `/tmp/artwork-parent-red.log`, `/tmp/artwork-parent-green.log`,
`/tmp/artwork-canonical-js.log`, `/tmp/artwork-canonical-takeover-fixed.log`.

## Bounded target trial failed safely

Candidate009 has the same C++ binary as candidate008 (2,409,956 bytes; SHA256
`c64c2869f658d3e13a6865cf0e052ccabea7f24170362ea06d51cc51e8649e45`), with the new
supervisor modules supplied separately. Navigation-only trial
`fmtv-20261117T094908Z` stopped at **replacement absent**, before any native
first-frame or capture receipt. Memory admission passed, including 489232 KiB
after stock stop against the 309720 KiB gate. This is not navigation or artwork
target acceptance.

Recovery receipts confirm stock GUI PID12860/start34095652, same boot
`543b59ed-f384-44d1-90cb-b1d397d5d9e3`, unchanged lower services, removed override
and removed stage. No app/source/settings action, wake or reboot was requested.
Private receipts remain under server/keys; public failure log is
`/tmp/native-current-navigation-009.log`.

The supervisor checks identity immediately after spawn, before attaching output
listeners, so this failure lacks child stderr/exit evidence. Do not infer a
specific crash signal from the generic absence message.

## Confirmed binary/runtime incompatibility

Read-only comparison found a new undefined requirement absent from candidate004:
`__cxa_call_terminate@CXXABI_1.3.15`. A read-only copy of TV `/lib/libstdc++.so.6`
matched the existing pinned SHA256
`2aee41a630f8fac81b138b08929e1a483da75f117d612858f6f9d257a1fb03b8`.
It exports neither that symbol nor CXXABI_1.3.15. The current binary therefore
has an unsatisfied runtime requirement; host tests and successful ARM linkage
did not establish target compatibility. Interpreter and NEEDED library names
otherwise matched candidate004. Copy: `/tmp/alvidaa-runtime-check-7hDmH3/`.

Task150 tracks compatible build support and a predeployment ABI check. The TV
system library must not be replaced, exception handling must not be weakened,
and full replacement remains incomplete. Inspection also found readlink absent
both as a shell command and BusyBox applet; BusyBox `ls -l /proc/PID/exe` worked
for read-only executable identity checks.

## Isolated compatibility candidate — awaiting independent review

In `/tmp/alvidaa-runtime-compat-ycx8hvi3`, a scoped GNU-compatible termination
helper and symbol/version guard are implemented but not yet imported. Parent
validation passed 25 host guard/semantic tests. The guard accepts candidate004
and rejects candidate009. Both parent-owned ARM build paths pass the guard:

- Native UI: `4fbb0d2603fc2415886668733fee64b644e8e06bf540763f9707d20b3ff9c344`.
- Base: `806d712905c7a6253c4024587244b8c4c72edb6f190351bc998030d109ef4139`.

Both helpers are LOCAL FUNC, 136 bytes, with ARM EHABI entries; disassembly
shows begin-catch, saved-handler access at -20, indirect invocation, catch/abort,
and std::terminate fallback. This is static ARM evidence, not ARM exception
execution. Parent also added a mandatory run-fmtv gate before packaging/target
interaction, binding the checked artifact to the actual in-memory payload hash;
build-only checking would leave old incompatible candidates stageable.

Independent review found one binding blocker: separate pathname reads could
inspect compatible B while hashing and packaging incompatible A (A/B/A). The
same issue affected runtime pinning versus export inspection. It found no
additional blocker in helper semantics, ARM layout or symbol localization.

Parent reproduced this with three regressions (28 tests: one failure, two
errors before the fix). The guard now snapshots both inputs in a private 0700
directory with 0400 files and uses only those snapshots for metadata and hashes.
All **28 tests pass** afterward, including the actual runner A/B/A simulation;
both existing ARM artifacts pass the repaired guard. Logs:
`/tmp/runtime-snapshot-red.log` and `/tmp/runtime-snapshot-green.log`.
Active LSP probes of the two changed Python files were inconclusive, not clean.

No new target execution occurred. Narrow fix review, canonical import and
recovery-controlled target acceptance remain outstanding. Full replacement and
the unrelated task149 diagnostics remain unresolved.
