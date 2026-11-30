# Shared native session controller — offline development

Profile: 55A7KAU / P1015. Recorded 2026-11-13. **No TV access** during this work.

The owner wanted to keep developing the native launcher with the TV off, rather
than maintain a separate simulated implementation of its lifecycle.

## Implementation

`backends/directfb-launcher/native_session.hpp` now owns handoff decisions in C++.
Both the ARM `native_replacement.cpp` entry and the host `emulator/session.cpp`
compile this exact controller. The emulator no longer calls `app_session.cjs`;
its JS bridge only supplies service responses, launches the owned stand-in and
transports renderer receipts. The original JS controller remains as an earlier
prototype with its existing regression tests.

The controller requires, in order:

1. Sole launcher identity ownership.
2. Admission for the selected app and current display generation.
3. Successful release of display resources.
4. A fresh baseline observation, one launch submission, and a newer observation
   of the selected app before entering the native-app phase.
5. An owned, fresh, app-bound, generation-bound return with increasing sequence
   before recreating the launcher. App/source changes or focus notifications
   cannot independently trigger return.

Preparation, release, service queries and activation have deadlines. App use has
no routine duration limit. Only one state request can be outstanding. Invalid,
late or missing service replies block safely; no launch retry, Home fallback or
power reset is added. A hung simulated admission request cannot prevent shutdown.

## Actual native entry changes

`TrialApplication` now separates temporary graphics suspension from terminal
shutdown. Release/focus-loss callbacks pause rendering; destruction is terminal.
`resume_owned()` refuses active, unclean or terminated instances. A focus callback
or framework resume notification alone cannot clear the pause.

The opt-in `--replacement-session` loop preserves the C model across windows.
It releases the window, global input buffer and DirectFB connection before
acknowledging complete release to the controller. After a validated return it
requests launcher-role focus again and recreates graphics. Held keys are cleared;
selection persists. The ordinary `--replacement-trial` remains one-shot.

## Service boundary: implemented protocol, firmware provider still pending

The new native mode requires an inherited service pipe/socket on **fd6**, in
addition to the existing fd3 receipt stream and fd4 ownership/heartbeat protocol.
It reports `stage: "session"` requests on fd3. fd6 carries bounded newline-delimited
replies, using the generation from the request:

```text
admit GENERATION 0_OR_1
state GENERATION APP_ID_OR_none REVISION 0_OR_1_FRESH
launch GENERATION 0_OR_1_SUBMITTED
return GENERATION APP_ID SEQUENCE 0_OR_1_OWNED_FRESH
cancel
```

The broker must enforce admission/parental/consent/timeshift/resource policy and
supply qualified native evidence. These flags are **not** permission for a caller
to invent firmware acceptance. The firmware-side parser refuses external start,
selection and release attestations; native renderer cleanup is local evidence.
Malformed, oversized and disconnected inputs fail closed.

**The Hisense firmware service provider is not implemented/qualified by this
change.** The existing live trial controller does not supply fd6 or enable this
mode. The action/observer work in [finding 77](77-native-app-handoff-contract.md)
still needs completion. This is an executable native lifecycle and service seam,
not a claim that Plex can already launch on the real TV. Keeping that boundary
explicit lets development continue offline without guessing policy bypasses.

## Verification

- **103 JS tests passed**, including **19 emulator integration cases** driven by
  the C++ controller and actual C software-rendered frames.
- **17 native host tests passed**; the new controller fixture performs 50 round
  trips, rejects wrong/replayed return events and malformed/late replies.
- The actual `TrialApplication` fixture performs 20 suspend/release/resume cycles,
  including rejection of focus-only return and terminal resurrection.
- ARM build with `-Wall -Wextra -Werror` passed: 73,384 bytes, SHA256
  `72ec523a5a73382d19ee46cc3be5cb6d7c2f063461cdb6284f39c16bb9b1cbe6`.
- Host demo passed; frames and trace are in `/tmp/alvidaa-tv-demo-XQxCZD/`.

The ARM binary was built locally, not deployed. The emulator still uses a Plex
stand-in; firmware ABI, real app activation/exit and hardware behavior remain
separate acceptance work. No startup, OTA, network or power settings changed.
