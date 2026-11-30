# Native settings phase 2: exact source contracts and ownership correction

Offline source work only; no TV/network access, vendor execution, saved-PIN or
stored-password reads, startup hooks, partition writes or canonical edits.
The same SDK/archive hashes are recorded in
[native settings offline contracts](native-settings-offline-contracts.md).

## New source findings

- `setInputSourceLock` writes one comma-separated string. `getInputSourceLock`
  uppercases it; `4582.js` updates a token set and preserves other entries. A
  physical-input editor must not erase unrelated OPAPP lock tokens.
- `4074.js` / `2579.js` write `parental.lock.pin` only after new-PIN confirmation.
  The native implementation adds a vendor-verifiable prior challenge and a fresh,
  single-use PIN-change grant rather than copying any stored-PIN comparison.
  A device without a qualified challenge path stays unavailable.
- Bluetooth SDK device selection uses the same `device.select([address])` action
  for pairing/connecting/disconnecting, so current state is part of authorization.
  Forget uses `device.delete`, not select. Profiles 4/5 are headphone/speaker;
  stable states 0/1/2 are available/paired/connected. Pair choice is a string
  `"1"` or `"0"` (`8287.js`). Search stop is not pairing cancellation.
- Australian DVB-T manual setup is present: `9893.js` sets the firmware-reported
  channel string and invokes `ManualStart(["1"])`; `app.js::setDVBTOperator` selects
  STANDARD for AUS, with DVB-T=11 and STANDARD=200. `NetworkSet` converts numeric
  arguments to strings, yielding `["11", "-1", "200"]`.
- Automatic start builds `["0", CLM-enabled, UK-mute]`; the narrow AUS profile uses
  `["0", "0", "0"]`. This is not permission to apply UK/CLM/satellite semantics
  to the target or to invent missing regional installation screens.
- Source admission invokes `source.channel.search([wall-time-ms-string])`.
  The native executor must observe current resource admission for its exact
  request. It must not reproduce the vendor UI's timeout fallback as success.
- Scan Stop and Finish are separate actions. Cancellation needs Stop, observed
  stopped state, Finish and observed settlement. These operations do not establish
  channel-database restoration; that remains a device-qualification blocker.
- Service-attribute operation identifiers differ from status masks. `6468.js`
  uses DVB lock 16, ISDB lock 1, ATSC lock 2. `121.js` uses ATSC skip 1;
  `5071.js` uses ATSC favourite 0. Preserve the mixed action argument types
  `[string UID, integer operation, integer desired-state]`.
- **Correction to the first candidate:** `8433.js::setAuthMsg` uses EAP method 4,
  authentication 0 and empty identity for non-enterprise wireless, not method 0.
  Additional modes still require independently qualified security capabilities.

## Reproduced integration bug fixed

Independent review reproduced Home then Back dispatching ReturnToTV while
settings cancellation was unacknowledged. The shell now blocks every outgoing
action while pending; Home/checkpoint restoration cannot bypass the pending
state. Shell/Presentation suspend propagates failure and retains the raster.
C API close retains the object on refusal and stays pollable until settlement.
There are no destructor callbacks into a potentially expired adapter context.

Direct C++ owners must successfully suspend before destruction. The parent must
update shared entry callers to check the new return status before releasing
resources. Forced process death still requires qualified supervisor recovery;
this correction does not claim that deleting a process rolls back model work.

## Implementation and remaining scope

New native controllers and tests cover source locks, PIN-change challenge/grant,
Bluetooth audio management and consent, Australian DVB-T scan recipes, supported
channel attributes, additional wireless personal modes and the ownership
regression. No operation is device-qualified by these host tests.

Regional/cable/satellite installation, CI/CLM flows, channel sorting/deletion,
DVB favourites, enterprise/WPS/OWE networking, PIN creation/recovery, and complete
native accessibility/localization remain incomplete. OTA/reset/reboot remain
prohibited. See the [current phase-2 integration contract](../../../../../backends/directfb-launcher/native-settings-phase2.md)
for the exact API, stages, tested paths and missing adapter/recovery evidence.
