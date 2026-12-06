# VS1140FE2_0407 / V0000.09.09R.Q0107 — root over the superwatch *IPK-clear* path (NT72690, tve)

**Status:** root achieved on 2026-12-06 on the owner's unit — no hardware, no
flashed partitions, verified boot untouched. The chain is a **superwatch
family** root: on this Novatek build, commands **52 (`RunIpkClearBackupCommand`),
54 (`RunIpkUninstallCommand`), 56 (`RunRecreateSoftlinkCommand`) and 58
(`RunIpkInstallCommand`)** all compose a shell command from the caller-supplied
argument **without quoting**, so a `$( ... )` in the argument is evaluated by
`/bin/sh` in the root context. Boot persistence is via the **kilby debug hook**
— `init_kilby.sh` checks for `/OAD/start-kilby.sh` on a writable ext4
partition (architecture level here; the hook itself is withheld. See "What this
guide includes and leaves out").

> **Applies to `VS1140FE2_0407` (brand `tve` / Toshiba-Vestel; SoC Novatek
> NT72690, aarch64 kernel with armhf (32-bit ARM) userland; VIDAA `U09.09`);
> firmware `V0000.09.09R.Q0107`.** This is the first Toshiba-Vestel (`tve`)
> and superwatch-family Novatek NT72690 root row in the repo (alongside the
> PFM-rooted [50A6Q](../../50A6Q/V0000.09.61B.Q0721/README.md)). The existing
> [VS1165UD1_0400](../../VS1165UD1_0400/V0000.06.10S.N1222/README.md) is a
> MediaTek unit with a different SoC (MT9602) and a different VIDAA version
> (U06.10) where only a compatibility report exists. Whether the same firmware
> ships on other tve models is unknown; none were tested.

> **Contributed by [@jasimancas](https://github.com/jasimancas).** Own-device
> material: root chain live-verified on 2026-12-06; persistence verified
> across three reboots. Payloads and unit identifiers are withheld (see below).

## What the chain rests on

Four properties of this build, in dependency order (the same superwatch shape
other guides document, adapted for the Novatek / knode stack):

1. **Page-to-bus access.** The TV browser exposes `HiUtils_createRequest`, a
   JavaScript bridge to the vendor's local service on `localhost:9009`. On this
   build both `fileRead` and `fileWrite` are permitted (the `writedata`
   parameter carries the content — not `data` as on some MTK builds). Path
   traversal via `../` from the `/APPS/` chroot reaches system files. No
   permission gate bypass was needed: the bridge is open by default.
2. **FaaS function loader.** The TV runs `knode` (uid 314), a Node.js-like
   runtime that loads JS modules from
   `/APPS/pkgs/tv.vidaa.jsservice.basic/CHA/functions/` and serves them over
   HTTP at `localhost:9009/function/basic/<path>`. A module dropped via the file
   bridge becomes callable immediately. The runtime has access to `net`,
   `child_process` and `fs` — enough to reach the superwatch socket and to
   execute shell commands as uid 314.
3. **Superwatch socket reachable, four commands compose unquoted.** The daemon
   `superwatch_server` (PID 628, root) listens on
   `/var/run/superwatch_socket`. The wire protocol is `uint32le length` +
   `"<SID>:<commandId>:<SID>;<arg>;"`. Commands **52, 54, 56 and 58** pass the
   caller's argument through a shell **without quoting or validation**, so
   `$( ... )` in the argument field is evaluated by `/bin/sh` as root.
   [findings 01](findings/01-superwatch-ipkclear-injection.md).
4. **Writable partition for persistence.** `/OAD/` is a symlink to `/vddt`
   (mmcblk0p40, ext4 rw). The stock boot script `init_kilby.sh` has
   `kilbyDebug=1` and checks: if `/OAD/start-kilby.sh` exists, it runs that
   instead of the normal `/usr/local/scripts/start-kilby.sh`. This gives a
   clean, vendor-provided boot hook on a writable partition.
   [findings 02](findings/02-kilby-debug-boot-hook.md).

Same superwatch *family* as the MTK9618 chains
([65E86GEVS](../../65E86GEVS/V0000.09.09O.P0930/README.md),
[55E7QTUK](../../55E7QTUK/V0000.09.09D.P1001/README.md),
[50U7DSE](../../50U7DSE/V0000.09.62N.Q0923/README.md)), but on a **different
SoC** (Novatek vs MediaTek), with **different injectable command IDs**
(52/54/56/58 vs 55 or 53/54) and a **different boot-hook mechanism** (kilby
debug flag vs writable-service hook).

## What was measured

| Claim | Evidence | Source |
| --- | --- | --- |
| Root shell via superwatch commands 52/54/56/58 | **verified** | crafted arg → output redirected to file → content read back confirms `uid=0(root)` | [findings 01](findings/01-superwatch-ipkclear-injection.md) |
| Superwatch socket reachable by uid 314 (knode) | **verified** | `net.createConnection` from knode FaaS module connects and receives responses | [findings 01](findings/01-superwatch-ipkclear-injection.md) |
| Wire format | **verified** | `uint32le length` + `SID:CMD:SID;ARG;` — same family, confirmed by probing all 100 command IDs | [findings 01](findings/01-superwatch-ipkclear-injection.md) |
| File bridge open (read + write + traversal) | **verified** | `HiUtils_createRequest` `fileRead`/`fileWrite` with `../` → `ret:true`; system files readable, payload writable to `/APPS` | guide |
| knode FaaS module loading | **verified** | module dropped to `functions/fetch/` via file bridge → callable at `localhost:9009/function/basic/fetch/<name>` | guide |
| Boot persistence via kilby debug hook | **verified** | `/OAD/start-kilby.sh` survives reboot; boot log shows three entries across three reboots; root access confirmed after each | [findings 02](findings/02-kilby-debug-boot-hook.md) |
| SELinux disabled at boot | **verified** | `echo 0 > /sys/fs/selinux/enforce` in boot hook; `getenforce` returns `Permissive` after reboot | [findings 02](findings/02-kilby-debug-boot-hook.md) |
| SoC / userland profile | **verified** | Novatek NT72690; aarch64 kernel, armhf userland; opkg arch `nt72690` | guide |
| Squashfs root (read-only `/`) | **verified** | `/dev/root / squashfs ro`; writable partitions on `/APPS`, `/var/local`, `/vddt`, `/mtd_rwarea` | guide |

## What this guide includes and leaves out

| Included | Left out |
| --- | --- |
| fingerprint + firmware constants | working payloads (the FaaS modules, the boot-hook script, the exact injection commands) |
| the chain at architecture level | the exact superwatch command strings |
| measured evidence + teardown | unit identifiers (MAC, LAN IP), WiFi passphrase |
| the kilby-debug persistence mechanism as a distinct boot-hook subclass | vendor binaries |

This unit is in daily owner use; the line falls where alvidaa's always does —
what a build *does* is public, what executes it on one unit is not
([DISCLOSURE.md](../../../DISCLOSURE.md)).

## Teardown

To restore this unit to stock, all writes are in writable space:

- remove `/OAD/start-kilby.sh` — the boot hook; without it, `init_kilby.sh`
  falls through to the stock path regardless of `kilbyDebug`;
- remove the FaaS modules from
  `/APPS/pkgs/tv.vidaa.jsservice.basic/CHA/functions/fetch/` (the dropped
  `.js` files);
- remove the backup directory `/mtd_rwarea/vidaa-root/`;
- reboot — the TV returns to stock behaviour.

**Residual:** the *vendor* defect is unchanged on the device —
`superwatch_server` still composes shell commands unquoted, the socket is still
reachable by uid 314, `HiUtils_createRequest` still traverses, and
`init_kilby.sh` still carries `kilbyDebug=1`. Closing the door removed only
our access. An OTA that redeploys `/APPS` + `/OAD` would remove the
persistence artefacts.

## Open items

- Superwatch commands probed 1–100; only 52/54/56/58 showed injection
  (return 0 and pass args through shell). Whether others on different firmware
  builds behave differently is unknown.
- The stock Toshiba launcher component was not analysed (no operationui
  mapping done on this SoC).
- knode does **not** support Promises (`async`/`await` returns `{}`), which
  limits the probe patterns available to synchronous-only code.
- No `telnetd`, `sshd`, `nc`, `socat` or `httpd` exists on this build —
  interactive shell access requires the HTTP polling architecture (browser →
  Mac server → FaaS).
- The TV blocks ICMP (`icmp_echo_ignore_all=1` in `start-kilby.sh`), so
  `ping` is not a valid liveness check.
- RemoteNow MQTT browser launch (via `launch_tile`) was unreliable after
  reboot — the browser required manual URL entry on several occasions.

## Cross-reference

- Same superwatch family, different SoC: [65E86GEVS / 09.09O (MTK9618)](../../65E86GEVS/V0000.09.09O.P0930/README.md),
  [55E7QTUK / 09.09D](../../55E7QTUK/V0000.09.09D.P1001/README.md),
  [50U7DSE / 09.62N](../../50U7DSE/V0000.09.62N.Q0923/README.md).
- Same brand (tve), different SoC: [VS1165UD1_0400 / 06.10S (MT9602, compatibility report only)](../../VS1165UD1_0400/V0000.06.10S.N1222/README.md).
- Method catalogue: [EXPLOITS.md](../../../research/EXPLOITS.md).
- Publication policy: [DISCLOSURE.md](../../../DISCLOSURE.md).
