# Plex profile qualification and native selection

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Actual catalogue, not the filtered RemoteNow list

Read-only inspection of the documented app-service inputs established:

- `launcher/AllAppsData`: Plex `unifiedAppName: "42"`, exact URL
  `https://app.plex.tv/tv-vidaa`, `openMode: "98"`, numeric `packaged: 0` and
  `configUrlDownload: 0`.
- `appconfig/appconfig_index.json`: no Plex entry.
- `/APPS/pkgs/appinfo.json`: package ID `16` only; no Plex package.
- No Plex profile shadows in the shared-data or `phoenix_common` lookup paths.

Captures stay under `server/keys/native-plex-profile/catalogue/`. The installed
APC, app-service, core-TV, SDK and shared-engine sources match the privately
analyzed hashes. `native_plex_profile.cjs` checks those pins and these specific
metadata conditions; missing/ambiguous data and configuration/package changes
deny. It does not itself grant ownership or replace live policy checks.

The actual checker passed against TV files in
`plex-policy-20261114T045800Z.json`, with stock identities unchanged and no
native action invoked. Core-TV's `isAlarmStartTv` is a current-route check,
not an inferred wake-reason value. The replacement must own its simple launcher
page; stock scan/setup/alarm/advertising pages are not implemented by it.

## Release-to-launch freshness

The broker previously supplied an idle baseline without checking its contents.
It now requires the supported DMP starting source, caller-qualified ownership,
and an eligible status. Source/session/status or revision changes during local
release cancel before launch. Static qualification is rechecked before sending
the launch command. The native transport also re-reads source/status and checks
its saved generation and callback revision immediately before invocation.
Unexpected model-snapshot commands cannot re-baseline during `Launching`.
These are stale-state defenses, not a server-side atomic compare-and-switch.

## Guarded selection trials

The opt-in private `--native-plex` runner wires fd6, the pinned fd7 profile and
an optional private fd8 APM diagnostic stream. Opaque callback arguments and full
native-trial logs are stored only under `server/keys/`. Stock recovery remains
the existing pinned, no-reset path. The deliberately bounded test sends one
selection, and only after verified activation may it send one test Exit.
Normal native app duration remains unlimited outside this acceptance harness.

- `takeover-20261114T050527Z`: refused at memory preflight, before staging.
  Follow-up verified the original startup-script hash, all stock identities,
  and no replacement stage. No launch was submitted.
- `takeover-20261114T051120Z` and `...T051746Z`: native rendering succeeded;
  synthetic Enter reached APM but not the global DirectFB input queue. No
  launch was submitted. Stock recovery, same boot, unchanged lower services
  and stage removal passed.
- `takeover-20261114T052209Z`: private input diagnostics established press/release
  types 1/2, **key code 28**, **symbol 0**, key identifier 62976 and flags 761.
  `DIEF_KEYCODE` is bit `0x0008` in the pinned vendor header. Again no launch.
- `takeover-20261114T052538Z`: normalizing only that qualified raw Enter event
  delivered owned input and reached native admission. Policy and profile checks
  passed, but the original status guard denied admission. No launch was sent;
  recovery and stage removal passed.

APM's raw event is copied, never modified in place. Input is accepted only while
our renderer is active; paused/released renderers cannot consume app input.
Unqualified raw key codes are not mapped. Directional input stays on the
previously qualified DirectFB path.

## Shared status channel trap

After registering the replacement, the snapshot reported
`appId: "launcher", appStatus: "registered"`, not the previous `42 / stopped`.
This channel reports registration events as well as browser sub-app state.
The broker now permits this **own-role registration** case only with separate
caller verification of the configured sole owner, successful registration,
live renderer and pinned static profile. It still requires DMP source and an
unchanged source/session/status baseline. A registration message by itself
is neither ownership nor a return intent.

## First native submission and correlated activation

`takeover-20261114T053221Z` passed the GUI-absent native admission, local
release, fresh baseline and one source-switch submission (request ID 1).
The ARM candidate was 112860 bytes, SHA256
`4e17c33fb8a39eb97f30e19d00f944d596325dc0399d6e08cf6e04dbb1367e4b`.

Observed sequence after submission:

1. Current-source notification: matching request timestamp, source `None`.
2. Current-source notification: same timestamp, source `browser`.
3. Action-result callback for request 1, with an empty argument vector; no
   action-error callback. This qualifies result delivery, not a general
   interpretation of future result arguments.
4. Shared status: `browser / registered`, then `42 / started`.
5. Fresh getters matched those notifications and the request timestamp, so the
   shared controller entered its native-app phase with graphics still released.

The private APM channel also delivered `readystart` with the matching session
ID and sub-app 42, then browser `started` with sub-app 42 and parent ID 206.
Thus the tested caller metadata worked for this launch without stock GUI;
this does not yet qualify its return semantics. No `/Launcher` fallback ran.

The activation screenshot shows a loading spinner, **not a completed Plex
home screen or playback**. This is native protocol activation evidence only.
After the controlled Exit, APM reported key code 174 and symbol 61538, but no
owned return or matching stopped notification was observed. Exit submission
must not be called successful app exit. The broker still emits no return intent.

Cleanup removed the override/stage, restored one stock GUI, preserved the boot
and lower-service identities, and used no reboot or wake fallback. Cleanup is
not return evidence. Native stop/return policy, physical remote operation,
completed Plex UI loading, playback, DRM and audio remain unqualified.
