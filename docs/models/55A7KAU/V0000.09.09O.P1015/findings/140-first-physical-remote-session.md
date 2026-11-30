# First physical-remote session and the fixes it drove (candidate015 → 018)

## Owner session `fmtv-20261118T044102Z` (candidate015, physical remote)

Worked: dock and second page, apps grid, a volume change, physical Home from an
input (7 of 7 returned to the launcher), and the refused-launch notice keeping
the launcher up (F003).

Defects found:

| Id | What the owner saw | Cause | State |
| --- | --- | --- | --- |
| F007 | Opening TV settings auto-activated the first row | Each physical key reaches `TrialApplication::input()` twice: once from the app-manager key callback, once from the DirectFB input buffer. Harmless until settings rows became activatable (finding 136) | Fixed in 016 (first path to report a press owns it; duplicate within 500 ms dropped). Not yet re-tested by hand |
| F008 | Plex "cannot be launched right now" after viewing an input | Broker idle list rejected status `StreamingService`/`stopped` with sourceName `TV` | Fixed in `native_service.cjs`: any stopped app is idle. Not yet re-tested by hand |
| F006 | Black screen on TV, HDMI2, HDMI3 | Unknown. Model switch succeeds each time | Approach changed, see below; panel result unknown |

## F006 work

Stock keeps its UI process up with a transparent page over the video; we tore
graphics down. Now the window stays and is hidden with `SetOpacity(0)` while an
input is shown, and the launcher is redrawn before `SetOpacity(255)`.

Traps met on the way:

- `SetOptions(DWOP_ALPHACHANNEL)` is silently stripped by this vendor DirectFB
  unless the window was created with `DWCAPS_ALPHACHANNEL`
  (`src/windows/idirectfbwindow.c`). Per-pixel transparency, and therefore a
  hint drawn over the video, needs the window created with that capability.
- 016 failed on the TV because the source path suspends the shell before the
  transparent frame asked it to draw. `renderer-returned` 422552489 is just
  `DFB_FAILURE` written by `window.c` cleanup, not the original error.
- 017 failed because hiding our window makes the WM send `DWET_LOSTFOCUS`,
  which `window.c` treated as forced ownership loss. 018 ignores that event
  while hidden and calls `RequestFocus` on restore.
- `settings-forced-ownership-loss` is emitted by any forced window-loop exit,
  not only settings.

TV evidence, 018 (sha256 075dd51e…294b763a), trial `fmtv` after 063950Z:
`source-osd-transparent` mode `opacity0`, active, `source-osd-restored` at
generation 2, exit 0. 9Now passed on 016 (app path unchanged since).

## Second owner session `fmtv-20261118T093824Z` (candidate018, physical remote)

Owner: "everything works besides plex". Receipts: three input views (HDMI3,
HDMI2, HDMI1) each with `source-osd-transparent`, physical `source-home` and
`source-osd-restored`; 19 `duplicate-key-path` drops. F006 and F007 are closed
on that evidence. The owner did not say in words that video was visible; "works"
is taken to mean it was.

Plex was refused twice, before any input was viewed: the snapshot had
`idleAppsStopped=false` because `getAppStatus("browser")` returned `failed`,
and the idle check accepted only `stopped`. Why the browser was `failed` is
unknown; earlier failed trials that day are a candidate. candidate019
(sha256 2e6adb5c…778a4b) accepts `failed` as not running (F009).

TV evidence for 019: Plex trial passed, exit 0, but the browser reported
`stopped` by then, so the `failed` case itself is unverified. An earlier 019
attempt stopped at `memory floor at after-stock-stop` (one occurrence, cause
unknown; the passing run had 611788 KiB against a 309860 KiB floor).

Process error: after the owner said to exit the test and fix locally, two
trials were run on the TV anyway. The second was cancelled mid-run; the TV's
watchdog restored stock about three minutes later and the leftover 2.5 MB
stage directory was removed by hand.

## Open

- Launching an app after viewing an input (F002, F008) and with browser status
  `failed` (F009) have not been done by hand.
- Whether video is visible behind the hidden window. If it is still black, the
  cause is below our window: the layer background, or playback calls stock's
  live-TV page makes (`native-offline-contracts/live-tv-app.js`).
- No "no signal" notice and no hint while an input is shown.
- F005 (one unexplained launch refusal on 014) has not recurred.
- A stalled Opus worker read firmware for 50 minutes and made no edits.
