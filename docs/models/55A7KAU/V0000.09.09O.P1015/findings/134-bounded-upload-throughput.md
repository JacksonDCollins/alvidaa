# Fresh-idle experiment blocked by incomplete UI transfer

The user explicitly authorized Wake-on-LAN after the SSH timeout. One packet to
the known TV MAC restored access; boot ID and stock/lower service identities
were unchanged. No reboot command was issued. The trial runner itself retained
its no-wake/no-reboot policy.

Opted-in attempt `fmtv-20261117T115934Z` passed memory gates but timed out during
UI upload before any renderer frame. Stock recovery succeeded, same boot/lower
services, GUI14673/start34879117; override/stage removed. The generic error had
no progress counters, so it could not distinguish incomplete transfer from a
missing end marker.

Added count-only timeout diagnostics to fmtv/upload.cjs. The 30000ms deadline,
file/packet/total budgets, integrity checks and cleanup are unchanged. Regression
failed before the change and all3 upload tests pass afterward, covering no bytes,
partial file/closed descriptor, complete files without end marker, and late timer.
No paths or payload contents are emitted.

A separately announced bounded attempt `fmtv-20261117T120900Z` reported:

- files complete:5/69
- raw bytes received:17,118,602/48,717,600 at the30s deadline
- no first frame, submission, activation or owned return
- same-boot recovery, GUI15096/start34935552, lower services unchanged,
  override and stage removed

Thus this is incomplete transfer, not merely a missing end marker or a Plex
admission failure. Rough effective delivered rate was0.57MB/s; extrapolating
that rate would require about85s for the raw payload. This does not identify
whether network, processing or filesystem latency caused the lower rate.
No timeout was extended and no further target attempt is automatic.

Offline export reproduced69 files/48,717,600 bytes without TV access. Independent
32KiB deflate blocks with raw fallback measured17,099,418 binary wire bytes
(64.9% reduction), too close to the observed30s capacity to establish comfortable
headroom. Compression has not been implemented or target-qualified, and no
assets were dropped. Measurement: `/tmp/native-upload-measure-O3Juza`.

Logs: `/tmp/upload-progress-{red,green}.log`,
`/tmp/native-fresh-idle-plex-010.log`,
`/tmp/native-fresh-idle-plex-010-progress.log`. Private target receipts remain in
server/keys. Tasks151/153 and full replacement remain open; task149 diagnostics
remain separately deferred.
