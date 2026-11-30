# Staging before takeover; Plex round trip on the current build

## Change

`replacement-trial-001/takeover.cjs` now uploads the UI package, renames and
hash-pins the executable while stock `hisenseUI` is still running. The cleanup
guard is armed only after staging, so its 210 s clock starts at takeover. A
staging failure removes only the fresh `/dev/shm` stage; stock is never stopped.
The pre-takeover upload deadline is 180 s (`upload.cjs` default stays 30 s).
Child stdout/stderr/exit capture is attached immediately after spawn, so
"replacement absent" now carries exit code, signal and up to 2 KiB of stderr.

Trap: if the takeover node process is hard-killed during staging there is no
guard yet, so a ~49 MB stage can be left in `/dev/shm`. Stock is unaffected.

## TV evidence (candidate010, same boot 543b59ed-…)

| Trial | Mode | Result |
| --- | --- | --- |
| `fmtv-20261118T012138Z` | navigation-only | ui-staged (48,717,600 bytes, 69 files, 21.9 s) before watchdog-armed and stock-owner-stopped; first frame, navigation completed |
| `fmtv-20261118T012312Z` | Plex trial | submitted, wait-return, completed at generation 2, renderer exit 0 |
| `fmtv-20261118T012650Z` | Plex trial | same, exit 0 |

All three recovered stock on the same boot with lower services unchanged and
the stage removed.

## Not shown

Both Plex trials started from sourceName `dmp`, the ordinary admission path.
The trial-only `--plex-trial-fresh-idle-none` path was opted in but never
exercised: the `None` start state seen in finding 132 did not recur, and what
produces it is unknown. The early-exit capture path has not fired on hardware.
