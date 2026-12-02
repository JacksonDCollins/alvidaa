# Native apps launch and return (candidate023, 2026-11-18)

Build: `replacement-trial-001/native-apps-candidate-023`, sha256
`bbfecf7d486e946a23d51ff4735e104719e224ec020323699d294c88d06ca47c`. The
request shapes come from finding 142. Nothing is installed on the TV.

## What is sent

`kilby.sl2.action.source.switch` with `[timestamp, "4", payload]`, the same
call as browser apps. The payload names the family, uses
`"appType":"nativeType"`, `"pid":"206"`, `"reloadTV":"1"`, and carries no
`option`, `AppConfigs`, account data or token. Exit is the existing source
switch to the current input. Table: `native_browser_profile.hpp` and
`NATIVE_FAMILIES` in `native_app_profile.cjs`.

## TV evidence (`--app-trial ID`, same boot, stock restored each time)

| App | id | Source name | Status app name | After exit | Result |
| --- | --- | --- | --- | --- | --- |
| YouTube | 3 | `youtube` | `Youtube` | `paused` | pass, exit 0 (`fmtv-20261118T121054Z`) |
| Netflix | 1 | `netflix` | `Netflix` | `paused` | pass, exit 0 |
| Prime Video | 2 | `amazon` | `amazon_ignition` | `stopped` | pass, exit 0 |
| YouTube Kids, YouTube TV, Freevee | 38, 193, 2105 | — | — | — | not run: trial could not select the tile (`invalid-ui-command`); most likely they are not in this TV's 50-app list |

Regression on 023: journey trial (input, Plex, input, 9Now) passed, exit 0.
Host: 68 Python, 158 Node, CLI and runtime-compat suites pass.

## Things the research did not predict

- The status channel names a native app by a TV-side name, not its catalog
  id: `Youtube`, `Netflix`, `amazon_ignition`. The first YouTube run launched
  the app but never matched activation, so the trial failed and left YouTube
  running (paused) under stock. Fixed in `native_service.cjs`: the broker
  learns the name while the current source is our family with our launch
  timestamp, and uses it for activation and return.
- Netflix runs preloaded at all times (`/application/Netflix/netflix`), and
  YouTube stays resident after first use (`/opt/youtube/youtube`, ~105 MB).
  A later launch starts from status `paused`, which is accepted as idle.
- Native return rests on model state alone; the stop callback the browser
  path requires is not required for natives.

## Trap: `/var/local` filled up

YouTube's first launch wrote a 21 MB Cobalt cache to `/var/local/youtube`,
taking the 337 MB partition to 30.7 MB free, under the trial's 32 MiB floor.
204 MB was this project's old data under `/var/local/alvidaa`. With the
owner's approval the two archived KWin runtime directories were deleted
(`kwin-a543d1954544` 165 MB, `kwin-117ae4714173` 4 MB) after checking they
were not mounted or mapped. Free space is now about 195 MB. The rest of
`/var/local/alvidaa` (about 35 MB) and old `alvidaa-*` directories under
`/APPS` are untouched.

## Open

- Evidence is the TV's state. Nobody watched the panel, so "Netflix showed
  its UI" is unconfirmed, and no playback was attempted.
- Physical Home and Back while a native app is in front are untested. Exit
  in the trials is an injected request.
- Still refused: Vudu 4, Google Play Movies 188, TV Browser 16, EPOS 190,
  Yeelight 2359 and the system entries (pages inside stock `hisenseUI`).
- Native versions of the web apps: see finding 143. Conclusion: keep them as
  web apps; nothing was installed.
