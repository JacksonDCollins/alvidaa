# Scalar settings enabled at the stock-VIDAA bar

## Decision

The owner chose to match stock VIDAA: send the same model call, accept setter
status 0 plus a later getter returning the requested value, and confirm on the
TV that a fresh process reads the value and can restore it. The earlier demand
for hardware-settlement proof (findings 108–112) is dropped for the nine legacy
scalars only. Stock never has that proof either.

## Change (candidate011, sha256 41b46036…3181c6)

- `serializedWorkerReads` and `legacyScalarObservedWrites` are now true, and the
  settings adapter is installed in production.
- Left/Right on Volume, Mute, Balance, Headphone volume, Lip sync, Backlight,
  Brightness, Contrast, Sharpness writes ±1 immediately through
  Controller → adapter → `setValue`. Select still opens editor → review → confirm.
- Non-zero setter status, or no matching readback within 1.5 s, now settles as
  Failed. Setter exceptions and ownership loss stay uncertain.
- Every other row stays read-only or refused, including PIN, network,
  Bluetooth, tuning, input locks and sources.
- New `run-fmtv.py --settings-trial [--settings-expect N --settings-target N]`.

## TV evidence (volume, same boot)

| Trial | Read | Set | Readback |
| --- | --- | --- | --- |
| `fmtv-20261118T015443Z` | 13 | 14, status 0 | 14 |
| `fmtv-20261118T015613Z` | 60 (expected 14) | refused: expect-mismatch | — |
| `fmtv-20261118T015744Z` | 60 | 61, status 0 | 61 |
| `fmtv-20261118T015856Z` (fresh process) | 61 | 60, status 0 | 60 |

The last pair shows the value persisting across processes and being restored.
All four recovered stock on the same boot with lower services unchanged.

## Open

- Between the first and second runs (about 90 s) the volume went from 14 to 60
  by something outside the trial. Cause unknown: owner at the remote, or stock
  `hisenseUI` on restart. The TV was left at 60; it read 13 before the first run.
- Only volume was exercised on the TV. The other eight rows share the code path
  but are untested on hardware.
- The trial step is an injected test input, not a physical key press.
- Settings and navigation trials end with renderer exit code 126 after the
  forced-ownership-loss stop; only the Plex trial exits 0.
