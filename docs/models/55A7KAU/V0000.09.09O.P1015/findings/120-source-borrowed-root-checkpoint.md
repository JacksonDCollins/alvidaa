# Source transport: reviewed borrowed-root checkpoint

The finding115 transport checkpoint was independently reviewed and imported with
baseline hashes checked and original files backed up. Ten source/test/document
files changed. `native_replacement.cpp`, settings transport, source Model and
Supervisor were unchanged; native Input actions remain rejected.

The transport borrows NativeModelService's sole root and shared recursive call
gate. Owner revocation retires source attachments before root destruction;
borrowers may outlive the owner but cannot access its destroyed root. Escaped
source observer bundles are inert and retained until process exit, including
partial attachment failures. Disconnect and root destruction are **not** treated
as callback-quiescence barriers. Callback paths retain no adapter, owner, UI,
resource callable or session reference.

The independent reviewer also tested library retention without linking the fake
library as a DT_NEEDED dependency. NativeModelService's successful dlopen reference
remains outstanding after owner destruction; a separate RTLD_NOLOAD inspection
and late-callback test confirmed residency after dropping the inspection handle.
The ordinary fake-DSO tests alone would mask an unloading error through their
link dependency. The independent harness is now a permanent regression in
`native_source_library_lifetime_tests.cpp`, invoked by
`test_native_source_rpc.py`. Parent validation passed all 17 transport tests
normally and again with ASan/UBSan after importing the test-only delta.

## Parent validation

- All **47 canonical native Python-discovered tests passed**, with optional
  settings assets supplied and no skipped tests.
- Active LSP checks on five changed/related C++ files reported no errors. Initial
  import-order diagnostics disappeared after the companion header was present.
- Configured native ARM build passed: candidate
  `native-source-transport-candidate-005`, 2,395,936 bytes, SHA256
  `128d18ba645a33d16fd8cf089c9623dced6c923d3fa18fcd7de8315057d0f179`.
- Because the dormant source transport is not wired into the renderer, it was
  also compiled explicitly into an ARM smoke object with C++11 and strict
  warnings (88,972 bytes). The first smoke fixture failed on an unused included
  static model-check function; referencing that entry point in the fixture fixed
  the check without removing a production header or suppressing warnings.
- Worker and independent reviewer each reported 16 fake-DSO transport tests,
  the same 16 under ASan/UBSan, and seven existing synthetic source groups passing.

No candidate005 deployment or source switching occurred. Current TV evidence
remains the successful candidate004 Plex trial in finding119 followed by stock
recovery. ARM compilation establishes build compatibility, not runtime ABI or
hardware behavior.

## Still required

Final-boundary admission spanning policy/resource validation and invocation;
source-specific acceptance and resource evidence; physical Home/Back envelopes;
source cleanup and owned-return receipts; reviewed UI/supervisor integration.
Locked inputs remain denied without independent PIN authorization. Existing
app/settings observer lifetime is outside this source-bundle guarantee, and
retention is cumulative over process lifetime. Full replacement remains open.
