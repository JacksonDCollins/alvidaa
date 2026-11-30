# Numeric observer: read-only initial-notification trial

After renewed authorization for reversible supervised tests, the known SSH endpoint
initially timed out. The operator explicitly requested Wake-on-LAN. One standard
magic packet was sent to the previously verified owned TV MAC. Pinned SSH then
returned; boot ID remained `543b59ed-f384-44d1-90cb-b1d397d5d9e3` and available
memory was 447,680 KiB. No reboot, settings change or application termination was
performed. The initial shell helper did not enumerate core identities, so it was
not treated as role proof.

## Guard and trial receipts

The existing guarded supervisor then checked the four core executable/PID/start
identities and pinned vendor libraries before staging:

- Invalid-argument guard: `query-trial-20261116T235837Z.json`; child exit 125,
  no bootstrap receipts, unchanged roles and exact temporary-stage removal.
- Numeric read-only trial: private receipt
  `server/keys/native-device-contracts/query-trial-20261116T235852Z.json`.
  Child exit 126, unchanged four-role baseline, stage removed, empty stdout/stderr.

The numeric receipt reported:

| Field | Value |
| --- | --- |
| Minimum / maximum | 0 / 100 |
| Initial / current volume | 74 / 74 |
| Notification count | 0 |
| Invalidation count | 0 |

The probe deliberately failed its positive-notification requirement. Its internal
observed-value slot remained at the initialized zero, which is **not** an observed
volume value. No numeric setter was called. No disconnect-quiet receipt was
produced because failure terminated the process before that stage.

## Interpretation and next investigation

A valid getter/range does not establish observer delivery. This trial does not
prove either a working numeric callback ABI or a broken one: initial notification
may depend on registration/scheduling conditions or backend change events. It also
does not qualify worker threading, setter completion or callback destruction.
Observer storage remained allocated until process exit.

The bounded static investigation found that registration does not replay an
already-populated cache. `getValue` only reads that cache; incoming numeric cache
or notification processing triggers the observer sweep. The sweep uses a
cross-DSO dynamic cast and virtual slot +0x0c with a 32-bit integer argument.
Thus initial silence is supported by the implementation, not evidence of an ABI
failure. Manually invoking a notification helper would not prove backend delivery
and was not done.

## Vendor RTTI discriminator and corrected evidence semantics

A revised read-only probe uses the vendor library's resolved source/destination
RTTI with the same dynamic-cast operation, without calling a callback or setter.
It separately reports compatibility and passive notification evidence. Quiet
initial subscriptions are now explicitly inconclusive rather than incorrectly
required to replay cached data. Three host evidence tests cover quiet subscriptions,
matching/mismatched observed values and incompatible RTTI; none grants write authority.

Probe identity: 29,284 bytes, SHA256
`2533be284b17f3856925a38f76a5b813247d62995c325ef970e97bc0e5f719c0`.
Invalid-argument guard `query-trial-20261117T001708Z.json` passed. Private trial
`query-trial-20261117T001712Z.json` exited0, confirmed vendor RTTI compatibility,
reported **no backend notification**, retained observer storage through process
exit, and completed model teardown. Core roles were unchanged and the stage was
removed. A quiet disconnect interval is still not a destruction guarantee.

Production qualification flags remain off. No stored PIN/password was read and
no numeric setter was called. A further static follow-up is examining setter
cache/acknowledgement semantics before designing any mutation/restore trial.
