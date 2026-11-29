# 01 — Reconnaissance (2026-11-28/29)

All observations below are **verified** on the unit unless marked otherwise.
Identifiers are redacted.

## Fingerprint

| Field | Value | Source |
| --- | --- | --- |
| Retail / internal model | `55U7KQ` / `55U61KEVS` | user, `ModelInfo.ini`, `Hisense_GetModelName` |
| Serial type | `55U6KE` | `Hisense_GetSerialType` |
| SoC | MTK9618 (`mt5879`) | `Hisense_GetChipSetName`, `/proc/version` |
| Kernel | Linux `5.4.225` aarch64, built `2023-12-22` | `/proc/version` |
| VIDAA OS / API / browser | `U07.50` / `3.0.1` / Chromium `100.0.4896.127` | `Hisense_*`, UA |
| Firmware / system version | `V0000.07.50T.N1222` / `V0000.07.50B.N0614` | `Hisense_GetFirmWareVersion`, `critical.ini` |
| Region | `EU_A`, country `DNK` | `GetRegion`, `GetCountryCode` |
| SELinux | permissive (`enforce` = `0`) | `/sys/fs/selinux/enforce` |

The userland is **32-bit ARM hard-float** on an aarch64 kernel: a static
ARMv7 EABI5 Dropbear executes on the unit, so helper binaries must be ARMv7
EABI5, not aarch64.

## Browser bridge surface

- `HiUtils_createRequest` is present; `WebSDK_createFileRequest` is absent
  (the U7/U9 family, not the U6 WebSDK family).
- `fileRead` mode 6 has base `/APPS/` and **does not filter `../`**; it reads
  `/proc`, `/hidata`, `/APPS`. Text only — a binary read kills the hiutils
  service for the page's lifetime (observed by the earlier session).
- `fileWrite` mode 6 writes under `/APPS/` (and with `../`, anywhere the
  uid-314 service can write); it requires the `writedata` key.
- `installApplication` writes `/APPS/websdk/Appinfo.json` verbatim.
- There is **no** `fileMkdir`, `mkdir`, `fileList`, `fileStat`, `fileSymlink`,
  `fileCopy`, `fileRename` or `fileDelete`: every candidate answers
  `Not supported api`.
- `vowOS.service.syncExecute(service, {api, args})` is a synchronous XHR to
  `http://localhost:9009/service/<service>`; `serviceManager.checkIdentifier()`
  returns `true` unconditionally on this build, so the hiutils APIs are callable
  from any page.

## Mounts

| Mount | Device | Options | Note |
| --- | --- | --- | --- |
| `/` | `/dev/root` | squashfs **ro** | dm-verity rootfs |
| `/APPS` | `mmcblk0p54` | ext4 **rw**, `nosuid,nodev` | **exec** |
| `/OAD` | `mmcblk0p55` | ext4 **rw** | OTA staging, off-limits |
| `/data` | `mmcblk0p12` | ext4 **rw**, `nosuid,nodev` | not writable by uid 314 |
| `/var/local` | `mmcblk0p49` | ext4 **rw**, `nosuid,nodev,**noexec**` | the wall |
| `/var/tvservice` | `mmcblk0p44` | ext4 rw, `noexec` | |
| `/Customer`, `/vendor/persist`, `/certificate`, `/cache` | ext4 rw, `noexec` | | |
| `/usr/local`, `/opt`, `/application`, `/vendor/lib`, `/3rd` | dm-* | **ro** | |

## Process and network map

| uid | Process | Note |
| --- | --- | --- |
| 0 | `init`, `svcmgr`, `superwatch`, `udevd`, `getty` | root; `superwatch` has **no** socket in `/proc/net/unix` |
| 301 | `systemserver` | parent of phoenix and the app services |
| 313 | browser / zygotes | `--no-sandbox`, uid 313 |
| 314 | `phoenix` (`/opt/nodejs/bin/phoenix --jitless ./phoenix.server.js`, cwd `/APPS/phoenix`) | the browser bridge's uid; groups `516,607,701,702,712,713,762,902,904,908,924` |
| 311 | `SystemUI` (`/opt/hisenseUI/bin/SystemUI`) | vendor home |
| 342 | `chassis` | |
| 340 / 343 / 344 / 345 | `sysmain` / `tvmain` / `avmain` / `mediamain` | |
| 331 | `mosquitto` | RemoteNow broker on `:36669` |

No `superwatch_socket`, no `/etc/opkg.conf`, no `/etc/opkg/`, no `/APPS/pkgs/`.
The U09.6x `fetcher → superwatch → postinst` chain is not available.

## Boot order (`/proc/boottime`)

```
4.551 s  mount his start
4.725 s  mount his done            <- /APPS and /var/local mounted
4.746 s  PFM-POWER1:init_kilby start
5.942 s  rc.local begin
6.619 s  rc.local done
```

`/etc/rc.d/rc.local` (root) contains the OTA-test hook:

```sh
if [ -e /var/local/otaTest.sh ]; then
     chmod +x /var/local/otaTest.sh
     /var/local/otaTest.sh  &
fi
```

`/var/local` is `noexec`, so a regular file there cannot be executed — but the
path is followed before the `MNT_NOEXEC` check, which is the property used by
the chain.

## Writable directories as uid 314

| Path | Writable | Evidence |
| --- | --- | --- |
| `/APPS` | yes | marker write + delete |
| `/APPS/phoenix` | yes | marker write + delete |
| `/APPS/phoenix/faas` | yes | marker write + delete; the FaaS `require` base |
| `/APPS/websdk` | yes | marker write + delete |
| `/var/local` | yes | marker write; `fs.mkdirSync` |
| `/APPS/phoenix/service` | no | `EACCES` |
| `/APPS/euladpp`, `/APPS/channelA`, `/APPS/varlocal`, `/data` | no | `EACCES` |

## The walls that shaped the chain

1. **No directory creation through the bridge.** `fetchFile` uses
   `fs.createWriteStream` and does not mkdir; the bridge has no mkdir API. The
   PFM lane needs `/var/local/pfmParse/Data`, so it is blocked pre-root through
   the bridge alone.
2. **`/var/local` is `noexec`.** The direct rc.local hook cannot execute a
   regular file there.
3. **No package/superwatch lane.** The U09.6x install path is absent.
4. **No symlink primitive through the bridge.** The 65A70LAVT symlink bypass
   was unavailable until an exec primitive was found.

The FaaS `require` route (findings/02) supplies the missing exec primitive and
therefore both a symlink and `mkdir` as uid 314.
