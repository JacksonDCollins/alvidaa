# Native replacement: GUI-absent rendering and input verified

Profile: **55A7KAU / V0000.09.09O.P1015**, 2026-11-13.

The minimal native replacement now **registers, renders and handles synthetic
kernel input while stock `hisenseUI` is absent**. Two takeover trials completed
with renderer/unregister success and stock restoration on the same boot.
No reboot, standby command, Wake-on-LAN, firmware write or persistent startup
change was used. This closes the initialization blocker in
[finding 75](75-launcher-focus-gate-and-native-init.md), not the remaining native
app handoff, system controls or persistent-startup work.

## Root cause: dropped graphics-device groups

The intentional native entry dropped to UID/GID 311 but cleared all supplementary
groups. That differs materially from the stock launcher's configured identity.
Read-only inspection of the stock process showed that it has, among others,
groups **3010** and **3013**. Relevant device permissions were:

| Device | Owner/group | Mode | Needed for this frontend |
| --- | --- | --- | --- |
| `/dev/fusion0` | root:3010 | 0660 | Fusion connection |
| `/dev/fb0` | root:3013 | 0660 | framebuffer initialization |
| `/dev/mali0` | root:3016 | 0660 | not added; not required by these tests |

The stock process also has effective capability mask `0x00a05000` (bits 12, 14,
21, 23). The replacement **does not copy those capabilities or the complete stock
group list**. It retains only groups 3010/3013, checks the device type, root owner,
expected group and group read/write permissions, then drops to UID/GID 311.
`capget` must confirm **zero effective capabilities** before native startup.
The original root renderer's loader gate remains unchanged.

### Isolation experiments, with stock GUI left running

A new `--replacement-graphics-check` mode performs the same native bootstrap and
forced-slave DirectFB connection/release, but no registration, focus request,
window creation or input-buffer attachment. This separates native-user setup
from any consequence of stopping the GUI.

| Private evidence | Supplementary groups | Observed result |
| --- | --- | --- |
| `check-20261113T114304Z.json` | none | `DirectFBCreate`: DFB_INIT |
| `check-20261113T114511Z.json` | 3010 | progressed to DFB_BUG |
| `check-20261113T114902Z.json` | 3010, diagnostic tracer | `/dev/fusion0` and `/tmp/fusion.0` opened; `/dev/fb0` failed with EACCES |
| `check-20261113T114926Z.json` | 3010, 3013, diagnostic tracer | create/release both 0 |
| `check-20261113T115332Z.json` | 3010, 3013, **no tracer** | create/release both 0 |

All these controllers verified unchanged identities for the four stock service
processes and removal of their temporary stages. Thus the failure was reproducible
without killing `hisenseUI`; a missing graphics master was not the explanation
for this initialization failure.

The matching vendor enum values are `DFB_INIT = 422552490` and
`DFB_BUG = 422552491`. A private ARM interposer recorded failed syscalls and
relevant device opens, not payload contents. It is **not** part of the frontend
or takeover payload. Nonfatal observations in the successful traced connection
included EACCES on `/proc/utopia_mdb/agent`, ENODEV on `/dev/fb2`, and errno 109 for
ioctl request 1074004742. Do not grant additional privileges merely to eliminate
those observations: create and release succeeded without doing so.

Graphics entry points are now resolved through the explicitly opened
`/mslib/libdirectfb-1.4.so.0.2.0` handle, with `dladdr` provider receipts, rather
than through an unqualified global symbol lookup. All four observed providers
matched that library. This improves provenance; it did **not** by itself fix the
initialization error.

## GUI-absent takeover results

Private evidence directory:
`firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/`.

| Trial | Result |
| --- | --- |
| `takeover-20261113T115406Z` | first frame; two owned key events; one redraw; native exit 0; stock restored without reboot |
| `takeover-20261113T120529Z` | same result with final device checks and explicit zero-effective-capability check |

