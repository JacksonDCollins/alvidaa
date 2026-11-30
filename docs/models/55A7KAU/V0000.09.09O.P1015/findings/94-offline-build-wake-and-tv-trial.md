# Offline feature build: wake and guarded TV trial

The operator explicitly requested Wake-on-LAN and a TV test of the new build. One magic packet was sent to the previously verified owned-TV interface after SSH was initially unreachable. SSH subsequently became reachable, authenticated with the pinned host key, and the interface MAC was rechecked. The boot ID remained unchanged; no reboot or power-toggle command was used.

## Trial

`fmtv-20261116T000909Z` used the separate offline ARM candidate from [finding 93](93-native-ui-offline-feature-build.md), SHA256 `64541ceb1075bf421b9d39d15a486c01ab6cd1e0e3c097dcad60733c84722b0d`.

The guarded RAM-only trial completed:

**Native Free My TV → installed Plex → native Free My TV → installed Plex → native Free My TV.**

- Native first frame received.
- Three renderer entries, returns and graphics releases.
- Owned launcher generations 1, 2 and 3; two injected Exit sequences and two native exit submissions.
- Zero trial/preparation/upload errors; runner exited successfully.
- Plex profile-screen and returned-native-Home HAL captures were inspected.
- No profile/PIN entered and no playback started.

Memory admission remained unchanged:

| Phase | Available KiB | Required KiB |
| --- | ---: | ---: |
| Preparation | 349000 | 65536 |
| Before takeover | 348820 | 65536 |
| After stock stopped | 609344 | 294500 |
| Before renderer | 743524 | 196608 |

The observed supervisor peak at the final admission point was 50208 KiB. This is not a total system or worst-case animation memory measurement.

## Restoration

The guard reported successful explicit stock restoration, unchanged boot/lower services, removed startup override and removed temporary stage. A separate pinned-SSH postflight independently confirmed stock GUI running, identical lower-service process identities, unchanged startup-script hash, no startup override and no `alvidaa-` RAM stage. A restored-stock HAL capture was inspected afterward.

Evidence, profile-screen captures and full logs remain private under `server/keys/native-plex-profile/trials/fmtv-20261116T000909Z*`. Preflight state is private in `current-offline-preflight.json`.

The TV was left on with stock Home restored. There was no persistent installation or startup change. This trial establishes the new build's native home rendering and repeated Plex ownership handoff; it does not establish every settings screen, photo animation under load, physical-remote behavior or playback.
