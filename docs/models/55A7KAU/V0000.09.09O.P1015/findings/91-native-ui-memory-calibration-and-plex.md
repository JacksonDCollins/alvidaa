# Native UI: staged memory admission and two owned Plex returns

This supersedes the memory-admission blocker in [finding 90](90-native-ui-trial-resource-admission.md), not its historical result.

## Why the original gate was restrictive

The operator authorized recalibrating the inherited 192 MiB pre-takeover gate.
Loading the existing recovery module without invoking it measured 19,404 KiB
RSS/peak RSS on the TV. That is a loader measurement, not a worst-case recovery
benchmark. The native UI harness now requires **64 MiB available before takeover**,
more than three times that measured footprint. The reserve is checked both
before staging the small recovery files and immediately before masking startup.
Legacy trials retain their original 192 MiB pre-takeover policy.

After stock exits, the native UI harness still requires:

- 192 MiB available, plus 64 MiB bootstrap allowance and the entire package size,
  before uploading the RAM package;
- package size plus 8 MiB free in the RAM filesystem;
- 192 MiB available before starting the renderer and before Plex selection;
- unchanged 65 MiB `/APPS` and 32 MiB `/var/local` disk reserves.

Memory observations are emitted with their phase, threshold and supervisor
RSS/peak RSS. This is staged admission, not a promise to keep every instantaneous
system-memory sample above a fixed value. Allocation failures and restoration
remain fail-closed; ordinary interactive sessions have not acquired a duration
limit.

## Firmware monitor trap

Attempt `fmtv-20261115T110647Z` passed memory admission but failed monitor
readiness: this firmware's BusyBox does **not** include the `readlink` applet.
The monitor exited its parent check and invoked the existing recovery code;
stock was never stopped and its startup was never masked. The recovery receipt
confirmed unchanged stock/lower services. The inactive, fingerprinted temporary
stage was subsequently removed after ownership, entries and mount checks.

The monitor now checks the parent's executable using shell `test -ef` on
`/proc/PID/exe`, together with PID/start-time matching. A no-action firmware
probe verified this primitive and fractional sleep. It did not invoke recovery
or interact with the GUI. The bounded 210-second monitor continues to invoke
only the existing recovery implementation on parent loss or expiry.

## Native UI rendering acceptance

UI-only trial `fmtv-20261115T110937Z` succeeded. The actual DirectFB Free My TV
screen was captured and inspected; this was not an emulator or browser-rendered
substitute. Observed MemAvailable:

| Phase | Available KiB | Required KiB |
| --- | ---: | ---: |
| Preparation | 205080 | 65536 |
| Before takeover | 205604 | 65536 |
| Just after stock stop | 441460 | 294496 |
| Before native renderer | 740204 | 196608 |

The later increase reflects asynchronous resource reclamation; stock RSS must
not be treated as an exact measure of immediately reclaimable memory. The
supervisor's observed peak RSS reached 50,188 KiB during the later staging phase,
when the larger post-stock budget was available.

The native executable exited zero, the guardian restored stock on the same boot,
lower services were unchanged, and the override and RAM stage were removed.

## Two-cycle Plex acceptance

Trial `fmtv-20261115T111217Z` completed:

**native Free My TV → installed Plex → native Free My TV → installed Plex → native Free My TV**

Evidence establishes:

- one replacement process and stock absent throughout the owned trial;
- two native UI OK gestures and two qualified synthetic Exit press/release pairs;
- launcher generations 1 → 2 → 3, with the existing correlated owned-return checks;
- three renderer entries and three graphics releases;
- zero trial errors, zero denied UI actions and native exit status zero;
- inspected screenshots of loaded Plex and the returned native UI with Plex
  selection preserved;
- same-boot stock restoration, unchanged lower services and complete temporary
  override/package removal.

Plex reached its profile chooser. No profile or PIN was entered and no media was
played. Cleanup restoration is separate from, and was not used to manufacture,
the two owned returns.

The separate candidate remains SHA256
`0f72ac04357d06b80a85bdba1f3853c080ecdf7261ccc902042282e3b5e9251c`.
The previously accepted legacy executable was not replaced. Full logs and
screenshots remain private under `server/keys/native-plex-profile/trials/`.

## Boundaries

This accepts the candidate's basic native rendering, temporary packaging/FD
wiring and repeated owned Plex handoff on this firmware. It does **not** establish
full visual parity, all-language hardware performance, long-duration memory
stability, additional app/input/TV-settings adapters, physical remote acceptance,
playback/audio, or persistent startup. No wake, reboot, unrelated-app termination,
OTA/network change or persistent startup modification was performed.
