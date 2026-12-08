# 43Q60QUV / V0000.09.60L.Q0623 — root via the fetcher → superwatch → IPK post-install path, boot-persistent lane-3 Home (MTK9603, BRA)

> Inventory id: `V0000.09.60L.Q0623 (43Q60QUV)`, to disambiguate it from the
> `55A60QUV` row that carries the same firmware string.

**Status:** root, a key-only SSH channel, and a native Home were verified live on
2026-12-07. The root channel re-armed after software reboots through a vendor
`serviceList` service; a mains-cycle test was not performed. The launcher and
pairing lanes are owner-verified. This guide is documentation only: it ships no
IPK, key, or payload.

> **Applies to `43Q60QUV` (retail `43Q6QV`), MediaTek `MTK9603`, VIDAA
> `U09.60`, region `BRA` / `AM`, running `V0000.09.60L.Q0623`.** The same build
> string is recorded for the `55A60QUV` (`55A6NV`) in
> [its fingerprint](../../55A60QUV/V0000.09.60L.Q0623/findings/01-firmware-fingerprint.md);
> that is a different model. The 43Q60QUV result is not evidence for the 55"
> unit, or for another firmware, beyond the shared build string.

> **Contributed by [@lhenr1que](https://github.com/lhenr1que).** Own device
> (Brazilian retail unit), owner-authorized session. Fingerprint, root, SSH, and
> the native Home were observed on the unit; no vendor material is included.

## What the chain rests on

The chain is the `09.60` family already documented for the
[43Q60SEVS](../../43Q60SEVS/V0000.09.60W.Q0612/README.md) and the
[65UR9S](../../65UR9S/V0000.09.60V.Q0618/README.md): it uses the vendor's own
package path, not a browser traversal.

1. **App-context file write.** `basic/fetcher` (`fetchFile`) writes files as
   uid 314 in writable `/APPS` paths. The browser file bridge's `fileWrite` is
   gated on this build, so the classic self-install path is closed.
2. **Privileged package socket.** `/var/run/superwatch_socket` is reachable by
   uid 314 through group 616. The vendor package manager sends install and
   uninstall commands; the caller must be the package uid, not uid 0.
3. **Root post-install script.** An IPK whose `Architecture` matches the
   device's own `opkg.conf` (`mtk9603`) reaches its `postinst` as uid 0 with
   `CapEff 000001ffffffffff`.
4. **A boot service that re-arms it.** A two-file service in
   `tv.vidaa.jsservice.basic/CHA/services/` plus one `serviceList.json`
   autostart entry runs as uid 314 at every boot and re-sends the uninstall and
   install commands. That repeats the root post-install without a browser or a
   person.
5. **Writable, executable `/APPS`.** The root filesystem is read-only
   squashfs; `/APPS` is read-write and not `noexec`. `/var/local` is `noexec`,
   so the `rc.local` boot-hook lane is unavailable.

## What was measured

| Claim | Evidence | Source |
| --- | --- | --- |
| Platform model `43Q60QUV`, firmware `V0000.09.60L.Q0623`, chipset `MTK9603`, VIDAA `U09.60`, country `BRA`, region `AM`, API `3.0.1`, serial type `43Q6QU` | verified | read-only `Hisense_Get*` page opened in the TV browser on 2026-12-07; output kept in [EVIDENCE.md](EVIDENCE.md) |
| Browser `Chromium 111.5563.5.1` ("Odin"), armv7l, 4 CPUs; panel 3840×2160 | verified | user-agent, `navigator.hardwareConcurrency`, and `Hisense_GetPanelResolution()` in the same page |
| Kernel 5.15.189, armv7l; device tree `mediatek,mt5896`; cmdline `hardware=mt5873`; `opkg.conf` arch `mtk9603` | verified | `/proc/version`, `/proc/device-tree/model`, `/proc/cmdline`, `/opt/pkgs/opkg.conf` over the root lane. Treat `MTK9603` as the platform/package identity; the DT strings disagree and are recorded, not explained |
| Browser `fileWrite` refused with `client request permission check error, please check appconfig` | verified | `HiUtils_createRequest("fileWrite", …)` from a page; the 09.60+ identity gate is present |
| Array-path `fileRead` escapes `/APPS` as uid 314 | verified | `path: ["../proc/uptime"]`; a string `../` path is rejected as `invalid path` |
| Root post-install ran as uid 0 | verified | `/APPS/.re_root/PROOF6`: `Uid: 0 0 0 0`, `CapEff: 000001ffffffffff` |
| Root login over SSH | verified | `ssh -p 2222` with a key only; `busybox id` returned `uid=0(root) gid=0(root)` |
| Root channel after a software reboot | verified | `/APPS/.re_sshd/boot.log`: `resvc start … uid=314` → `attempt 1 uninstall=[90:0] install=[91:0]` → `ARMED: shell 8008 + ssh 2222 up` |
| Native Home rendered by `SystemUI` | verified | `deskbox-home` component installed over the `operation-ui` `CHB` bundle; 1920×1080 frame captured from the TV |
| OTA and telemetry connections blocked at boot | verified | 23 `alvidaa-*` iptables rules; volatile, re-inserted by the root post-install. Router-side blocking remains the durable layer |
| Mains-cycle persistence | untested | only software reboots were performed |

## What this guide includes and leaves out

| Included | Left out |
| --- | --- |
| the fingerprint, mount layout, and capability gates | the installer IPK and its `postinst` |
| the chain at the architecture level | working command sequences and payload source |
| the evidence for each claim, with observed output | keys, tokens, certificates |
| the teardown and the residual state | vendor binaries, firmware images |

The line is the repository's publication policy: the vendor's package path is
already described in the sibling guides, and a ready-to-run IPK is the part
that shortens the window. The guide stops at the property that makes the chain
work.

## Teardown

Everything below is reversible without touching the read-only system
partitions, the bootloader, `/OAD`, or dm-verity.

1. **Stop the boot service.** Write `/var/local/alvidaa/hook.off`; `resvc`
   checks it and does not re-arm on the next boot. The current session stays
   up until a reboot.
2. **Restore the service list.** Copy `serviceList.json.pristine` over
   `serviceList.json` in
   `/APPS/pkgs/tv.vidaa.jsservice.basic/CHA/services/`, then remove the
   `resvc` directory.
3. **Remove the artifacts.** Stop the Dropbear process and delete
   `/APPS/.re_sshd`, `/APPS/.re_root`, `/APPS/.re_fw.sh`, `/APPS/rsh.js`,
   `/APPS/resh.ipk`, and `/APPS/shell`.
4. **Drop the firewall rules.** They are volatile; reboot, or delete the rules
   commented `alvidaa-ota` and `alvidaa-tel`.
5. **Restore the stock Home.** Use the installer's rollback (it restores
   `app.js` and both JS caches), or copy back the stock bundle from the
   on-TV backup. The stock `app.js` hash for this build is
   `5c9e0aea…` (`CHB`, 323,476 bytes).
