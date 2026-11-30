# Native registration admission and callback ABI

## Scope

Follow-up to the [working native bootstrap](73-native-bootstrap-and-readonly-state.md).
This stage is static analysis and offline compilation/testing only. No app
registration, config override, lifecycle RPC, GUI shutdown or service restart
was attempted.

## Registration is not a harmless synchronous handshake

The shipped server path is:

1. `APMServiceLisenter::cmdRegisterApp` creates an application proxy.
2. `ApplicationManager::registerApp` queues an asynchronous message, type 3.
3. `ApplicationManager::asyncRegisterApp` performs admission and registration.

The listener returns zero after queuing the request. **That immediate return
must not be treated as accepted registration or permission to launch apps.**

The asynchronous handler calls `AppConfigManager::getApplicationInfo`. That
method does an exact lookup in the loaded configuration map and returns:

- `0`: entry found and its shared configuration handle returned;
- `-2`: name missing;
- `-1`: configuration map empty.

There is no fallback alias or lazy file reload in this lookup. A newly invented
identity therefore does not automatically acquire a valid application profile.
The missing-config branch follows a failure-notification path before the normal
registry insertion. It is not a successful isolated registration test.

The accepted-registration path can update the app registry, broadcast status,
and conditionally add the app to focus management. Registering a test under an
existing identity is therefore not an acceptable shortcut. In particular,
`launcher`, Phoenix and `apmbond` must not be borrowed while their owners run.

A direct-call scan of exported functions in this exact `systemserver` image
found calls to `parseAppConfig` and `parseServiceinfo` only in the configuration
manager constructor. This is **not proof that indirect reload routes do not
exist**, but no supported live reload path has been established. Bind-mounting a
new config file alone is not evidence that the running manager will consume it.

## Recovered application callback interface

[`native_app_interface.hpp`](../../../../../backends/directfb-launcher/native_app_interface.hpp)
records the application callback prefix recovered from the two shipped clients.
It is a firmware-specific interface declaration, not an adapter that registers
an application or acknowledges lifecycle operations.

Important constraints:

- The native prefix has 24 vtable slots, including two destructor slots.
- Running, destruction, suspend/resume, focus, resource, status and key
  callbacks occupy the recovered fixed positions.
- Native dispatchers capture scalar callback return values. They are not
  interchangeable with `void` callbacks or unconditionally successful no-ops.
- `getName()` returns a C++11 `std::string` by value, with the ARM hidden-return
  convention; the lifecycle string arguments are passed by value.
- Suspend/resume reasons are 32-bit enums. Their semantic values remain
  unspecified rather than guessed.
- The declaration uses the real DirectFB type name. Tests use a pointer-only
  fake header; they do not establish input-event field layout.
- Resource completion and manager acknowledgements still need their own
  verified implementation. A callback return alone is not proof that graphics
  resources were released or acquired.

The declaration is abstract: every callback must be implemented explicitly.
It contains no default success callbacks, registration calls or lifecycle
control calls. Boost ownership and the complete persistent-client shutdown
contract are not declared solved by this header.

## Offline checks

`test_native_app_interface.py` independently lists the expected callback order.
Its compiled C++ fixture checks all callback parameter/return signatures,
virtual destruction, enum and pointer argument forwarding, and the compiler's
vtable order. A wrong callback order is detected even if named virtual calls
would still compile.

The same fixture was cross-compiled for ARM with warnings as errors. All 24
slots, at four-byte spacing after the vtable header, matched the shipped Phoenix
callback prefix. The prior native-client comparison supplies the independent
`apmbond` cross-check for the common named slots.

Private evidence remains under
`firmware/55a7kau-09.09o/directfb-launcher/independence-audit-002/`:

- `registration-client.disasm.txt`, `registration-server.disasm.txt`,
  `registration-policy.disasm.txt`, `registration-config.disasm.txt`;
- `callback-dispatch.disasm.txt`, `interface-defaults.disasm.txt`;
- `config-direct-callers.json`;
- `interface-fixture/` and `interface-layout-acceptance.json`.

The next live-registration prerequisite is a verified, reversible configured
identity with no competing owner and understood focus/resource policy. An
unknown name, a borrowed name, a zero RPC submission return or a config file
that has not been loaded does not satisfy that prerequisite.
