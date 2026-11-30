# Native Plex app-message handshake and exit-policy investigation

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Do not substitute a guessed browser stop

The installed default Exit handler pushes the root route with `vExit`. Its
live-TV route interceptor requests `LAST` through the APC source-task adapter.
That adapter reads the last-source descriptor and distinguishes physical,
virtual, OTT, IP and VIDAA-channel sources. This is not a universal browser
`reason: 5` command.

Two tempting shortcuts are wrong: the generic local-app stop builder is used
for virtual UI pages, and the apparent store-browser stop branch in APC is
inside `preload === 1`. Neither establishes a normal Plex stop payload.
No speculative stop was sent. Native key acknowledgements are automatically
sent by `AppManagerClient::notifyAppKeyEvent`; adding a second acknowledgement
would not be an evidence-based fix. Focus changes alone remain insufficient
return evidence.

## Plex asks the launcher for a permitted response

The first native activation trial delivered a browser-to-launcher APPMessage:
app 42, `MsgType: ads`, action and `msgCtx.funcAds: getAdsParameters`,
`pingType: 3`, plus a request correlation ID. The original native candidate
never answered it. Its loading spinner is therefore not proof of a usable
Plex session; whether this missing response causes the spinner requires testing.

Read-only inspection located the installed handler at
`/APPS/channelA/operation-ui/apps/ads/js/app.js`, 213710 bytes, SHA256
`4f8657d78a13958c75504bafc69a707738ca2ba89278b0da7f4b7bb0a9851cce`.
The stock UI maps `/opt/hisenseUI/lib/libcobalt.so`; the Cobalt ads implementation
reads the existing `vidaaAdsClientID` cache. The handler filters records by the
request's `vidaaAppKey`, changes ping type to 4, adds `DestAppID` and
`cbkData: {resultCode: 0, errorCode: "", data: matchingRecords}`, and sends the
preserved request envelope to `browser`. The request's nested publisher app ID
is not the native app ID 42 and must not be confused with it.

The cache is `/APPS/hisenseUI_applications/UI/vidaaAdsClientID`, observed as
UID/GID 311:311, mode 0640, 16818 bytes, 41 records. The captured Plex request
matches one existing record. Values and opaque request captures remain under
`server/keys/`; no identifiers are generated, logged publicly or changed.
No ad-network request or consent-setting mutation is added.

## Scoped candidate implementation

`native_app_message.cjs` recognizes only that permitted request, validates its
private encoding and bounds, reads the exact cache read-only/no-follow with
metadata checks, and reproduces the installed response. The broker queues at
most four requests, permits at most sixteen unique correlation IDs, and never
replies before shared-controller native ownership plus a fresh matching
browser/42 snapshot. Replays are ignored. Source/ownership changes deny replies.

The native transport accepts a bounded, sequenced reply only in the controller's
Native phase. It rechecks snapshot generation, revision and getters immediately
before the fixed launcher-to-browser APM send. It cannot use this command to
register a second owner or submit another source switch. Private fd8 carries
the callback envelopes; fd6 carries bounded reply commands. A successful send
receipt is not browser acceptance or completed UI loading.

`takeover-20261114T105314Z` refused during module preparation, before staging:
the TV's Node build lacks ICU support for fatal `TextDecoder`. The decoder now
uses an exact UTF-8 round-trip check instead. A subsequent read-only execution
on the actual TV loaded the module and read the cache successfully; all four
stock identities were unchanged and no replacement stage existed. The memory
floor remains 196608 KiB.

Live native reply delivery, completed Plex loading and owned return were still
unqualified at this checkpoint. The separately guarded read-only model probe
`shell-check-20261114T105135Z` passed with unchanged stock identities and cleanup;
current source was DMP and app 42 was stopped.
