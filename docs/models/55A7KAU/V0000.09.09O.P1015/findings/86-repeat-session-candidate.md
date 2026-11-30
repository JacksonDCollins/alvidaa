# Repeat-session candidate and unreachable-TV checkpoint

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

Following the accepted single round trip in [finding 85](85-native-plex-owned-round-trip.md),
the broker now admits a successive generation only after its owned-return command
and the shared controller's next launcher phase. The fresh admission must match
the previous exit's `None` source/session and `42/stopped` state; it is not a
blanket permission to replace an arbitrary idle source. Revision barriers survive
reset, while launch/exit/return flags and reply sequence numbers are reset.

The native service independently requires completed owned return, the immediately
next generation, and a launch timestamp later than the preceding exit. Its reply
and exit guards reset only when the next launch is actually submitted. Stale
generation commands remain refused. App-message duplicate tracking is bounded to
the current and preceding generation; it is not an unlimited historical replay
ledger. Native lifecycle correlation still uses fresh timestamps, request IDs,
model revisions and native getter revalidation.

Final offline checks passed: 19 native tests, 138 JavaScript tests, including 50
broker cycles with per-generation app replies and previous-generation replay
suppression, plus a second native launch/reply/exit sequence. ARM build, private
harness syntax, repository checks and `git diff --check` also passed. ARM build: 127720 bytes,
SHA256 `26cde84779626d5006a1a9e7c93560724109a7c95a0d18f9087a6e00a5dd9baa`.
These checks do not establish repeated live acceptance.

The opt-in private runner can request two bounded cycles under the same process.
It requires the returned frame before selecting Plex again, and retains the
196608-KiB memory floor. The previously qualified last-source/input exit policy
has not been broadened merely to make a second cycle pass.

## Live blocker

Attempt `takeover-20261114T142216Z` failed at the SSH connection, before any remote
script execution or staging. Private stderr records a connection timeout to
`192.168.50.34:8008`; the receipt file is empty. The host then reported
`BrokenPipeError` while writing the unaccepted script. Separate bounded TCP checks
could not reach ports 8008 or 36669. This does not establish whether the TV is
powered off, disconnected, or has a different address.

No wake, power toggle, reboot, or reset was attempted. Repeat-session hardware
acceptance remains blocked pending restored LAN reachability. Physical remote,
playback/audio and persistent startup remain unqualified.

The operator subsequently confirmed that the TV is turned off and requested
completion offline. No further TV connection or wake attempts were made.

## Offline Exit-key implementation

The broker now recognizes only the observed P1015 APM Exit envelope: symbol
61538, code 174, key id 62976, flags 761, and event types 1/2. It requires an
owned native phase, explicit exit capability, and a complete press/release pair.
Release-only events and duplicated presses/releases cannot submit extra exits.
An exit arriving during an app reply waits for that operation to finish rather
than overlapping commands. The existing policy/profile/source checks still run.

The private acceptance runner no longer requests exit directly after injecting
the key pair: the key route must work. It now fails if the expected owned return
frame is absent, including at the end of the second cycle. This new automatic
key route has **not** run on the TV; the earlier accepted trial used a coordinator
request. Physical IR behavior must be tested separately from synthetic input.

Tests also reject failed exit results, foreign sources and stale snapshots, and
prove that a matching model stop/result without the addressed stopped route
cannot return. No persistence or reboot testing was added as a substitute for
hardware evidence. Pre-existing diagnostics in pairing/firmware tooling were
deferred without modifying those unrelated files.
