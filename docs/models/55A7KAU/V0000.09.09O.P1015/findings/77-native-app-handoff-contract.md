# Native app handoff contract — investigation in progress

Profile: 55A7KAU / V0000.09.09O.P1015. Recorded 2026-11-13.

The next milestone after [GUI-absent rendering/input](76-native-gui-absent-rendering-and-input.md)
is DirectFB → Plex → DirectFB without stock `hisenseUI` during the round trip.
This milestone is **not yet verified**. No persistent cutover or reboot-based
reset is permitted.

## Scope correction

The earlier successful Plex launch used RemoteNow's UI-service `launchapp` route
with stock GUI present. It did **not** prove an independent C++ launch route.
Do not reuse it as evidence that GUI-absent native launch already works.

The SDK's `appC.sendCMD` submits `kilby.sl2.action.source.switch` with timestamp,
reason and command JSON; UI start reason is 4, UI stop reason is 5. Its wrapper
also checks timeshift state. Direct use of lower-level `startApp` cannot simply
be presumed policy-equivalent. No bypass of admission, parental restrictions,
consent or native resource handling is acceptable.

## Recovered native action ABI

Matching private `libmodel-rpc-client.so` inspection establishes:

- `AccessActionImpl::invoke(unsigned&, const vector<Argument>&)` at 0x41989b28.
- Its argument-copy loop at 0x41989cd8 advances by **28 bytes**, copies two
  shorts, then the string data pointer/length.
- `libdtv_model_access.so` constructor at 0x53068 stores zero at offset 0,
  signed-byte argument position at offset 2, zero at offset 3, and a C++11
  string at offset 4. Position is **not a numeric/string type tag**.
- The shipped caller converts integer arguments to decimal text (0x528a4).
- `Observer` has two destructor slots followed by a no-argument void hook.
  The hook's meaning is not fully recovered; our probe treats it as invalidation,
  not as permission to continue.
- `ObserverString` adds a string callback at vtable offset 0x0c.
- `ObserverAction` adds result `(unsigned, const vector<Argument>&)` at 0x0c
  and error `(unsigned, int)` at 0x10. The request ID allows correlation rather
  than treating request submission as acceptance.
- The native library dynamically casts to these typed observer interfaces;
  matching inheritance/RTTI matters as well as slot offsets.

Private static-inspection binaries (never executed on the host):

- `libmodel-access.so`: 49,652 bytes,
  SHA256 `00b1f661432f2765ed7ba06585beada2e2bd36cc6177c5f2b867b6bd5317e43a`.
- `libdtv_model_access.so`: 804,272 bytes,
  SHA256 `bd6824a3d0e8a3532e268719087214f09b58213cb0bac923259c4d6c0758f62f`.

## Read-only checks so far

`--replacement-model-check` uses UID/GID 311, no supplementary graphics groups,
no effective capabilities, no app registration and no action invocation.

Private receipts `check-20261113T125927Z.json` and
`check-20261113T130159Z.json` establish:

- Source-switch action type is **5**.
- Player state, permanent-timeshift expansion and parental lock-switch mode
  expose integer models (type 1).
- Both existing source/app status string getters work.
- The initial string-observer test received **zero samples** within its bounded
  wait. It therefore failed acceptance with exit 126; this is not a verified
  observer implementation or proof of an app-return route.
- All four stock process identities remained unchanged; both private stages
  were removed. No reset, input injection, model write or launch was attempted.

Next, distinguish an intentionally absent initial notification from an observer
ABI/subscription problem, then verify correlated action results and real app-bound
lifecycle events. A polled Home-visible state is not an acceptable return signal.
