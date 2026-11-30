# Source reason 9 selects the normal start-app task path

Bounded static tracing of the saved `systemserver` identified the source request
fields and task selector. Binary SHA256 remains
`605e93f1c83a1155c10528789f0586989b8162f25a8317a276bbd47965b1323b`.
The report and disassembly are in `/tmp/apm-reason9-trace-TFZMCw/`.

`ApmObserverSourceSwitch::notifyStringVector` copies argument zero to
`RequestMessage::SessionId` (`0x0019c9dc`). Reason 9's branch at `0x0019d1e8`
sets both AppId and ExtinSource from argument two and AppType to `source`.
Ordinary handling queues this request, and MessageParser dispatches reason 9
to `addSourceChangeTask` (`0x001d6b88`). This preserves a control-plane session
string; it is not hardware timestamp evidence.

Crucially, the fourth argument in `[timestamp, 9, input, 1]` is StopAppFlag.
Comparison with string `0` at `0x0019d888` branches to the true assignment at
`0x0019dbe0–0x0019dbf0` for SDK value `1`. Parent checked those instructions and
the task selector: `getStopAppFlag` at `0x001d6688`, followed by the true branch
calling `addStartAppTask` at `0x001d66a0`. Ordinary non-multiview/non-recent
routing reaches `addNormalStartAppTask` (`0x001d5ed8`) through `0x001d6574`.

The false-flag branch's direct `requestResource` task must not be substituted
for this path. Changing the argument to zero merely to avoid the normal task
sequence would change the recipe and skip unqualified policy/lifecycle behavior.

The worker separately identified PhysicalSource::requestResource forwarding
session and input to ApmResourceManager, but the normal-start expansion and
concrete virtual dispatch connecting that endpoint were not yet proved. This
finding does not close resource arbitration, backchannel causation, hardware
settlement or source return. Source authority remains disabled. No TV access,
vendor execution, credential inspection or production code change occurred.
