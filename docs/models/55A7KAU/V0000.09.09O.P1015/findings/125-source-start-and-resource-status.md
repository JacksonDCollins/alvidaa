# Source normal-start dispatch and resource-status limitations

Independent static review accepted the central dispatch evidence from finding124's
continuation. It compared 8,023 instruction/data words across fifteen supplied
disassemblies against saved systemserver ELF bytes; all matched. Binary SHA256:
`605e93f1c83a1155c10528789f0586989b8162f25a8317a276bbd47965b1323b`.

On the normal-start route, **if final target-task construction is reached**, its
action is `start`. Task execution dispatches through executor vtable slot +0x64.
All three HDMI address-points bind that slot to PhysicalSource::startApp
(`0x00263bb8`), not PhysicalSource::requestResource (`0x00262fb4`, slot +0x74).
Executor and request shared-pointer identity survives construction/execution;
this does not make mutable request contents immutable. AppId-keyed cache reuse,
checkStartMessage, coexistence/exclusive tasks, security gates and same-source
short circuits remain relevant. Constructed tasks are not proved runtime actions.

PhysicalSource::startApp calls ApmResourceManager::requestResource at
`0x00263e48` with `(SessionId, ExtinSource, physicalPath, "", ActionType, true)`.
The ActionType value is read from the request; it is not the separate path's
constant -1. The resource manager constructs this action vector:

`["sourceSwitchForApp", session, input/appId, physicalPath, fourthString, decimal(ActionType)]`

It dispatches `kilby.sl2.action.apm.source.switch` at `0x002f836c–0x002f8388`.
The tvmain consumer must therefore be followed through `sourceSwitchForApp`,
not assumed to use the previously examined `sourceSwitchForExtinSource` branch.
The existing saved consumer disassembly shows the former calling
`createPathForApp` at `0x012633e4` (callee `0x012572e4`).

## Return values and bookkeeping are not grants

The nonwaiting resource-manager return preserves immediate dispatch status. The
waiting path replaces that status with `waitResourceSignal`'s condition-wait
result (`0x002f83a4–0x002f83a8`). No session/path success predicate is checked
there after waking. Signal provenance and hardware completion remain unqualified.
Parent inspected this status overwrite and the subsequent bookkeeping path.

The function updates its resource map with mask 15 (`0x002f83e4–0x002f83e8`),
including paths reached after wait failure or nonwaiting dispatch failure.
Neither that map nor a successful wait nor the finished-request log establishes
exclusive resource ownership or hardware settlement. The fourth string's
meaning and ActionType enum meanings remain unresolved.

Reports: `/tmp/apm-sdk-true-trace-wqbuYC/report.md` (dispatch), independent reviewer
`03ea006f-2368-4b8a-bf98-7c9c26a7eb99`, and
`/tmp/apm-request-resource-vFo4vz/report.md` (request boundary). Analysis was
read-only against saved artifacts. No TV access, vendor execution, credentials,
source enablement or production-code changes occurred. Safe source return and
full replacement remain incomplete.
