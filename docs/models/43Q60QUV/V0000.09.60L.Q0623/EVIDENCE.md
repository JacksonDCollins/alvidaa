# 43Q60QUV V0000.09.60L.Q0623 — evidence ledger

Session: 2026-12-07, owner's unit, LAN-local. Labels follow
[DISCLOSURE.md](../../../DISCLOSURE.md#verification-labels): **verified** =
observed on this unit.

## Fingerprint (read-only browser page)

A page served by the owner's paired server was opened through the existing
MQTT bridge. It called only identity getters and posted the result back; it
made no file-bridge write.

| Getter | Result |
| --- | --- |
| `Hisense_GetModelName()` | `43Q60QUV` |
| `Hisense_GetFirmWareVersion()` | `V0000.09.60L.Q0623` |
| `Hisense_GetChipSetName()` | `MTK9603` |
| `Hisense_GetOSVersion()` | `U09.60` |
| `Hisense_GetCountryCode()` | `BRA` |
| `Hisense_GetRegion()` | `AM` |
| `Hisense_GetApiVersion()` | `3.0.1` |
| `Hisense_GetSerialType()` | `43Q6QU` |
| `Hisense_GetBrand()` | `Hisense` |
| `Hisense_GetPanelResolution()` | `3840*2160` |
| `navigator.userAgent` | `… Chrome/111.0.0.0 Odin/111.5563.5.1 … Model/VIDAA-MTK9603 VIDAA/9.0(Hisense;SmartTV;43Q60QUV;MTK9603/V0000.09.60L.Q0623;UHD;43Q6QU;)` |
| `navigator.hardwareConcurrency` | `4` |

The same page returned `Hisense_GetTimeZone()` = `-10800` (UTC−3) and
`navigator.language` = `pt-PT`. The serial number, device ID, and masked device
code are deliberately not reproduced.

## Platform files (root lane, read-only reads)

| File | Observed |
| --- | --- |
| `/proc/version` | `Linux version 5.15.189-g07d89f704b03-dirty … armv7l` |
| `/proc/device-tree/model` | `MediaTek MT5896` |
| `/proc/device-tree/compatible` | `mediatek,mt5896` |
| `/proc/cmdline` | `androidboot.vendor.cf.hardware=mt5873`, `androidboot.verifiedbootstate=green` |
| `/opt/pkgs/opkg.conf` | `arch mtk9603 2` |
| `/APPS/ModelInfo.ini` | `SocModel = MTK9603`, `SwVersion = V0000.09.60L.Q0623`, `FamilyName = hisense_mt5870_linuxDB` |
| `/APPS/ota_history.ini` | `UPG_TIME=2026-09-12-22:18:40 … TGT_VER=V0000.09.60L.Q0623` |

The DT and SDK strings disagree (`mt5896` / `mt5873` versus `MTK9603`). The
`opkg.conf` architecture is the value that the package path actually enforces.
No build date was found on disk; `build_date` stays `?`.

## Capability gates

| Claim | Evidence | Label |
| --- | --- | --- |
| string-path traversal is rejected | `HiUtils_createRequest("fileRead",{path:"../proc/uptime",…})` → `invalid path` | verified |
| array-path read escapes `/APPS` as uid 314 | `path:["../proc/uptime"]` returned the host uptime; process uid 314, group 616 | verified |
| browser write is gated | `fileWrite` on `websdk/Appinfo.json` → `client request permission check error, please check appconfig` | verified |
| the vendor service surface is reachable | `vowOS.service.syncExecute` answered `sdkVersion 1.5.0`; `basic/fetcher` wrote a marker as uid 314 | verified |
| superwatch socket is reachable by uid 314 | `/var/run/superwatch_socket` exists; the uid-314 caller is in group 616; a bogus install path was refused (`712:-1`) before the real install | verified |
| superwatch does not serve uid 0 | the removal step has to run as uid 314 (page or service); a uid-0 caller was refused | verified in this session |

## Root and persistence

```
$ ssh -p 2222 -i <owner-key> root@<tv>
$ busybox id
uid=0(root) gid=0(root) groups=0(root),0(root)

$ cat /APPS/.re_root/PROOF6
POSTINST_RAN
Uid:    0       0       0       0
Gid:    0       0       0       0
CapEff: 000001ffffffffff
fw=23
```

`/APPS/.re_sshd/boot.log` after software reboots:

```
2026-12-07T19:00:13.802Z resvc start pid=2381 uid=314
2026-12-07T19:00:39.098Z attempt 1 uninstall=[   90:0] install=[   91:0]
2026-12-07T19:00:44.111Z ARMED: shell 8008 + ssh 2222 up
```

The service is `resvc` in
`/APPS/pkgs/tv.vidaa.jsservice.basic/CHA/services/`; its autostart entry is in
that directory's `serviceList.json`, and the original is kept as
`serviceList.json.pristine`. The service runs as uid 314 and re-sends the
uninstall and install commands at boot; the post-install then restores the root
channels and the firewall rules.

Root channels observed listening:

```
tcp  0 0 0.0.0.0:2222 0.0.0.0:* LISTEN   # static ARMv7 Dropbear, key-only
tcp  0 0 0.0.0.0:8008 0.0.0.0:* LISTEN   # Node/phoenix shell
```

## Native Home

`operation-ui` on this unit is the `CHB` bundle (stock `app.js` 323,476 bytes,
sha256 `5c9e0aea…`). The `deskbox-home` component was installed over it and
rendered inside `SystemUI` at 1920×1080. A frame was captured from the TV after
the install. The stock bundle and both JS caches are backed up on the unit and
on the owner's PC, and the installer's rollback restores them.

## What is not evidence

- The `55A60QUV` fingerprint is a different unit; it is linked only because the
  firmware string matches.
- No mains-cycle test was performed. All boot claims are software reboots.
- The browser page used the owner's already-paired MQTT identity; no second
  MQTT client was started for this report.
