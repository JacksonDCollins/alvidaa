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
| YouTube | returns (owner, Back and Home, earlier build `T023045Z`) | returns |
| Netflix | returns by the state rule, settle 1.4 s (two Backs) | not run |
| Prime Video | not achieved: keys were pressed blind, no exit found | returns |
| 9Now (browser) | **does nothing**: menu item Exit is selectable but the app stays | returns |
| Plex (browser) | **does nothing**: Back at the user picker leaves it there | returns |

For the two browser apps no message reached the launcher and the model did not
change when the in-app exit was pressed. How stock handles a browser app's
exit request is not known; it was not compared under stock.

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

- Whether a picture setting reaches the panel is unverified. The launcher
  makes the same call as stock (`setIntValue` on
  `kilby.sl2.i32.video.brightness`), but the owner saw no change. Picture
  processing may simply not act on the launcher's graphics layer; Backlight,
  or a look at an HDMI input after the change, would tell.
- Captures of Netflix and Prime Video are scrambled or black, so their screens
  cannot be checked unattended.
- The interactive runner sometimes leaves a 2 MB stage directory in
  `/dev/shm` when a session is killed from the host; one was removed by hand.
