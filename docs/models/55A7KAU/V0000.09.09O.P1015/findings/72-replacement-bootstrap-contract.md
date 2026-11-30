# Replacement bootstrap: credential and native callback constraints

## Status

**Follow-up:** [finding 73](73-native-bootstrap-and-readonly-state.md) verifies
standalone native initialization and read-only app-state queries on the TV.
The bootstrap blocker below is historical; registration and replacement cutover
remain unfinished.

Native replacement implementation is **in progress, not installed**. The
original GUI binary, launch path, firmware configuration and native services
were not changed. This follow-up to the
[native manager inspection](71-native-app-manager-and-keepalive.md) records
constraints found while preparing the replacement entry point.

## The current renderer is not a drop-in GUI executable

A fresh read-only process-status snapshot showed:

| Process | Effective UID/GID |
| --- | --- |
| `hisenseUI` | 311 / 311 |
| `systemserver` | 301 / 301 |
| `tvmain` | 303 / 303 |
| `/basic/app_man` | 0 / 0 |

Our existing renderer's `loader_gate.c` requires effective UID 0, masked stop
signals, a matching guardian parent and valid authorization/report channels.
The firmware's ordinary GUI launch does not supply that root trial contract.
Simply mounting our current renderer over the GUI binary would not make a valid
replacement; it would reject startup before constructors with exit status 125.

Do not remove the root check or fabricate guardian channels to make such a swap
appear to work. The replacement needs a deliberately designed native-user entry
and supervision boundary. Any change to credentials, parentage or authorization
must be tested as its own contract rather than silently weakening the existing
research-trial gate.

A new host regression in `test_loader_gate.py` supplies valid parent identity,
masked signals and real IPC pipes while its host-only UID fixture reports 311.
The production preinit gate rejects it with status 125 and no shared-library
constructor trace. Production gate code was not weakened or changed.

## Callback layout recovered from real native clients

Static inspection of shipped Phoenix and `apmbond` clients found the same
24-slot ARM application callback prefix (4-byte pointers, excluding the two
Itanium vtable header words). Nine named callback slots were independently
cross-checked against exported implementations in both clients. Examples:

| Offset from callback vtable address point | Callback |
| --- | --- |
| 8 | `onRunning` |
| 12 | `onDestroy` |
| 20 | `onSuspend` |
| 28 | `onResume` |
| 52 | `onGetFocus` |
| 56 | `onLostFocus` |
| 68 | `onUIAppStatusNotify` |
| 72 | `notifyAppEventMessage` |
| 76 | `onKeyEvent(DFBInputEvent*)` |
| 80 | `getName()` — C++11 string return, named in Phoenix |

The remaining prefix includes destructor, standby, resource and client-status
callbacks. Some native functions share an address, so slot identity must not be
inferred solely from a single address-to-symbol lookup.

This recovers a useful **layout**, not the complete callable ABI. It does not
prove every return type, enum value, initialization requirement, ownership rule
or callback acknowledgement. No guessed interface was registered on the TV.

## Standalone framework startup remains a deployment blocker

Static tracing shows `AppManagerClient::getInstance()` and its constructor use
`frame::Process::getInstance()` and `getInterfaceReference(...)`. A shipped
standalone client's main path initializes CSP OS/thread state and enters a
Lostar component startup sequence. Merely finding or linking the manager's
exported methods is therefore not a verified standalone bootstrap.

Phoenix contains its own native application-manager integration and service
identity. It is not a generic registration helper to start a second time under
the same identity. No embedded Phoenix application-manager initialization was
invoked as a shortcut. Ordinary read-only Node/fs inspection is separate from
starting that embedded service path.

The next required implementation gate is a distinct, bounded native client
bootstrap followed by a harmless app-state query, before any registration,
launch/focus command, keepalive override or GUI removal. Preserve the original
GUI as an explicit rollback target; do not use it as the normal replacement's
hidden dependency.

## Evidence and validation

Private evidence remains in
`firmware/55a7kau-09.09o/directfb-launcher/independence-audit-002/`, including
`service-credentials.json`, callback extraction/checks, native binary hashes and
static bootstrap disassembly. Host-only ELF/disassembly dependencies were
installed in an isolated temporary environment, not on the TV or in the
application runtime.

- Static callback-prefix cross-check passed against both native clients.
- 14 native host tests passed, including the new UID-311 rejection regression.
- 84 standalone JavaScript regression tests passed.

These are preparation and safety checks, not evidence that replacement startup,
native registration, independent app launch or keepalive recovery works yet.