6. **Reboot.** The unit returns to the factory boot path with no extra
   service. The OTA/telemetry block is gone after the reboot unless the router
   still blocks it.

Residual state if the service list is left in place: the `resvc` entry and the
`/APPS/.re_sshd` tree. The on-TV `serviceList.json.pristine` copy is the
authoritative rollback for the list.

## Open items

- A real mains cycle was not performed; all persistence evidence is from
  software reboots.
- The DT strings (`mt5896`, `mt5873`) and the SDK/opkg identity (`MTK9603`)
  disagree. The package arch is the measured one; the silicon naming is not
  resolved.
- The exact post-install `PATH` has no `id` or `uname`; proof uses
  `/proc/self/status` and shell builtins (same trap as the 43Q60SEVS).
- SSDP gave no descriptor response, so `transport_protocol` is unread.
- The 55A60QUV row shares this firmware string but has no model guide; its
  fingerprint only is recorded.

## Cross-reference

- Sibling chain: [43Q60SEVS / V0000.09.60W.Q0612](../../43Q60SEVS/V0000.09.60W.Q0612/README.md)
- Same `09.60` family with a Node shell instead of Dropbear: [65UR9S / V0000.09.60V.Q0618](../../65UR9S/V0000.09.60V.Q0618/README.md)
- Method catalogue: [EXPLOITS.md](../../../research/EXPLOITS.md)
- Publication policy: [DISCLOSURE.md](../../../DISCLOSURE.md)
