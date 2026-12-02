# Native settings: first-candidate integration record

**Historical phase-1 handoff.** The [phase-2 delta and current contract](native-settings-phase2.md)
supersedes the workflow coverage, network EAP default, PIN-change API and
suspend/close lifetime discussion below. Do not implement the obsolete void
suspend/close behavior or non-enterprise EAP method 0 from this first record.
The initial scalar/domain and secret-handling boundaries still apply.

## Status — not a complete VIDAA settings replacement

This change implements a C++ settings hierarchy and native FMTV2 dialogs, not a
browser, JS UI worker, generated JS scene, or new vendor transport. It is an
**offline-tested integration candidate**. It does not satisfy full firmware
settings parity. Presence of a screen or an SDK setter is not device qualification.

The nine categories are Picture, Sound, Network, Channels, Parental controls,
Inputs and HDMI-CEC, Accessibility, System/time/language, and Support.

| Surface | Implemented here | Still required |
| --- | --- | --- |
| Picture and sound | Fixed scalar contracts, numeric/qualified-choice editors, review, asynchronous result; picture-mode action recipe | Per-device supported domains, input/HDR dependencies, availability and native model adapter |
| Network | Scan confirmation, AP list, open/WPA2-personal setup, masked ASCII password keyboard, Ethernet DHCP, manual IPv4 form/validation/review, wireless-interface selection | Interface identity, status observers, transactional admission, safe cancellation/rollback and device qualification |
| Parental | Active-challenge PIN dialog, digit keys/native keypad, masked review, vendor confirmation recipe | Challenge shape/token mapping, vendor verdict and lockout handling, policy adapter; PIN change is disabled |
| Channels | Native prerequisite/status dialog explaining regional tuner, frequency and resource requirements | **No functional automatic/manual tuning wizard or channel editor yet**; all tuning execution is disabled |
| Inputs/CEC | Fixed CEC controls with qualified-choice editor | Per-input policy and capabilities; input-lock editor is disabled; existing launcher input switching/naming remains separate |
| Accessibility | Subtitle, preferred subtitle language, audio description, high-contrast and voice-guide setting contracts | Per-device qualification; native UI localization, full high-contrast rendering and complete accessible interaction are not implemented by setting vendor values |
| System | Language, date/time format, timezone/sync and automatic-sleep contracts | Verified choices and dependencies; manual clock/date editing and broader regional/system features are not implemented |
| Support | Adapter-supplied non-secret information; explicit prohibited update/reset entries | No OTA, reset or reboot execution, regardless of adapter answers |

There are 57 fixed contract IDs, including 40 scalar contracts. Bluetooth,
channel editing, input locks, PIN change, automatic tuning and manual tuning
remain compiled `Unqualified`; returning `qualified=true` cannot enable them.
WEP, enterprise/EAP, WPA/WPA3, WPS, IPv6 configuration and 64-character hex PSKs
are not supported by the wireless workflow. Its password editor accepts printable
ASCII; the adapter must validate the chosen AP/security variant. Scanned SSIDs
are retained as data; manually entering non-ASCII SSIDs is not implemented.

## Parent integration points

New headers are header-only; existing shell compilation picks them up:

- `native_settings_contracts.hpp`: IDs, descriptors, typed snapshots/requests,
  recipe construction and validation helpers.
- `native_settings_controller.hpp`: native navigation/editor/confirmation and
  asynchronous operation state; never serialized to preferences/checkpoints.
- `alvidaa::Shell::settingsAdapter(native_settings::Adapter)` installs callbacks.
- `alvidaa_ui_set_native_settings_adapter(alvidaa_ui*, native_settings::Adapter)`
  exposes the same entry through `alvidaa/c_api.h` **to C++ callers**, outside the
  C linkage block. This is not a C ABI for the C++ request structures.

The adapter is copied; its `context` must outlive the UI and every accepted
operation. Replacement returns false while a request remains unsettled. With no
new adapter, the existing nine-control reader remains available under
Sound/Picture, but controls are explicitly read-only. The shell and production
`native_action` no longer dispatch legacy `AdjustSetting` mutations: send status
cannot establish application or restoration. An installed adapter never falls
back to legacy writers after rejection. Production adapter installation remains
qualification-gated; host integration is not device qualification.

### Required callback semantics

All callbacks run on the UI thread and must be bounded/nonblocking. Queue work or
read cached native state; never wait here for Wi-Fi, tuning, PIN interaction, RPC
completion, or a network timeout. Callbacks must not throw across this boundary.

