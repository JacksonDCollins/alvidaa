# Input switching enabled at the stock-VIDAA bar

## Decision and change (candidate012, sha256 aa811317…b7ff0f)

Same owner decision as finding 136. Source switching sends
`kilby.sl2.action.source.switch` with `[timestamp, "9", input, "1"]` and accepts
the switch when a later read of `kilby.sl2.str.source.input.current` equals the
requested input ID. The resource-grant, hardware-completion and release receipt
requirements (findings 121–127) are removed. There is no release call; Home
returns to the launcher in the same process at the next generation.

Kept: one shared model root, consent/EULA, parental and hotel refusal,
input-lock lists, no PVR/timeshift, 192 MiB floor, final owner check after
blocking reads, no retry after an uncertain send. The single switch is
`native_source::switching_enabled` in `native_source_contract.hpp`.

## TV evidence (same boot)

| Trial | Initial | Requested | Active after | Returned | Exit |
| --- | --- | --- | --- | --- | --- |
| `fmtv-20261118T023213Z` | HDMI3 | HDMI3 | 20 ms (already current) | generation 2 | harness race, see below |
| `fmtv-20261118T023405Z` | HDMI3 | HDMI1 | 209 ms | generation 2 | 0 |
| `fmtv-20261118T023520Z` (fresh process) | HDMI1 | HDMI3 | 211 ms | generation 2 | 0 |

The second observer connection is accepted (`source-authority` result 0) and
`input.current` uses the same uppercase IDs as the input list. All three
recovered stock with lower services unchanged.

## Trap

The first run failed in the harness, not the TV: `takeover.cjs` judged the
child dead in a timer tick before reading its last buffered receipts, because
the child exits within 100 ms of `source-trial-completed`. Fixed by allowing
300 ms for buffered receipts before treating a vanished child as lost ownership.

## Open

- Evidence is model state only. Nobody looked at the panel, so "HDMI video is
  visible while our graphics are released" is unconfirmed.
- Home was injected. Whether the app manager delivers a physical Home press to
  us while an input is shown is unknown; if not, the user stays on the input.
- Signal presence is not checked: every input reports signal 0 (finding 99).
- Plex launch after a source switch in the same session is untested.
