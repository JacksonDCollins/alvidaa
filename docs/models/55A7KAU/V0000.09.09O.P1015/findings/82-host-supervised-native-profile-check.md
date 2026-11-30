# Host-supervised native profile check

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Memory reserve preserved

A shell-only reading found 200284 KiB available. Starting a resident Phoenix/Node
supervisor consumes additional TV memory. A new private host-side runner avoids
that overhead; it does not reduce the existing **196608 KiB** minimum. The shell
checks that minimum before creating its stage and again immediately before the
native probe. No app launch, stock-process signal, reset or configuration change
is used to recover memory.

The host verifies the existing native library pins, executable hash and exact
Plex configuration hash. The temporary executable is root-owned and read-only.
The existing native 15-second startup alarm remains, and the installed BusyBox
`timeout -s KILL 20` bounds its own probe process independently. No guessed or
stock PID is signalled. The operation is only `--replacement-service-check`:
there is no launcher registration, focus request, graphics ownership or action
invocation. Standard output/error and fd3 receipts are collected separately.

## Hardware result

Private evidence: `shell-check-20261114T042609Z.json`.

- Native exit **0**; service-check completion result **0**.
- `profileProvided: true`: the pinned read-only fd7 profile reached the UID-311
  native code, without extra supplementary groups.
- `policy: true`: the implemented consent, parental, timeshift, network, hotel
  and optional-ZOD checks permitted this snapshot. This is **not** full admission
  parity with every stock interceptor.
- Current source remained `dmp`, session ID
  `1794626816102_NotUpdateLastSource`; app status remained `42` / `stopped`.
- All four stock process identities were unchanged.
- Candidate: 104408 bytes, SHA256
  `082611025bf1ee5831712c907b6db2fe5ffb13d149f0af603bd2e907096b108b`.

## Cleanup assertion and reconciliation

BusyBox `stat -c '%F'` identifies an empty regular file as **`regular empty file`**,
not `regular file`. The initial cleanup accepted only the latter label. It had
removed the verified executable but stopped before deleting the two zero-byte
output files. The original evidence retains this failed cleanup assertion.

A separate reconciliation verified the exact owned directory, its two remaining
entries, their root ownership, mode 0600 and zero sizes. It removed only those
files and the directory, then verified all four stock identities again.
`shell-check-20261114T042609Z.cleanup.json` records the stage absent and identities
unchanged. The runner now accepts both regular-file labels; it still rejects
symlinks and foreign ownership. The probe was not replayed to conceal the failure.

## Remaining boundary

This qualifies configuration transport and the implemented read-only policy
checks on hardware. It does **not** qualify source-switch invocation, action
result semantics, full admission, GUI-independent Plex activation, or an owned
Plex return. The broker remains default-deny and emits no return intent.
