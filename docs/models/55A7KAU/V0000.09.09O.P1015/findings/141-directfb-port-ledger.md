# DirectFB port ledger (candidate023, 2026-11-18)

Build: `replacement-trial-001/native-apps-candidate-023`, sha256
`bbfecf7d486e946a23d51ff4735e104719e224ec020323699d294c88d06ca47c`. Rows
marked 022 were last run on `native-journey-candidate-022`; 023 adds only the
native-app launch code (finding 144). It runs
only as a supervised session started from the host with `run-fmtv.py`; nothing
is installed on the TV and stock VIDAA returns when the session ends.

"TV trial" means an injected-input trial that reads the TV's own state.
"Owner" means the owner used the physical remote and reported what was on the
panel.

## Works

| Feature | Evidence |
| --- | --- |
| Dock, second page, Apps grid, navigation | TV trial on 022; owner sessions |
| TV settings pages; one Select = one activation | Owner session 2 (fix F007) |
| Volume change by Left/Right, persists, restorable | TV trial on 022 (66→67, fresh process read 67, restored 66); owner |
| Input switch to HDMI1/2/3 with Home back to launcher | TV trials on 019; owner session 2 (fix F006) |
| Plex launch and return | TV trial on 019; journey on 022 |
| 9Now launch and return, also from a non-HDMI3 input | TV trials on 019; journey on 022; owner session 2 |
| App after viewing an input, twice in one session | Journey `fmtv-20261118T110607Z` on 022 (fixes F002, F008); journey again on 023 |
| YouTube, Netflix, Prime Video launch and return | TV trials on 023 (finding 144) |
| Refused launch keeps the launcher with a notice | Owner session 1 (fix F003) |
| UI package staged before stock is stopped | Every trial since finding 135 |

## Works in code, not exercised on the TV

- Mute, Balance, Headphone volume, Lip sync, Backlight, Brightness, Contrast,
  Sharpness: same write path as Volume. Backlight, Brightness and Contrast can
  step to 0.
- Browser-type apps other than Plex and 9Now (Disney+ and the rest).
- TV and AV inputs by trial (the owner selected TV channels by hand).
- App launch when the TV reports browser status `failed` (F009).
- App groups, favourites, visibility and Home settings (host tests only).

## Disabled or absent

- Vudu, Google Play Movies, TV Browser, EPOS, Yeelight and the system
  entries (pages inside stock `hisenseUI`). Tiles show "This app cannot be
  launched from alvidaa yet". YouTube Kids, YouTube TV and Freevee are
  implemented but appear not to be in this TV's app list, so they are unrun.
- PIN-protected settings, network, Bluetooth, channel tuning, input locks,
  colour/gamma/sound-mode/picture-mode rows: read-only or refused.
- No hint or "no signal" message while an input is shown.
- Speech (TTS) on target.
- Hot keys (Netflix, Source, Menu, Power) are not handled.
- Boot-time install. See `backends/directfb-launcher/FUTURE-WANTS.md`.

## Open risks

- F005: one app launch was refused on candidate014 with no reason logged. Not
  seen in about 14 launches since; refusals now log a reason.
- F009: the `failed` browser state could not be reproduced to test its fix.
- One `memory floor at after-stock-stop` stop on 019, once, cause unknown.
- Volume moved 14→60 between two trials (finding 136), cause unknown.
- "Inputs show video" rests on the owner's "everything works"; no trial looks
  at the panel.
- Native apps were launched and exited by trial only; nobody watched the
  panel, no playback was tried, and physical Home/Back inside them is untested.

Host suites: 68 native Python, 28 tv-runner Python, 28 runtime-compat Python, and 168 Node (including 19/19 emulator) pass.

## Trial commands

Run via `backends/directfb-launcher/tv-runner/run-fmtv.py --execute --candidate <dir>`
(with `--host <tv-ip> --port <ssh-port>`): `--navigation-only`,
`--settings-trial [--settings-expect N --settings-target N]`,
`--source-trial [--source-input ID]`, `--app-trial ID`, `--plex-trial`,
`--journey-trial`, `--interactive` (physical remote; stop with the printed
stop file).
