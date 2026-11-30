# Source return: releasePathForResource is not cleanup

Offline analysis of saved `tvmain` (SHA256
`c96ad771d8127ef17caaf52d05a3c96e3775201a140119b99b7fc0d3af4a0668`)
identified a misleading source-return candidate. Parent inspection confirmed the
complete disassembly of `biz::ModelComponentSource::releasePathForResource` at
ELF virtual addresses `0x0125298c–0x01252ad0`.

After optional logging, the function checks only whether the source-name string
is empty. The nonempty path sets return value zero at `0x012529e4` and goes to
the stack-check/return epilogue. The empty-name path returns -1. Remaining calls
are logging, basename lookup and stack protection. There is no service call,
resource release, ownership transfer or path teardown. The resource argument is
used for logging, not a release operation.

Therefore this function's success cannot authorize native source return or
satisfy the source cleanup contract. It must not be used as a success-shaped
fallback. Lower-level release functions exist, but their reachability, ownership
and completion semantics are not established by this finding.

Evidence is retained in `/tmp/native-source-evidence/source-release.asm` and
`source-release.annotated.asm`. A broader offline investigation timed out during
its report write; its partial payload was recovered as `recovered-report.md`,
and the worker is completing the handoff from existing artifacts only. Additional
reported observations about early source publication and mutable session labels
remain part of that pending handoff, not new target-qualified contracts.

No TV access, source switch, vendor execution, credential inspection or source UI
enablement occurred. Candidate006 remains undeployed; full replacement remains
incomplete. Existing unrelated project diagnostics remain tracked under task149.
