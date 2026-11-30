# Native UI interactive session

The operator accepted a physical-remote session, explicitly offered before any persistent installation. Session `fmtv-20261116T005430Z` is **running**, not restored, at this checkpoint.

## Interactive mode

The private runner now supports `--execute --interactive` with the separate offline candidate. It does not inject keys, automatically launch/exit Plex, or impose an ordinary session/app duration limit.

The SSH host keeps its input channel open and renews a heartbeat every two seconds. The TV supervisor checks a 15-second host lease and renews an atomic monotonic lease file for the independent BusyBox monitor. Parent identity loss or an expired monitor lease invokes the existing stock-restoration implementation. The timed acceptance mode retains its 210-second monitor budget. An explicit authenticated stop message triggers ordinary cleanup; no reboot/reset fallback was added.

Interactive mode keeps bounded diagnostic tails and a per-second output limit rather than applying the short trial's lifetime output cap. Host event history and its private log are bounded. Resource admission, binary/library pins, process identities, gesture authority and the Plex profile/policy gates remain, including the 192 MiB check before physical-remote launch admission.

## Current state

- Cleanup monitor armed; native first frame and `interactive-ready` observed.
- First-frame HAL capture inspected: the native home screen is visible.
- No trial errors or stock-recovery event observed at this checkpoint.
- No synthetic input, playback, PIN entry, wake or persistent installation performed for this session.
- UI feeds remain offline and Plex is the sole enabled app action. Drawer/settings/language/shelf UI remains available; unqualified device actions stay disabled.
- The operator can now try the physical remote. No claim of physical-key success is made merely from startup readiness.

Private evidence is under `server/keys/native-plex-profile/trials/fmtv-20261116T005430Z*`. The owned host supervisor's diagnostic log/PID record are `/tmp/fmtv-interactive-live.log` and `/tmp/fmtv-interactive-live.pid`.

## Explicit stop

To request cleanup for **this session only**, create the private stop marker:

```text
server/keys/native-plex-profile/trials/fmtv-20261116T005430Z.stop
```

The host sends the stop message through the existing SSH channel. Then inspect the recovery receipt and independently verify stock Home, unchanged startup/lower services, and removed temporary override/stage. Do not signal a historical PID or launch stock Home to manufacture an owned return. Recovery has not yet been performed at the time of this record.
