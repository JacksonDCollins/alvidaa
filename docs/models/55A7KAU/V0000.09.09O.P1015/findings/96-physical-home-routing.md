# Physical Home routing in the interactive session

During session `fmtv-20261116T005430Z`, the operator reported that the remote-driven UI and Plex flow worked, but Home did not leave Plex. On native Home, pressing Home displayed `Return to TV is not connected`.

## Evidence and cause

Private key-only APM records captured physical Home as symbol **61445**, code **102**, key ID **63051**, flags **761**, types **1/2** for press/release. At inspection there were 16 paired Home events in the native/Plex phase and four in the launcher phase. No keys were injected for this investigation.

Two independent omissions explained the report:

1. `native_replacement.cpp` and the shared DirectFB translation treated Home as Back. The controller's Back-at-root branch deliberately reports `Return to TV is not connected`.
2. The native app-return broker only recognized the previously captured Exit envelope. Home events were observed but did not initiate that qualified return path.

## Prepared fix

- Home has its own native key value, passed through the worker boundary into the controller. It closes sheets/drawer, selects the Explore tab and returns to the shelf without a TV-source action or root Back warning. It also wakes the saver without launching anything.
- The exact captured Home envelope can request the existing qualified Plex exit/return path. It does not start stock Home, infer return from focus, or bypass the fresh profile/state/result/addressed-stop requirements.
- A press/release pair must belong to the same key; Home and Exit edges cannot be combined. Existing duplicate suppression, serialization and opt-in remain.
- Legacy non-Free-My-TV behavior remains unchanged. The emulator carries the distinct Home key too.

The scoped Home/Exit checks passed, and a separate ARM candidate built:

- Path: `firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/fmtv-home-candidate/`
- Bytes: 2048288
- SHA256: `35e5fd63c6fe829377b2aa7fce4ddb9960a377951005d6cbbf8c8674700b736f`

The running interactive session was not interrupted while preparing the fix. The operator then explicitly approved a temporary-session restart. Session `fmtv-20261116T005430Z` restored stock successfully with no trial/upload errors; independent pinned-SSH verification confirmed the same boot, unchanged lower services/startup hash, and no override/stage.

The Home-fixed candidate is now running in interactive session `fmtv-20261116T011203Z`: monitor armed, native first frame and `interactive-ready` observed. No reboot or persistent installation occurred. The operator subsequently confirmed that the fix works after being asked to try Home from Plex and from launcher menus. This records user-confirmed physical Home behavior on the new candidate; the interactive session remains running. Its private stop marker is `server/keys/native-plex-profile/trials/fmtv-20261116T011203Z.stop`; host diagnostics are `/tmp/fmtv-home-interactive.log` and `/tmp/fmtv-home-interactive.pid`.
