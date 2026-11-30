# Interactive-readiness review and fixes (candidate014 → 015)

A fresh-context read-only review (`/tmp/interactive-readiness-review.md`) of the
settings, source and app changes found four defects for a human-driven session.

| Id | Defect | State |
| --- | --- | --- |
| F001 | App exit hard-required input HDMI3 | Fixed; passed on the TV |
| F002 | No app launch after an input round trip in one process; admission required sourceName `dmp` | Fixed in code; not exercised on the TV |
| F003 | Refused app admission released graphics and ended the session | Fixed in code; not exercised on the TV |
| F004 | `takeover.cjs` kept every event in an unread array | Fixed |

F002 removed the trial-only `--plex-trial-fresh-idle-none` path: an app is now
admitted from any idle launcher state whatever the current sourceName.
candidate015 (sha256 9f9b88c5…45fa3f3) adds `native-model-refused` and
`native-model-command-refused` receipts with a reason for every refusal in
`launch()`, `exit_to_input()` and `select_owned()`.

## TV evidence (same boot)

| Build | Sequence | Result |
| --- | --- | --- |
| 014 | HDMI3→HDMI1 | pass, exit 0 |
| 014 | 9Now with HDMI1 current (`fmtv-20261118T034356Z`) | **refused at launch**, `native-model-command-failed`, no reason; nothing sent |
| 014 | HDMI1→HDMI3, then 9Now | pass, exit 0 |
| 015 | HDMI3→HDMI1 (`fmtv-20261118T035308Z`) | TV sequence complete; harness race, see below |
| 015 | 9Now with HDMI1 current | pass: launch, exit to HDMI1, exit 0 |
| 015 | HDMI1→HDMI3 | pass, exit 0 |

## Traps

- The 014 launch refusal did not recur on 015 with the same sequence. Cause is
  unknown (F005, open). It is not the input: no launch check reads it.
- Second harness race in the source trial: the broker sets `failed` on the
  session's normal final `stop` row, and `takeover.cjs` checked that before the
  tick saw `source-trial-completed`. Fixed: only a failure before completion
  counts.
- A worker ran `rm -rf backends/directfb-launcher/tmp*` unreviewed. Those were
  `test_native_session.py` scratch directories; no tracked file was lost.

## Open

- F002 and F003 need one session that does input → Home → app → Home and one
  refused launch.
- The dev emulator (`emulator/native-session.cjs`) still expects the old
  "close-display denied" step.
- `native_browser_profile.hpp valid()` still requires `returnInput=="HDMI3"`;
  nothing uses it while the compiled profile registry is empty.