Final binary: **43,576 bytes**, SHA-256
`e366e0c751071fc371be1bdbe20f2f929d3f744dd19316666626d13749810c2e`.

Both trials verified this sequence:

1. Temporary launch-script bind mount installed; original GUI owner stopped.
2. No competing original GUI process during the replacement session.
3. Native `launcher` registration and focus-request returns both **0**.
4. `DirectFBCreate` returns **0**; renderer enters and emits a first-frame receipt.
5. The known MStar IR input device receives a synthetic Right press/release.
   The native global-input path records two owned events and exactly one redraw.
   The during-trial HAL screenshot shows the native six-tile UI, with the middle
   top tile selected rather than the initial left tile.
6. Owned window resources released; renderer and unregister return **0**;
   native child exits **0**.
7. Original launch script restored; one stock GUI restarted through its normal
   `secure_exec` path; temporary stage removed.
8. Boot ID and `systemserver`, `tvmain`, `/basic/app_man` process identities
   remain unchanged.

The successful trials did not include the diagnostic interposer. First-frame
receipts are supported by actual HAL screenshots, not inferred from app state or
Home visibility.

## Input and ownership boundaries

The firmware-specific launcher focus exception from finding 75 remains in place:
a successful request admits rendering without inventing an `onGetFocus` callback.
This does not claim exclusive system focus or generalize to arbitrary apps.

DirectFB global key events are the prototype's navigation source. Window-local
key events are ignored in this mode to avoid duplication. APM key callbacks were
also observed, but are logged as unsupported rather than used as a second input
source. Physical IR, RemoteNow, Home/app return, volume, mute, power and standby
are **not** accepted by this synthetic Right test.

## Same-boot restoration

The supervisor did not automatically recreate the GUI after the earlier trial's
unmount. The controller now allows a bounded wait followed by one hash-checked,
zero-owner stock launch through:

```
/usr/local/bin/secure_exec hisenseUI /opt/hisenseUI/startgui.sh
```

A root-owned exclusive restart claim prevents the controller and independent
watchdog from both submitting that explicit launch. Existing claims are not
stolen, unowned mounts are not removed, and failed restoration is reported rather
than escalated into reboot/power reset. The successful trials exercised this
explicit stock launch and verified exactly one stock GUI afterward.

A process appearing is earlier than its first visible browser frame. The first
immediate recovery screenshot was black; a later capture showed stock Home fully
populated. The runner now delays its recovery screenshot, but a process check
alone must still not be described as visual acceptance. The first trial's settled
capture is `takeover-20261113T115406Z-recovered-settled.jpg`; the final trial also
has during/recovered HAL captures. Its later
`takeover-20261113T120529Z-recovered-settled.jpg` shows the stock screensaver after
idle, confirming the restored GUI continued rendering. These are temporary
test-cleanup checks, not stock-Home dependencies in the replacement's normal
app-return design.

## Verification and limits

- ARM build uses the real vendor headers and `-Wall -Wextra -Werror`.
- 16 native host tests cover renderer faults/lifecycle, focus admission,
  phase-tagged deadlines and the least-privilege device-group checks.
- Six private cleanup tests cover owned-PID signaling, PID reuse, foreign mounts,
  explicit stock launch, refusal to steal restart claims and no-reset failure.
- 84 launcher JavaScript tests passed; repository checks and diff whitespace passed.
- Active LSP probes reported no findings for the changed native entry and its tests.
- Final bootstrap-only and invalid-argument probes preserved all four stock
  process identities and removed their stages.
- Both live takeover trials completed without a reboot or wake command.

The entry remains a short-session experiment with explicit controller ownership
and heartbeat checks. It is not installed at boot, is not a complete persistent
lifecycle implementation, and its app tiles still show **APP LAUNCH NOT CONNECTED**.
Native admission-aware launch/return, playback, physical input and system controls
remain separate work. Do not describe the entire launcher product as finished.
