# Returning from apps by TV state, and what was tested (2026-12-02)

Sessions on the GPU build with the physical remote (owner) and with keys
injected on the IR input node (unattended). Stock `hisenseUI` was restored after
each session.

## `dmp` is the TV's home state

Before anything is launched the model reads current source
`{"sourceName":"dmp","sessionId":"<digits>_NotUpdateLastSource"}` with app
status `launcher/registered`. Six of six sessions that day started this way.
When a native app closes itself the model goes: app `paused`; source `dmp`
(session `local_app_<n>`); source `None`; source `dmp` again, within about a
tenth of a second.

## Rule now used

After the launched app has been seen active, the launcher returns when the
current source is `dmp` or `None` under a session that is not our launch, the
app reports left (`paused` or `stopped` for native apps, `stopped` for browser
apps), and that has held for one second. A fresh snapshot with the idle-apps
check is then taken before drawing. If the source becomes another app or a
physical input, the launcher keeps waiting and draws nothing. The app's
`exitByUser` message is no longer used. Home and Exit work as before. Receipt:
`native-return` with `rule` `state`, `launcher` or `launcher-after-left`.

## Results (`fmtv-20261202T033301Z` unless noted)

| App | Closed from inside the app | Exit key |
| --- | --- | --- |
| YouTube | returns by the state rule, settle 1.4 s (Back at the account picker; `fmtv-20261202T041306Z`) | returns |
| Netflix | returns by the state rule, settle 1.4 s (two Backs) | not run |
| Prime Video | returns by the state rule, settle 1.9 s (Back, Back, OK pressed blind; same session) | returns |
| 9Now (browser) | returns by the state rule, settle 2.0 s (menu, Exit, OK; `fmtv-20261202T040438Z`) | returns |
| Plex (browser) | returns by the state rule, settle 1.6 s (Back twice, "Exit", OK; same session) | returns |

Browser apps end `stopped` and follow the same source sequence as native apps
(`dmp`, `None`, `dmp`).

### Trap: an injected Enter is not the remote's OK

The first attempt appeared to show that browser apps ignore their own exit.
That was the test, not the launcher. The TV's app manager translates Linux key
codes to key symbols before passing them to apps: `KEY_ENTER` (28) has no
symbol (`key_symbol 0x0`, "No match App handle the key event" in
`/var/log/log.txt`), so the app never saw it. The remote's OK is `KEY_OK`
(352), symbol `0xf00b`. The launcher itself special-cases code 28, which is why
injected Enter works on the launcher but not inside apps. Separately, Back on
Plex's user picker does nothing under stock either.

`/var/log/log.txt` on the TV records the app manager's key dispatch and the
browser's handling per key; it is the place to look when a key seems ignored.
It also contains account tokens, so filter before copying anything out.

## Bugs found and fixed on the way

- Launching a second, different native app in one session failed with
  `service-timeout` and ended the session (`fmtv-20261202T031536Z`, Netflix
  then Prime Video). The learned status name of the first app was never
  cleared. Fixed; Netflix then Prime Video then 9Now then Plex ran in one
  session.
- Held D-pad keys did not repeat. They now repeat for navigation; Select,
  Back and Home stay single-shot. Confirmed by the owner.
- A scalar setting changed through the edit and review screens did not stay.
  The controller's snapshot went stale while those screens were open; it is
  now refreshed on each tick. The owner confirmed the value stays.

## Open

- Backlight changes are visible on the panel (owner, `fmtv-20261202T045550Z`),
  so scalar picture writes reach the hardware. Brightness makes the same call
  as stock (`setIntValue` on `kilby.sl2.i32.video.brightness`) but was not
  checked against video; no change was visible on the launcher's own screen,
  which may be because picture processing does not act on the graphics layer.
- Captures of Netflix and Prime Video are scrambled or black, so their screens
  cannot be checked unattended.
- Fixed: a session killed from the host left its 2 MB stage directory in
  `/dev/shm` after the watchdog restored stock. The next run now removes
  finished leftovers and reports the earlier watchdog result (`stale-stage`
  receipt). Confirmed on the TV by killing a session and starting another. A
  run killed during the upload still leaves its stage; that case is reported
  but not removed.
