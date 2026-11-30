# Source admission checkpoint: return-barrier review findings

The source admission implementation was developed in
`/tmp/alvidaa-source-shared-root-s1j7b9b5`, against the imported finding120
transport baseline, then reviewed and imported. No source authority or UI wiring
has been enabled.

Independent review found two lifecycle defects despite passing host tests:

1. Receipt validation committed model completion before the supervisor checked
   the post-read deadline and shared-session acceptance. A read exceeding the
   deadline, or a return sequence rejected by the shared session, left the
   session blocked but allowed the model to prepare another generation without
   recovery. Validation and commitment were separated; completion is private
   to the supervisor and occurs only after both checks succeed. Both reproduced
   failures now retain recovery and refuse a new generation.
2. A synchronous return matcher could re-enter the supervisor, complete through
   the inner call, and then let the stale outer call block the completed session.
   Marking the successful operation uncertain would not fix this. The follow-up
   adds an exception-safe owner-thread guard before callback-capable operations,
   coalesces nested return calls, and protects the model's validation candidate
   through synchronous session emissions. Dedicated matcher, clock/read/emission,
   direct-model and exception-reset regressions were added.

Parent validation of the final isolated snapshot passed all 64 native tests with
settings assets supplied and no skips. The worker reported 33 source tests both
normally and under ASan/UBSan, including 19 Model/Supervisor groups. Focused
independent verification closed both findings and repeated the exact failure
harnesses successfully.

Thirteen changed baseline files were imported after canonical and reviewed
snapshot hashes were rechecked; original files and patches remain backed up.
All 64 canonical native tests then passed with assets supplied and no skips.
Configured ARM candidate006 built successfully: 2,395,936 bytes, SHA256
`14a6d81ec1381223ecd4e31b7f439e7a0c9be8aef29710d28abb48416ccd7f3d`.
The dormant transport, Model and explicit `Supervisor<NativeSession>` template
were also compiled separately for ARM with strict warnings. No deployment occurred.

Target source acceptance, resource proof, physical return envelopes,
cleanup/return receipts and production integration remain unqualified. Host
results and ARM compilation do not prove hardware settlement. The next work is
read-only mapping of those contracts in saved firmware, not source UI enablement.
