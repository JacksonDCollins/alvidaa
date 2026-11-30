# First GUI-absent native Plex owned round trip

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Acceptance result

`takeover-20261114T113529Z` passed the bounded, coordinator-controlled path:

1. The sole replacement launcher drew its DirectFB menu with stock GUI absent.
2. It actually released graphics/input, submitted one native Plex launch, and
   correlated activation with fresh model getters and notifications.
3. The scoped app-message reply described in [finding 84](84-native-app-message-handshake.md)
   let Plex finish loading to its profile-selection screen. The during screenshot
   was inspected; this is no longer just a loading-spinner result.
4. One explicitly requested normal exit stopped Plex through the native source
   service. No generic browser stop, Home URL, or app-206 launch was submitted.
5. Correlated exit evidence and fresh getters authorized a new rendering lifetime.
   The controller entered launcher generation 2, DirectFB was recreated, and the
   after-key screenshot showed the custom menu with Plex still selected.
6. Only after this return did the acceptance harness shut down. It released the
   second graphics lifetime, unregistered, restored one stock GUI on the same
   boot, and removed the override and temporary stage. Lower services were
   unchanged. Stock restoration is cleanup, not the return evidence.

Private logs are under `server/keys/native-plex-profile/trials/`; screenshots and
build receipts remain in the gitignored replacement-trial directory. The tested
ARM binary was 127720 bytes, SHA256
`f7c757d0f4f0359d28b8d5cc4f2ba5ab44a7b52446f48671f2817076d6af30ae`.

## Installed Exit policy, not a guessed browser stop

The observed last-source descriptor identifies the launcher (id `206`), while
its physical input is `HDMI3`. The installed normal-Exit path for that profile
falls through to the existing physical input. The qualified source action has
five positional arguments: fresh timestamp, reason `9`, `HDMI3`, `1`, and an
option object containing `ExitBy: exitKey` and `startAppFrom: 201`.

The opt-in provider accepts only that observed last-source/input combination.
It checks the native Plex session, policy, independent caller ownership and
revision before submission. The native service rereads the profile and getters
immediately before invoking the action; changes refuse the operation. It never
selects an arbitrary input or interprets caller metadata as permission to launch
stock Home. The 196608-KiB memory floor and existing storage guards are unchanged.

The stop-only qualification `takeover-20261114T112436Z` established:

- a single exit request, followed by app `42` / `stopped`;
- current source `None` with the new exit timestamp;
- the matching action-result callback with an empty argument vector and no error;
- browser-to-launcher `AppStatus` / `stopped`, sub-app `42`, parent `206`,
  `exitway: exitByApm`.

Neither synthetic Back nor an otherwise unhandled Exit had supplied that policy.
Back at the Plex profile screen left the profile screen visible.

## Return requires joined evidence

The broker joins the explicit exit request, matching successful action result,
newer stopped/current notifications, the addressed stopped route, and a fresh
snapshot. Focus, a stopped notification, or an action result alone is insufficient.
It then asks the native service to validate the snapshot again before calling the
shared controller's owned-return operation. Getter or revision changes refuse the
return. Firmware mode rejects the emulator's plain `return` command.

The final trial had two renderer entries and two actual graphics releases. Its
fresh return snapshot was revision 7, with the exit session timestamp and
`42/stopped`; generation 2 displayed before cleanup began.

## Scope still not accepted

This is one bounded round trip, initiated by the guarded coordinator. It is not
persistent-startup acceptance or a completed everyday launcher product.

- Physical-remote Exit/system-key handling is not qualified; the coordinator
  explicitly requests the exit policy after synthetic input.
- Repeated launches in one firmware session are not implemented by this broker.
- Plex reached profile selection; no profile/PIN was selected and no playback,
  DRM, audio, or media navigation was qualified.
- Other last-source/input profiles fail closed, and other tiles are not qualified.
- Normal interactive/app duration remains unlimited; the harness alone is timed.

No reboot, wake, reset, OTA change, persistent startup edit, or foreign-process
signal was used. The app-message cache was read, not rewritten or synthesized.
