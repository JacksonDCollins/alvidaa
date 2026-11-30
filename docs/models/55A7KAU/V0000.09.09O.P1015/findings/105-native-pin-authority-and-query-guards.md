# Native PIN authority and read-only query guards

## Scope

Offline follow-up to [settings integration](104-native-settings-integration.md).
The operator chose further backend research and keeping the TV unchanged.
No PIN/password values were read, no authentication attempt was made, and no
applications were closed to make room for a probe.

## PIN verification: distinguish comparison from an authentication receipt

The SDK/stock dialog uses local stored-PIN comparison before calling
`kilby.sl2.action.parental.lock.pin.request.confirm`. The action arguments are
`["1", entered PIN]`, not `[entered PIN, challenge]`. SDK inspection alone did
not establish whether the backend independently verifies that input.

Read-only extraction from the saved `usr-local-dmdm-6.img` recovered `/bin/tvmain`:

- Binary: 47,790,932 bytes; SHA256
  `c96ad771d8127ef17caaf52d05a3c96e3775201a140119b99b7fc0d3af4a0668`.
- Source image SHA256, unchanged after extraction:
  `0b815f70b4294515b7b5f78127fbfcacef840f83efd13445f4912acbb2768fd8`.
- Extraction used read-only debugfs, not mounting or writing TV partitions.

Static backend analysis demonstrates independent parental PIN comparison:

- `ModelComponentParentalLock::onActionPinRequestConfirm`:
  `0x00d1d014–0x00d1e09c`.
- Constructor registration at `0xd20f1c–0xd20f48` and
  `0xd2172c–0xd21744` connects that handler to the public action.
- Argument 0 selects the entered-PIN path with value 1; argument 1 supplies the
  entered string. No caller challenge identifier is decoded.
- Comparisons at `0xd1daac` and `0xd1daf8`, with separate length checks, compare
  against cached parental/fallback PIN properties. No actual PIN literals were
  retrieved or reported.
- Success writes `parental.control.have.unlocked` at `0xd1dd4c–0xd1dd80`.
- Request kind 2 delegates to CAM; it is not ordinary parental verification.
- `Action::postResult` at `0xd1d300` reports action completion, not the comparison
  verdict. Success and failure paths both reach completion.

Thus **backend comparison exists, but a safe correlated settings-authentication
contract is not yet established**. The operation changes unlock state; a cached
unlocked flag or empty successful action response must not create a PIN-change
grant. The focused follow-up below traced check-PIN-without-lock and internal
result reachability. Unknown request-vector fields remain excluded from runtime
collection/logging.

The native recipe now records literal prefix `"1"`; the entered secret remains
outside `Step.arguments` and would be appended privately as argument 1. The
opaque native challenge is not a wire argument. Production adapter/transport
continues to refuse PIN execution. Controller tests use a synthetic oracle;
they do not qualify backend authentication or persistent PIN changes.

## Completed check-without-lock follow-up

`ParentalLockControl::handleCheckPinRequest` (`0xa50f24–0xa511f8`) queues an
opaque operation context and normally adds lock flag `0x80`. The backend creates
a kind-1 parental request in the corresponding `0xd15afc–0xd15b5c` branch.
Operation-correlated internal replies exist, but the recovered entry paths do not
provide an independent externally reachable settings-authentication contract:

- Public `parental.lock.pin.check` supplies no reply context and completes its
  action immediately; internal authentication results are not public action replies.
- MME/MHEG5 preserves a private operation context and returns a Boolean internally.
  The native interface direction is MME requesting a registered PIN provider, not
  a native settings client requesting verification. Registering another provider
  would supply verdicts rather than obtain authoritative verification, and is not
  a proposed workaround.
- HDR/PVR preserves a private context but accepted replies continue playback or
  archive operations. Those operations are not harmless authentication probes.

Crucially, `kilby.sl2.i32.parental.control.have.unlocked` is **not a verdict latch**.
Its setter registration (`0xd212d0–0xd21308`) targets
`onSetValueParentalCtrlPinUnlocked` (`0xd0c978–0xd0c9d8`), which writes a clipped
numeric value without comparing an entered PIN. Internal reset/system-state
paths can also set it to 1. A new nonzero PIN request resets it to 0. Therefore
neither a cached 1 nor an observed 0-to-1 transition proves authentication.
Outer transport access controls were not independently established.

Backend comparison remains proven; safe externally reachable settings grants
remain unestablished. This is a bounded negative result, not proof that no other
interface exists. No provider registration, PIN attempt, media operation or TV
change was performed. Production PIN execution remains disabled.

## Query supervision and memory refusal

A query attempt produced no remote completion receipt. Supervision now rejects
empty output even with remote exit status zero and preserves the remote error.
An independently reconciled stock state showed no leftover query stages.

Retry evidence `query-trial-20261116T121619Z.json` reports insufficient memory:
160,196 KiB available, below the unchanged 196,608 KiB floor. The guard refused
before staging or probe execution. The numeric-observer probe has **not run**.
The operator chose not to close the active browser or otherwise alter the TV.

The child identity guard also handles exit before `/proc` sampling: ENOENT means
no signal authority. Other sampling errors remain errors. Signals require both
matching start identity and executable; missing identity never authorizes a kill.

## Host validation

- Three query-guard tests pass: early exit, identity/executable-bound signaling,
  and the unchanged pre-staging memory floor.
- An empty-receipt regression confirms exit-zero/no-receipt is rejected and the
  error is retained in the receipt file.
- All three settings workflow tests pass, including raster with packaged assets.
- Both settings adapter tests pass, retaining production denial and final-boundary
  mutation admission/revocation coverage.

An intermediate attempt to remove the PIN recipe broke the synthetic UI tests;
it was not accepted as a completed change. Subsequent backend evidence justified
the corrected wire shape while retaining production denial, and all five settings
tests were rerun successfully. No controller admission checks were bypassed.

This is not full settings parity, target PIN qualification, numeric callback
qualification, or a completed native replacement. No deployment/startup changes
were made for this follow-up.
