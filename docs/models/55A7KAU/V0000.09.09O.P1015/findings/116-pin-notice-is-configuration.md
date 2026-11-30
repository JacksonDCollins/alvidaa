# PIN UI notice is configuration, not authorization

A new bounded static audit examined only the previously unresolved
`kilby.sl2.i32.parental.lock.pin.ui.notice` candidate in saved `tvmain`, SHA256
`c96ad771d8127ef17caaf52d05a3c96e3775201a140119b99b7fc0d3af4a0668`.
No live PIN values, credentials, request-vector field4, or secret literals were
read or printed. No vendor execution, TV access, or code enablement occurred.

## Registration and public setter

The exact property literal is at `0x02544598`. The parental-lock constructor
creates its numeric member at +0x348 with limits0..1 and initial value1
(`0x00d206c0–0x00d206dc`). It registers
`onSetValueParentalLockUINotice` against that member at
`0x00d2176c–0x00d21780`.

The handler calls `storeNumIntegerValue` with persistence slot12 and the incoming
numeric event (`0x00d195a8–0x00d195c0`). The storage path clips the supplied value,
persists it, and updates the model's resulting value without checking a PIN or
challenge. This establishes an implemented setter; it does not independently
establish unrestricted transport access.

## Independent non-authentication writers

The same member is bound to `ValueItemInteger` in persistence-table slot12.
Tracing both the member and that alias recovered these writers:

- Construction initializes1.
- The registered numeric setter stores supplied clipped0/1.
- Startup loads the persisted configuration.
- `resetParentalLock` writes0 or1 according to another configuration discriminator.
- `updateCountryNetworkValues` can force0.

`sendParentalLockSettings` normalizes this cached value to a Boolean in outgoing
settings data (`0x00d18208–0x00d18220`). No authentication attempt, requester,
challenge, or positive verification result is attached.

## Decision

This candidate is **persisted UI-notice configuration, not an independent PIN
verdict**. Even a newly observed0→1 transition can originate without successful
PIN verification. Polling, resetting, writing, or watching it must not be used
to grant authorization.

Sixteen host static assertions covered the registration, persistence alias,
writers, and Boolean export. The audit is not an exhaustive proof against every
indirect alias, but the recovered non-authentication writers already disqualify
this property as a verifier. The canonical adapter probe plan was corrected.
Production PIN-dependent operations remain disabled; the full-replacement PIN
requirement is still unresolved.
