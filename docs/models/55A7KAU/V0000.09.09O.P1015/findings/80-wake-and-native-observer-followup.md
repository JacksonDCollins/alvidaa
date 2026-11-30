# Wake and native observer follow-up — in progress

Profile: 55A7KAU / P1015, 2026-11-13.

The owner explicitly permitted an attempt to wake the TV, otherwise continued
offline work. One standard WOL packet was sent to the previously verified owned
TV MAC after SSH was unreachable. SSH became reachable in the bounded polling
window and the pinned host key authenticated. This records temporal association,
not independent proof that WOL alone caused wake. No reboot/power-cycle command
was sent. Read-only inspection found boot ID
`543b59ed-f384-44d1-90cb-b1d397d5d9e3` and uptime 41437 seconds.

Read-only native probes `check-20261113T223914Z.json` and
`check-20261113T224216Z.json` preserved all four stock process identities and
removed their private stages. No registration, graphics ownership change or
model action invocation occurred in those probes.

## New evidence

- The vendor `Observer` and `ObserverString` RTTI compare equal to our declarations.
  Vendor-typeinfo `__dynamic_cast` succeeds. This excludes the suspected basic
  RTTI identity mismatch, but is not a complete callback acceptance test.
- Current/status string getters still work, with zero observed callbacks during
  the unchanged-state test window. Those static checks exited 126; the later
  changing-state check below passed.
- `kilby.sl2.string.datetime.time.utc` is absent (type 0) on this TV, despite the
  captured SDK containing that name. It must not be required as a string fixture.
- `kilby.sl2.i64.datetime.local.time` exists (type 8). Vendor int64 callback
  dispatch at 0x41952738 uses slot 0x0c and r2/r3 for a by-value 64-bit argument.
  A read-only clock observer received no samples and its getter did not advance
  in three seconds. A static/anchor clock property cannot establish that the
  notification system is broken; a controlled changing property is needed.
- The default remote-root factory uses `BIZ_PROXY_AUTOSUBSCRIBE` and defaults to
  enabled when absent. No process environment change was made.
- Installed Plex metadata was queried through the sole paired client, without
  launching it: registered origin/path `https://app.plex.tv/tv-vidaa`, no query
  parameters, store type 98, and no `urlType` field. Credentials stayed in
  `server/keys/`. This is metadata, not a captured runnable app bundle.

## Changing-state callback acceptance

`check-20261113T225549Z.json` passed after the native probe connected both string
observers and emitted an explicit readiness marker. Only then did the private
harness issue one Plex launch through the existing paired stock-UI service.
The current-app observer received two samples and the app-status observer one;
both matched their getters without invalidation. The probe exited 0, all four
stock process identities were unchanged, and its private stage was removed.

This establishes string notification delivery during an actual transition.
It does **not** establish GUI-independent launch, an action-result callback, or
an owned app-exit notification. The clock callback remains unqualified. The new
host observer test checks declarations, missing-initial-sample behavior,
changed values, invalidation and oversized-value rejection; it is not ARM ABI
or firmware acceptance evidence.

## Actual state schema and launch-policy source

The read-only query `query-trial-20261113T231043Z.json` exited successfully with
unchanged stock identities and its stage removed. With Plex active:

- Current source has string fields `sessionId` and `sourceName`; the latter was
  `browser`. It does **not** contain the app ID. The session value was a
  millisecond-epoch-shaped string; correlation with the source-switch request
  timestamp must be tested rather than assumed.
- App status has string fields `appId` and `appStatus`, observed as `42` and
  `started`. An earlier query contained `QDA` / `paused`: this is a shared status
  property, not a Plex-only channel. Browser source name alone cannot identify
  Plex, and a late getter can miss intermediate status events.

The installed engine chunk `hisenseUI/static/js/537.js` was captured privately:
141044 bytes, SHA256
`a32da977444d521a7b4c81ea1fac0a5c859468d6db059d26f755d4c5549e1e48`.
Its ordinary store-app builder uses `browserType`, store type 98 maps to `store`
and 720P, and dispatch is through `appC.sendCMD` after registered interceptors.
The captured SDK's Plex consent path requires both general DPP and EULA; its
special extra-consent entries are other app IDs. Network availability is
`kilby.sl2.i32.local.network.available`. Timeshift player constant 2 and stopped
constant 0 are present in the SDK; recorder state is a separate vector.
These findings are inputs to provider implementation, not proof that all
interceptor/resource/parental policies have been reproduced.

## Cleanup and remaining boundary

A HAL capture showed Plex's idle screen. A submitted `KEY_BACK` did not visibly
leave it, so submission must not be counted as key acceptance. One `KEY_HOME`
subsequently restored the stock Home framebuffer, confirmed by a second HAL
capture. That was cleanup of the stock-UI Plex test, **not** implementation or
acceptance of custom-launcher app return. No power toggle or reset was used.

The live firmware service provider remains in progress. Initial notifications
must not be invented, action submission is not activation, and app-bound return
must not be inferred from Home visibility.
