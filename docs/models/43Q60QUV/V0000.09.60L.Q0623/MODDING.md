# 43Q60QUV V0000.09.60L.Q0623 — modding notes

## System layout

| Path | Mount / role | Notes |
| --- | --- | --- |
| `/` | squashfs, read-only | system; never modified |
| `/APPS` | read-write, executable | app tree and the root channel live here |
| `/data` | read-write | persistent data |
| `/var/local` | read-write, **noexec** | state and logs; cannot host the boot hook |
| `/OAD` | read-write | vendor staging; **do not touch** |
| `/vendor`, `/opt`, `/3rd` | read-only device-mapper | vendor code |

`SELinux` is `permissive` in `/etc/selinux/config` but `enforce=1` at runtime
(`/sys/fs/selinux/enforce`). Treat it as enforcing. Verified boot reports
`green`; no partition, bootloader, or dm-verity change was made.

## Root channel

- Entry: `basic/fetcher` (`fetchFile`) writes as uid 314 in `/APPS`.
- Privileged step: the vendor package manager sends the uninstall/install
  command over `/var/run/superwatch_socket`. The caller must be the package uid
  (314, group 616); uid 0 is refused.
- Result: the IPK `postinst` runs as uid 0 with `CapEff 000001ffffffffff`.
- Channels: a static ARMv7 Dropbear on `2222` (key-only) and a Node/phoenix TCP
  shell on `8008`. Both are reachable only on the owner LAN in this setup; the
  firewall rule for `8008` is volatile and re-inserted by the post-install.

The channel is deliberately described at this level. The installer IPK, its
`postinst`, and the owner key are not in this repository.

## Boot persistence

`/APPS/pkgs/tv.vidaa.jsservice.basic/CHA/services/` holds `resvc`; a matching
autostart entry is appended to `serviceList.json`. At boot the vendor service
manager starts `resvc` as uid 314, which re-sends the uninstall and install
commands for the staged package. The post-install then restarts the root
channels and re-inserts the OTA/telemetry blocks.

- Original list kept as `serviceList.json.pristine` in the same directory and
  on the owner's PC.
- Kill switch: `/var/local/alvidaa/hook.off` stops the re-arm on the next boot.
- Observed after software reboots, not after a mains cycle.

## Native Home (lane 3)

| Item | Value |
| --- | --- |
| Runtime | `SystemUI`, `operation-ui` `CHB` |
| Stock bundle | `app.js` 323,476 bytes, sha256 `5c9e0aea…` |
| Stock cache | `compiled_js` and `uncompiled_js` under the same app |
| Installed variant | `deskbox-home` (component build) |
| Backup | stock `app.js` + both caches on the unit and on the owner's PC |
| Rollback | installer rollback restores the stock bundle and caches, then restarts `SystemUI` |

The Home is installed by the owner's local installer over the root lane, not by
a browser self-install (that path is gated). It renders at 1920×1080 and does
not depend on the PC or the browser. The previous candidate and the stock
bundle are kept on the unit as rollback targets.

## Traps measured on this build

- **Post-install `PATH`.** No `id`, `uname`, `tail`, or `od`. Proof must use
  `/proc/self/status` and shell builtins; `id` fails even as root.
- **`/var/local` is `noexec`.** The `rc.local` / `otaTest.sh` boot-hook lane
  from older MTK9602 guides does not apply. `/APPS` is the executable writable
  mount.
- **`fileWrite` gate.** The browser self-install is refused with `503` and
  `client request permission check error, please check appconfig`. The fetcher
  write is a different surface and is not gated the same way.
- **Array-path reads.** A one-element array path reads outside `/APPS` as uid
  314; a string `../` path is rejected. This is an oracle, not a write.
- **superwatch direction.** Install/uninstall has to come from uid 314. A uid-0
  caller is refused; the removal path is the page or the boot service, not the
  root shell.
- **Service manager start order.** Services are started sequentially and each
  one must report `started`; do not override `start()` in a service that the
  vendor manager loads.
- **OTA window.** The OTA/telemetry rules are RAM-only and appear after the
  post-install has run (tens of seconds after boot). Router-side blocking is the
  durable layer.
- **Device-tree naming.** The DT says `mt5896` / `mt5873`; the SDK and
  `opkg.conf` say `MTK9603`. Use `mtk9603` for package compatibility; do not
  infer a different SoC from the DT string without a measurement.

## Backup and recovery

The owner's PC holds raw images of `/APPS`, `/var/local`, `/data`, `/cache`,
and `/config`, plus a logical tar of the service and SSH trees and the pristine
`serviceList.json`. The on-TV recovery path is:

1. `hook.off`, restore `serviceList.json.pristine`, remove `resvc`.
2. Remove `/APPS/.re_sshd`, `/APPS/.re_root`, `/APPS/.re_fw.sh`,
   `/APPS/rsh.js`, `/APPS/resh.ipk`, `/APPS/shell`.
3. Reboot to drop the volatile firewall rules.
4. Restore the stock Home bundle and caches if a native Home is installed.

If the root shell is lost, the package can be reinstalled through the TV
browser (uid 314) because the browser lane and the MQTT pairing are separate
from SSH. A factory reset plus OTA closes the root access; no UART is mapped on
this unit.

## Open items

- Mains-cycle persistence.
- SSDP `transport_protocol` (no descriptor response).
- Firmware build date (not found on disk).
- The 55A60QUV shares this firmware string but is a different model and has no
  model guide.
