# Native UI trial: packaging and resource admission

The operator authorized temporary staging and a bounded native UI/Plex trial,
with guarded stock restoration, no wake or reboot, no PIN/playback interaction,
and no persistent startup changes. Hardware acceptance remains **blocked**, not
complete.

## Offline preparation

The separate Free My TV candidate remains unchanged from finding 89. A complete
ARM UI package was prepared: 151 files, 33,127,532 bytes, including the native
executable, ARM image converter, immutable source closure, fonts, locale tables
and retained license notices. The packaged Node worker started and produced an
`FMTV2` scene in a host smoke test.

Disk staging was rejected: observed free space was 35,348 KiB in `/var/local`
and 70,208 KiB in `/APPS`, too close to the respective 32 MiB and 65 MiB
reserves for this package. No existing files were deleted.

The candidate trial instead streams bounded, hash-checked chunks into a fresh
RAM directory **after** guarded stock shutdown and a further memory/storage
check. It does not extract an archive or accept arbitrary destination paths.
The executable is checked against its build receipt before execution. Static
files remain supervisor-owned; only the scene/cache directory belongs to UID
311. The native process receives separate asset/scene directory descriptors
9 and 10.

The private trial harness now uses a fingerprinted BusyBox monitor to avoid
starting an additional Node runtime while stock Home is present. It checks the
parent's PID, start time and executable and uses a 210-second monotonic deadline.
On loss or expiry it invokes the existing Node recovery implementation. Host
process tests cover parent loss and ordinary monitor shutdown. Recovery stops
only identity-matched owned processes and removes the owned UI RAM package
before unmasking stock startup. Existing legacy recovery tests remain passing.
These new harness paths are **not yet hardware-qualified**.

Post-attempt review caught a directory-permission trap: a restrictive supervisor
umask could remove the worker group's read/search bits. Upload now explicitly
sets immutable directory mode 0750, with a regression test under umask 0077.
Validation passed 172 public JavaScript tests, 20 native tests, Go decoder tests,
nine private guardian tests and two monitor process tests. The repository and
whitespace checks also passed.

## Attempt and result

The UI-only attempt `fmtv-20261115T104907Z` was rejected by the existing
**196,608 KiB MemAvailable admission floor**. It stopped before creating a RAM
stage, arming the monitor, mounting an override, stopping stock Home, or starting
the native executable. There was no rendered frame and no Plex attempt.

A subsequent read-only check confirmed:

- the stock process and its start time were unchanged;
- the stock startup-script hash was unchanged;
- no startup override was mounted;
- no `alvidaa-replacement-*` RAM stage existed.

The read-only shell snapshot reported 215,216 KiB available before starting its
Node observer; this does not contradict the failed in-process admission check.
Observer/supervisor memory is part of the running system's resource use. The
failed attempt did not log an exact in-process value, only `memory floor`.

Full attempt evidence stays private under
`server/keys/native-plex-profile/trials/fmtv-20261115T104907Z.*`.
No wake packet, reboot, unrelated-app termination, or reserve relaxation was
attempted. The previously accepted legacy two-cycle result is unchanged.

## Remaining acceptance

A new trial requires sufficient headroom to pass the same admission checks.
Native surface locking, rendered appearance, memory/performance, owned Plex
return, and repeated UI reacquisition remain unverified for this candidate.
Physical remote, PIN/profile, playback and persistent startup acceptance remain
separately deferred. Full visual parity and additional action adapters are also
not established by the package/worker tests.