1. `read(context, Contract, Snapshot&)`: return non-secret, independently qualified
   state for that **compiled ID**, never an arbitrary writable vendor key.
   `available`, `qualified`, nonzero `revision`, and `expires` in the shell's
   monotonic-millisecond clock are required for writes. A usable lease expires in
   the next 30 seconds or less. Change `revision` when domains, policy, challenge,
   interface identity or dependencies change. `display` is bounded non-secret UI
   text. Additional enum controls require explicit qualified `choices` (at most
   256, bounded labels); numeric min/max metadata alone does not establish their
   semantics. Unlabelled sliders are limited to the original nine bounded
   controls, digital-audio delay 0..25, and voice-guide volume 0..100.
2. `submit(context, const Request&)`: recheck ownership, physical-user session,
   consent, hotel/parental policy, recording/timeshift/resource ownership,
   interface identity, current revision/domain and challenge. Use
   `validateRequest(request, freshSnapshot, currentMonotonicMs)` **and**
   `recipe(request, steps)` before execution. Neither helper is authorization.
   Admit the complete recipe plus rollback before its first side effect. Return
   false only if no work/side effect was accepted. If partial work started, return
   true and retain responsibility for settling it, even if it will fail.
3. `poll(context, generation, sequence, Completion&)`: return at most one cached
   event. Echo both tokens; mismatches are discarded. `Pending` may include
   progress 0..100. Terminal results require `settled=true`: confirmed outcome,
   resource release and any necessary rollback, with no later side effects.
   `Succeeded` requires observed device result/readback, not RPC submission.
   A terminal event without settlement quarantines the operation and blocks new
   writes. Scan success supplies at most 128 AP records from aligned SSID,
   encryption, signal and BSSID vectors. Never return passphrases or PINs.
4. `cancel(context, generation, sequence)`: true means cancellation and cleanup
   have already been acknowledged, not merely requested. Otherwise return false;
   the UI remains blocked and will accept a later correlated settled completion.
   Cancellation must be idempotent for repeated calls with the same tokens.
   At 120 seconds the UI attempts cancellation once; Back can retry it. Home and
   suspend also attempt cancellation and wipe entered secrets. There is no reboot
   fallback. Parent-owned operation tracking must continue during UI suspension
   and after UI destruction: a destructor's cancellation attempt is not proof of
   cleanup. Do not destroy the adapter/service or release resources until its
   own outstanding-operation ledger is settled.

The UI does not cache a local parental-unlocked flag. Every protected mutation
still needs a fresh vendor/policy decision. The parent must apply these checks to
legacy settings too, not just new callbacks.

### Recipe details and secrets

`StepType::Integer` uses `integer`; `String` uses its one string argument;
`Action` uses its argument vector in order. The only vendor keys emitted are
compiled into the descriptors/recipe builder.

- Picture mode reads `kilby.sl2.i32.video.enum.picture.adjustment`, but writes via
  `kilby.sl2.action.video.set.picture.adjustment` with string arguments
  `[value, "1", "1"]`. Do not turn it into a scalar write to the read key.
- Wired DHCP and wireless-mode selection mirror `setNetworkType`: networking
  enum 1/2, ip-config 0, then the corresponding wired/wireless action. Selecting
  wireless mode can itself initiate connection with existing state; it therefore
  requires confirmation and the same network safety admission as connection.
- Manual IPv4 mirrors `setNetworkIpInfo` then `setNetworkIpSetType(1)`: five string
  writes, ip-config 1, wired action. Require the currently owned Ethernet
  interface. The form validates dotted decimal and a nonzero contiguous mask;
  subnet/address usability and platform restrictions remain adapter checks.
- Wi-Fi connection requires an already-owned wireless interface. Its nine steps
  mirror `startConnectWifi`: DHCP, SSID, security, passphrase, BSSID, EAP method 0,
  auth 0, empty identity, wireless action. Only security 0, 3 and 6 are admitted;
  WPA2 passphrase length is 8..63. No saved credential is read to populate a form.
- `SecretString` takes the borrowed `Request.secret` and `secretSize`; it is not
  in `Step.arguments`. Consume/copy into a private zeroed transport buffer before
  `submit` returns. The controller wipes its own buffers immediately afterward.
