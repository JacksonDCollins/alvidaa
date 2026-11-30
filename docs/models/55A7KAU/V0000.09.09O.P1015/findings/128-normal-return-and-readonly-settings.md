# Normal app-return focus and unqualified scalar-write bypass

The implementation audit found two concrete issues outside the source-contract
investigation. Both now have executable regressions and canonical fixes.

## Ordinary app handoff lost selection

Shell::suspend reset the selected index outside special Plex-trial mode. The
qualified trial therefore did not demonstrate ordinary focus restoration.
Suspension now retains the ordinary view's index, allowing the existing stable-ID
catalog reconciliation to preserve the selected app. TV-settings suspension still
resets its index after the controller's cleanup check; held keys and raster
resources are still released.

Two new host scenarios failed before the fix at the nonzero-index selection
assertion. They now cover denied launch, suspension from the actual action hook,
recent-order enabled/disabled, catalog reorder, selected-app removal, empty
catalog, repeated return and Home/Back navigation. This is host evidence, not a
new physical-remote or target round-trip qualification.

## Legacy scalar writes bypassed the disabled adapter

The no-adapter UI could still call AdjustSetting, and production native_action
forwarded it to NativeModelService::adjust_setting. Its immediate send status
cannot establish application/restoration. The shell now displays legacy scalar
values as read-only and rejects adjustment gestures. Production native_action
has no legacy scalar-write dispatch. The unused legacy TV-row branch was removed.
Qualified adapter behavior, ownership retention and cancellation remain intact;
no qualification flag was enabled.

The smoke regression first reproduced an unqualified volume mutation. It now
asserts that Left/Right/Select dispatch zero mutations and leave the value intact.
A production wiring regression prevents restoration of the legacy bypass.

## Validation and deployment status

- Complete native host suite: **67 tests passed**, with real raster assets and
  no reported skips; includes existing 92 lifecycle failure injections.
- ARM candidate007 built: 2,391,460 bytes, SHA256
  `93737c7938e847e940e4c42423e4fffee2e1f54291dbbcf41b099d5819ba4929`.
- Candidate directory: `native-return-readonly-candidate-007` under the existing
  replacement-trial-001 build area. **Not deployed.**
- Logs: `/tmp/native-return-red.log`, `/tmp/native-readonly-red.log`,
  `/tmp/native-return-readonly-green.log`, `/tmp/native-return-readonly-arm.log`.

These changes do not finish sources, device settings or PIN authority. No TV,
credential, reboot or startup changes occurred. Unrelated Python diagnostics
remain separate task149 work, not a workspace-clean claim.
