# Two native round trips and automatic Exit acceptance

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Wake and admission trap

The operator authorized Wake-on-LAN. One standard magic packet was sent to the
previously verified TV MAC. SSH became reachable afterward; that timing alone
is not proof of what caused wake. Authentication remained strict. The boot ID
was unchanged, RAM was 354804 KiB available, and storage remained above the
65-MiB `/APPS` and 32-MiB `/var/local` reserves. BusyBox lacks a `sha256sum`
applet here; the existing Node crypto implementation verified the startup pin
instead. No reset/reboot fallback was used.

Trial `takeover-20261114T215706Z` refused admission: current source was DMP,
but the shared status channel reported `AirPlayDaemon/started`. Stock Home was
visible after cleanup. This was not permission to stop AirPlay or ignore the
shared channel's contents.

The recovered `AppManagerClient::getAppStatus(caller, target, output)` queries
native per-app state without launching/stopping an app. The sole-launcher
read-only trial `takeover-20261114T220605Z` returned success and `stopped` for
Plex, AirPlayBridge and AirPlayDaemon. An unconfigured/unknown name can also
produce a stopped result, so admission does **not** use the daemon query as
proof. It checks the configured `browser` and `AirPlayBridge` roles instead.

The firmware provider now queries both roles during admission and immediately
before launch. Only the exact `AirPlayDaemon/started` shared-channel case gains
this additional qualified idle path; DMP source, sole launcher ownership, pinned
profile, policy and unchanged baseline checks still apply. Failure, non-stopped
state or missing proof refuses that admission. No general whitelist of background
apps was introduced. During live Plex the browser query returned `started`,
while AirPlayBridge remained stopped; after exit the browser returned stopped.

## Two distinct repeat-test failures, preserved

- `takeover-20261114T221113Z`: the first automatic-key round trip passed and the
  second Plex launch activated, but the old 65-second cleanup watchdog ended the
  trial before the second Exit. The watchdog now gives only an explicit two-cycle
  test a fixed 165-second bound, covering its 150-second harness bound. Other
  trials retain 65 seconds; parent loss still initiates cleanup immediately.
  This does not add a routine app-use timeout.
- `takeover-20261114T221455Z`: the second exit profile was physical HDMI3 rather
  than launcher/206. It failed closed. Inspection of the installed APC branch
  confirmed that physical last-source uses `setLastSourceWithPysical`, the same
  recovered Exit-key source-switch helper used by the launcher fallback. The
  qualifier now also accepts exactly physical name/id HDMI3 with current input
  HDMI3. Other inputs, mismatched names/ids and TV-specific paths remain denied.

Both failures restored stock on the same boot and removed their temporary stage.

## Accepted two-cycle run

`takeover-20261114T221938Z` completed under one replacement process, with stock
GUI absent until cleanup:

| Cycle | Native launch | App reply | Native exit | Returned display |
| --- | --- | --- | --- | --- |
| 1 | request 1, generation 1 | sequence 1, result 0 | request 2 | generation 2 |
| 2 | request 3, generation 2 | sequence 1, result 0 | request 4 | generation 3 |

The harness injected normal Enter and Exit events into the qualified kernel
input device. The private APM Exit press/release route triggered the broker;
there was no coordinator `requestExit()` call. Duplicate callbacks did not
produce duplicate exits. Each return still required its addressed stopped route,
matching native result, fresh model evidence and native getter revalidation.

There were three renderer entries and three graphics releases, two returned
frames, no trial errors, unchanged lower services, and same-boot stock recovery.
The inspected second-cycle screenshots show loaded Plex profile selection and
then the custom menu with Plex selected. Screenshot filenames are reused by the
bounded runner, so the final pair represents cycle 2; receipts retain both cycles.

The ARM candidate was 132396 bytes, SHA256
`92b8226d744f21bc951f31901dff948aa331668b39c211db54cc3613495750c4`.
Full logs and callback bodies remain private under
`server/keys/native-plex-profile/trials/`; images and build artifacts remain in
the gitignored replacement-trial directory.

## Remaining acceptance

This qualifies two synthetic-input cycles and automatic handling of their APM
Exit events. It does not establish physical-remote IR delivery, profile/PIN entry,
video playback, audio, DRM, unrelated app tiles, standby behavior, or persistent
startup. No profile/PIN was selected. The TV was left running stock Home after
cleanup, not with an unaccepted persistent installation.
