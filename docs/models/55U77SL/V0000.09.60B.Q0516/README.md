# 55U77SL — V0000.09.60B.Q0516

- **Model:** 55U77SL (internal 55U73SEVS_26, serial type 55U7SE)
- **Firmware:** V0000.09.60B.Q0516
- **SoC:** MTK9618 (mt5879; aarch64 kernel 5.4.302, 32-bit ARM userland)
- **Region:** EU_B (RUS)
- **VIDAA OS:** U09.60
- **Browser:** Chromium 111 "odin" (armv7l; UA PageReader/5.2.1)
- **Reported by:** gh:Malifer1

## Status

Root **achieved** and boot-persistent. Lane-3 native Home (Free My TV) **working**.

## What the chain rests on

The unit is the 55" sibling of the `50U7DSE` board family (`55U73SEVS`), and its
operation-ui `app.js` is byte-identical to `65A85QEVS` / 09.60A — CHB channel,
stock md5 `45626039103fb60060618545dba6f0f5`, owner `305:909`, mode `0640`.
The root path is the standard MTK9618 fetcher → superwatch → postinst chain:

```
basic/fetcher fetchFile (uid 314) ─► superwatch 83 (uninstall) + 82 (install)
    ─► opkg postinst as uid 0 (CapEff 0000003fffffffff)
        ─► key-only static ARMv7 Dropbear on :8008
```

1. **Write primitive** is `vowOS.service.syncExecute("basic/fetcher", {api:"fetchFile"})` (uid 314); the browser `fileWrite`/`HiUtils_createRequest` was not probed.
2. **IPK `Architecture:`** is `mtk9618`.
3. **Boot persistence** via the `re_sshd` serviceList autostart — re-arms dropbear ~30 s after each cold boot (verified across two cold boots).
4. **No MQTT pairing** was required: the install page runs entirely in the TV browser.

## Native Home (lane 3)

Free My TV (75U8QTUK port) installed through the `65a85qevs` model profile
(`tools/launcher-host/`, CHB path). The SDK contract is `getAppList` (not
`getCurrentShowApps`). Survives cold boot via the vendor boot chain.

## What this guide includes and leaves out

| Included | Left out |
| --- | --- |
| device fingerprint, firmware constants, and stock `app.js` hash | packaged IPK payloads and persistence service source |
| the chain at the architecture level and verified evidence | turnkey arming scripts and static Dropbear binaries |
| native Home profile match and teardown path | unit identifiers (MAC, serial), keys, and vendor binaries |

This follows the repository's [publication policy](../../../DISCLOSURE.md).

## Teardown

Every step is reversible; `/` stays read-only (dm-verity green):

1. Rollback native Home: `node tools/launcher-host/native-install.cjs rollback --model 65a85qevs --host <ip> --port 8008`
2. Stop dropbear + remove payload: `kill "$(cat /APPS/.re_sshd/dropbear.pid)"; rm -rf /APPS/.re_sshd /APPS/shell /APPS/installer.ipk`
3. Restore `serviceList.json` and remove the `re_sshd` service dir
4. Remove the `FIREWALL_IN_EULAON` ACCEPT for `:8008`