- **PIN argument correction from SDK and backend inspection:**
  `pinRequestConfirm` takes `["1", entered PIN]`, not `[entered PIN, challenge]`.
  `SecretAction.arguments` contains only the literal prefix `"1"`; the borrowed
  secret would be appended privately as argument 1. The native challenge token
  is never sent as a vendor argument. The stock UI compares secrets locally,
  but backend `0xd1d014` also independently compares the supplied PIN for parental
  requests (CAM delegates elsewhere). This is a stateful unlock operation;
  its public action completion is **not** an authentication verdict. Production
  transport still refuses PIN operations pending safe scope/verdict correlation.
  Host PIN UI tests use a synthetic oracle, not an empty firmware action reply.
- `scanCancellationRecipe` only describes `stopSearchWifi` when the independently
  verified owned scan state equals 1: write scan state 0. It does not describe
  connection cancellation, nor does the write itself prove scan termination.

Never read saved PINs/passphrases; never use SDK logging wrappers that print
credentials. Never put entered secrets into preferences, view checkpoints,
announcements, exception strings, trace payloads or request journals. Fixed-size
controller buffers are wiped; the adapter owns equivalent guarantees for every
transport copy. PIN/password screens announce their title rather than selected
secret characters. Checkpoint restoration returns to settings root (or the
existing unresolved request), never restores a secret or grants authority.

## Safe qualification sequence — parent only, not performed here

1. **Offline admission tests first.** Supply mocked native snapshots/events;
   exercise every recipe against missing/stale policy, hotel restrictions,
   parental denial, ownership loss, malformed enums, duplicate/stale replies,
   partial failures, cancellation refusal and adapter destruction. Reject all
   unqualified/prohibited IDs and unexpected SDK/model types.
2. **Scalar observation before mutation.** On an owned device, establish key
   types, supported labeled values, input-dependent availability and observer
   behavior. With owner consent, test one reversible value change and readback,
   then restore the known prior non-secret value. Do not enable an entire category
   from a successful single control.
3. **Network read-only first.** Establish networking/interface/link states and
   vector alignment. For scan, qualify owned start/stop and observed settlement.
   For DHCP/static/connect, establish terminal status/error interpretation and
   rollback before enabling the workflow. Do not modify the sole management
   interface; keep a separately verified recovery path. A Wi-Fi rollback must not
   read stored passwords: require a qualified preserved-profile restore mechanism
   or an explicitly owner-supplied recovery configuration. Neither is established
   here. If cancellation/rollback cannot be guaranteed, keep `qualified=false`.
4. **Parental challenge first.** Establish request-vector shape, opaque-token
   mapping, PIN length, expiration, retry/lockout behavior and authoritative
   acceptance/rejection events without reading a saved PIN. One owner-entered
   challenge may then be tested with explicit consent. A submitted action is not
   an unlock. PIN-change lifecycle remains unimplemented and disabled.
5. **Tuning is a separate missing implementation.** Before adding execution,
   establish per-region source enums and units, wizard argument ordering, hotel
   and parental gates, recording/timeshift ownership, scan progress and exact
   stop/finish/rollback behavior. Offline `ManualStart(["1"])` evidence is not a
   complete tuning contract. Do not stop recording/timeshift, invoke Finish as an
   assumed Cancel, or reset/reboot to recover. Implement real parameter/channel
   editing screens and tests only after those decisions are approved.

No device, LAN, vendor executable, startup hook or private deployment script was
used for this implementation. OTA, reset/reboot and read-only partition writes
remain prohibited even after future qualification. Teardown is removal of these
UI/adapter changes and settling any parent-owned requests; no installed hook or
TV artifact was created by this lane.

## Host validation and delivery

From the snapshot root:

```sh
python3 backends/directfb-launcher/test_native_settings.py
ALVIDAA_SETTINGS_TEST_ASSETS=/tmp/alvidaa-native-assets \
  python3 backends/directfb-launcher/test_native_settings_workflows.py
```

The workflow suite compiles/runs the controller contracts, native raster settings
smoke and existing home smoke. It links the C++ C-API adapter entry point using the
host DirectFB shim. It exercises confirmation, correlation, cancellation
quarantine, masked entry, secret-free checkpoints/status/announcements, legacy
controls, prohibited operations and stale-pointer rejection. All test output
binaries/state directories are unique temporary directories under this tree.
The asset directory is read-only input, not generated by the tests.

Deliver the source/tests and this documentation, not `compile_commands.json`,
`.settings-validation/`, `.pi-lens-probe-home/`, `.ruff_cache/`, `__pycache__/`,
other diagnostic artifacts or temporary build directories. The isolated snapshot
has no Git index; no files were staged or committed. Independent review remains
required, particularly of the parent adapter before any device mutation.
