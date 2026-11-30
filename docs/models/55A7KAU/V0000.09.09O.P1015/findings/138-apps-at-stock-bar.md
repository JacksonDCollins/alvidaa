# Catalog apps enabled at the stock-VIDAA bar

## Decision and change (candidate013, sha256 dc1f054c…61d417)

This uses the same owner decision as findings 136 and 137. Before this change only
Plex (42) could launch: the browser profile registry was empty, and every app needed
a pinned, compiled, individually qualified profile. That requirement is dropped for
browser-type apps. The launcher now sends the request that stock `537.js` class `ot`
sends. A launch succeeds when the shared model app status reports that `appId` as
`started`, joined the same way as Plex. Exit uses the existing owned exit path and
returns to the launcher in the same process at the next generation.

An app is launchable when all of these hold:

- Its runtime ID is not one that `At()`/`it()` dispatch away from the browser class.
- It has exactly one `AllAppsData` tile with an `https://` `url` and an `openMode`
  in 93/95/97/98/99/100/101/102.
- `packaged` and `configUrlDownload` are both 0.
- It has no `appconfig_index.json` entry, no `/APPS/pkgs/appinfo.json` entry and
  no config shadow under `hisenseUI_shared_data/appconfig` or `phoenix_common/configs`.
- `/opt/webengine/configs/<id>_config.json` is a regular file owned by root or
  UID 313, not group- or world-writable, and at most 10 KiB.

The root broker reads that config when the app is launched: `O_NOFOLLOW`, checked
before and after the read, with no hash pin. Every other case uses a request we have
not recovered, so it stays refused. Payload keys and order match the TV-qualified
Plex request. `isGameApp` is `!!AppConfigs.isGameApplication`, as in `537.js`.

- Root `NativeCatalog` publishes `launchable: true` per app. The marker carries no
  URL or config. The Shell refuses unmarked non-Plex tiles with "This app cannot be
  launched from alvidaa yet".
- The broker (`native_service.cjs`) resolves the route at `prepare`. At `launch` it
  resolves again, fails closed if the URL or store type changed, then sends
  `model-launch G T STORE URLHEX CONFIGHEX GAME`. The native side bounds those
  fields and builds the payload (`native_browser::catalog_launch`/`launch_payload`).
- Plex keeps its pinned FD7 profile, its `checkPlexProfile` gate and a byte-identical
  payload. Catalog apps require only the pinned stock sources (`checkBrowserFirmware`).
- Ads replies use the stock generic handler, which filters by `vidaaAppKey`, for the
  launched `appId`. The trial logs any other private app event as
  `app-message-unanswered`. Those rows hold identifier fields and key names only.
- Kept: one shared model root, consent/EULA, parental and hotel refusal, 192 MiB
  floor, final owner check after blocking reads, no retry after an uncertain send,
  one app or source at a time.

## Refused (native dispatch; no recovered request shape plus activation join)

Netflix 1, Prime Video 2, YouTube 3, Vudu 4, TV Browser 16, YouTube Kids 38,
Google Play Movies 188, EPOS 190, YouTube TV 193, Freevee 2105, Yeelight 2359,
and the system IDs 34, 44, 165, 206, 364, 365, 369, 370, 391, 1724. `537.js`
contains native class builders (for example Amazon/Vudu/Cobalt). Their input fields
and the model `sourceName` that would prove activation are unrecovered, so no
payload was guessed.

## Trial

`run-fmtv.py --execute --app-trial ID --candidate …/native-apps-candidate-013`
runs the Plex trial path, aimed at one tile. It navigates and selects the tile
through the Shell and holds for 8 s after activation (Plex holds 32 s). It then makes
the same explicit exit request, verifies the generation-2 restored view and exits
the child with code 0. The summary adds `appId`, `appCompleted` and
`appMessagesUnanswered`. `--app-trial 42` is the Plex trial.

## TV evidence (candidate013, same boot)

| Trial | App | Result |
| --- | --- | --- |
| `fmtv-20261118T030054Z` | 9Now 1671 | submitted, wait-return, launcher back at generation 2, renderer exit 0 |
| `fmtv-20261118T030230Z` | Plex 42 | same, exit 0 (regression check) |

Both started from sourceName `dmp` and recovered stock with lower services
unchanged. The only unanswered private messages were two `AppStatus`
notifications (from `apm` and `browser`), which are not requests; Plex gets the
same two. 9Now needed no app-specific reply.

## Open

- Only 9Now and Plex have run on the TV. Other launchable tiles (Disney+ and
  the rest) share the path but are untested. Nobody watched the panel, so that
  9Now actually rendered and played is unconfirmed.
- Exit still uses the Plex-qualified HDMI3 last-source envelope (finding 119).
- `name` is `"browser"` because launcher tiles carry no `appName` in the Plex
  capture. That this holds for every tile is unverified.
- A Plex config update still blocks takeover startup, because the existing Plex pin
  and FD7 hash were left unchanged.
