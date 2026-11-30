# Native settings: offline contracts and qualification gaps

The initial candidate status below is historical. See the [phase-2 implementation
and current adapter contract](../../../../../backends/directfb-launcher/native-settings-phase2.md)
for the subsequent workflow implementations and reviewed ownership correction.

This finding records source inspection only, not a device observation or a claim
of full settings replacement. No TV/LAN connection or vendor binary/SDK execution
was performed. The source was read from the authorized offline-contracts archive.

## Evidence identity

| Offline input | SHA-256 |
| --- | --- |
| `sdk.js` | `7d4ffed168b771ef7c9705825e5c9ad9ae2278907a36b2d52e75ad80f8f348a7` |
| `hisenseUI.tar.gz` | `515a53ce08cf4d6d89e788813bb44e3d6c9f5208064be7162abf0bed0237db84` |
| `system-ui/apps/setting/js/5646.js` | `fa4f015613202f7b557ee23c0dfc2a3ea7f84866b0b15cc704343fbf20bbcb62` |
| `system-ui/apps/setting/js/9893.js` | `accb8b7c85c758933461934bd32ee631a9bce9e77a4ea6be17e4d0f84e0d1e7a` |
| `system-ui/apps/setting/js/4957.js` | `8941aa31b272cf12a63cfd75c510c911fe3e32542dcd649a7afa5eb0a5099706` |

The settings archive contains 258 JS modules. Those modules are evidence for
native implementations, not a runtime dependency of the native GUI.

## Established source contracts

- SDK `setNetworkType` uses networking enum 1 for Ethernet and 2 for wireless,
  sets ip-config 0 and invokes the corresponding wired/wireless action. Switching
  interface is therefore not a harmless local preference edit.
- SDK `setNetworkIpInfo` writes address, subnet mask, gateway and two DNS strings.
  Settings module `5646.js` establishes `setNetworkIpSetType(1)` for manual setup
  and `(0)` for automatic setup. The wrapper invokes the action matching the
  active interface. The native manual-IP recipe is limited to owned Ethernet.
- SDK `startConnectWifi` orders DHCP, SSID, security, passphrase, BSSID, EAP method,
  EAP authentication, identity and wireless action. Its security map labels 0 as
  open and 3/6 as WPA2. Native entry is limited to open/WPA2 personal; enterprise,
  WEP and WPA3 variants are not implied by the shared action key.
- SDK `startWifiSearch` sets access-points.search to 1; `stopSearchWifi` changes it
  from 1 to 0. This does **not** establish network-connection cancellation.
- SDK `pinRequestConfirm` invokes parental.lock.pin.request.confirm with a string
  PIN and optional second argument. The native UI only submits against an opaque
  active challenge; the optional argument's mapping and authoritative result
  still need qualification. It never reads saved PINs or compares one locally.
- SDK picture mode reads video.enum.picture.adjustment but invokes
  video.set.picture.adjustment with `[value-as-string, "1", "1"]` to change it.
- Modules `9893.js` and `4957.js` invoke `ManualStart(["1"])` after other wizard
  and resource work. That single call does not qualify regional tuner parameters,
  scan admission, timeshift/recording ownership, or cancellation/rollback.

## Consequences

Native categories, scalar editors, network/PIN forms and asynchronous operation
states are implemented. Tuning currently has only a prerequisite dialog with
execution disabled; automatic/manual tuning, channel editing, PIN changes,
Bluetooth and input-lock editing remain unqualified or missing. Menu language,
voice-guide and high-contrast vendor controls do not by themselves implement full
localization/accessibility in the native shell. This is not full firmware parity.

Every new operation needs a parent-supplied typed native adapter and independent
ownership/policy/resource checks. Success must be observed, not inferred from
submission. Unacknowledged cancellation must retain ownership and block further
changes, including after the UI is suspended/destroyed. Network recovery cannot
read saved credentials, use the only management connection blindly, or reboot.
OTA, reset and reboot remain prohibited.

For the first candidate's API, recipes, host tests, qualification stages and
remaining scope at that checkpoint, see [native settings integration](../../../../../backends/directfb-launcher/native-settings-integration.md).
