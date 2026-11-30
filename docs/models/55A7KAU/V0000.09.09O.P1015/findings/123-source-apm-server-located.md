# Missing native APM source policy located in saved systemserver

The offline handoff completed its report write and verification before its
report-only worker timed out. Parent recovered the completed report at
`/tmp/native-source-evidence/report.md`, SHA256
`318ead189608dbf2958d93a12e9fcd0cf8e19855b366e190f3a4444a1f08a771`.
It records six verified input hashes, fifteen existing disassembly/annotation
pairs and four symbol tables. The earlier truncated report is not the final
handoff.

The report left the native APM `sourceManager` implementation's filename unknown.
Parent then inspected the existing saved usr-local image using read-only debugfs
and extracted `/bin/systemserver`. It contains both the source-switch property
literal and native APM source/resource implementations:

- `ApplicationManager::ApmObserverSourceSwitch::notifyStringVector`:
  `0x0019c7c0`, size `0x1ab4`.
- `ApplicationManager::handleSourceSwitchMessage()`:
  `0x00181688`, size `0x410`; the void-pointer overload starts at `0x00181a98`.
- `PhysicalSource::requestResource`: `0x00262fb4`, size `0x528`.
- `ApmResourceManager::switchChannel` overloads:
  `0x002f871c` and `0x002f9038`.
- `ApmResourceManager::requestResource`: `0x002f7f40`.
- `ApmResourceManager::handleResourceReleased`: `0x002f4584`.

The extracted systemserver is 4,343,444 bytes, SHA256
`605e93f1c83a1155c10528789f0586989b8162f25a8317a276bbd47965b1323b`.
The adjacent listener and RPC libraries were also extracted; neither had the
searched source-policy symbols/strings. This locates the server implementation,
but does not yet prove the reason-9 branch, callback causation, hardware
settlement or a safe native return recipe.

Extraction receipts and symbol tables are under
`firmware/55a7kau-09.09o/native-offline-contracts/apm-extract-0semmlby/`.
The saved image SHA256 was verified before and after extraction as unchanged:
`0b815f70b4294515b7b5f78127fbfcacef840f83efd13445f4912acbb2768fd8`.
No TV access or vendor execution occurred. Source UI/authority remains disabled;
candidate006 remains undeployed. The no-op cleanup finding122 remains applicable.
