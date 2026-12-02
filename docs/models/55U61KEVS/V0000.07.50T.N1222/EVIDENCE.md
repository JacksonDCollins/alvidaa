# 55U61KEVS V0000.07.50T.N1222 — evidence ledger

Labels: **verified** (observed on the unit, with the observation recorded),
**documented** (quoted from a file on the unit), **hypothesis** (proposed,
untested), **untested**.

| Claim | Evidence | Source |
| --- | --- | --- |
| Fingerprint | `Hisense_GetModelName` / `GetFirmWareVersion` / `GetChipSetName` / `GetOSVersion` / `GetRegion` agree with `/hidata/critical/config/critical.ini` and `/proc/version`; kernel built 2023-12-22 | [findings/01](findings/01-recon.md) |
| 32-bit ARM userland on an aarch64 kernel | the browser UA reports aarch64; a static ARMv7 EABI5 binary (Dropbear) executes on the unit; `uname -m` is `aarch64` | [findings/01](findings/01-recon.md) |
| Browser bridge surface | `HiUtils_createRequest` present; `WebSDK_createFileRequest` absent; `fileRead` mode 6 with `../` traversal; `fileWrite` requires the `writedata` key; `installApplication` writes `/APPS/websdk/Appinfo.json` | [findings/01](findings/01-recon.md) |
| No directory/list/symlink/stat API | every candidate (`fileMkdir`, `mkdir`, `fileList`, `fileStat`, `fileSymlink`, `fileCopy`, `fileRename`, `fileDelete`) answered `Not supported api` | [findings/01](findings/01-recon.md) |
| No superwatch / opkg / pkgs | `/var/run/superwatch_socket` absent from `/proc/net/unix`; `/etc/opkg.conf`, `/etc/opkg/`, `/APPS/pkgs/` absent | [findings/01](findings/01-recon.md) |
| SELinux permissive | `/sys/fs/selinux/enforce` = `0`; `/etc/selinux/config` `SELINUX=permissive` | [findings/01](findings/01-recon.md) |
| Mount policy | `/APPS` ext4 rw, `nosuid,nodev` (exec); `/var/local` ext4 rw, `nosuid,nodev,noexec`; `/OAD` ext4 rw | [findings/01](findings/01-recon.md) |
| Boot order | `/proc/boottime`: `mount his done` 4.7 s, `init_kilby` 4.7 s, `rc.local begin` 5.9 s | [findings/03](findings/03-root-chain.md) |
| Writable directories as uid 314 | `/APPS`, `/APPS/phoenix`, `/APPS/phoenix/faas`, `/APPS/websdk`, `/var/local`; marker writes read back exactly | [findings/02](findings/02-exec-as-314.md) |
| Not writable as uid 314 | `/APPS/phoenix/service`, `/APPS/euladpp`, `/APPS/channelA`, `/APPS/varlocal`, `/data` — `EACCES` on write | [findings/02](findings/02-exec-as-314.md) |
| FaaS `require` execution as uid 314 | a module staged in `/APPS/phoenix/faas` ran in the FaaS child: `uid=314`, gid 314, phoenix groups, `child_process` available; module deleted afterwards | [findings/02](findings/02-exec-as-314.md) |
| FaaS `fetchFile` write / unlink delete / `fetchresponse` SSRF | write to `/tmp` read back exactly; a failed fetch unlinked the target; `fetchresponse` performed an arbitrary GET | [findings/02](findings/02-exec-as-314.md) |
| noexec symlink exec | a `/var/local` symlink to an `/APPS` script executed as uid 314 (`symlink-exec-ok uid=314`) | [findings/03](findings/03-root-chain.md) |
| rc.local runs the hook as root | boot log `--- uid: uid=0(root) gid=0(root)`; dropbear pid uid 0 on `0.0.0.0:8008` | [findings/03](findings/03-root-chain.md) |
| Root SSH | `Uid: 0 0 0 0`, `Gid: 0 0 0 0`, `CapEff: 0000003fffffffff`, key-only ed25519 | [findings/03](findings/03-root-chain.md) |
| PTY as root | `ssh -tt` → `stty size` answered, `PTY_OK` | [findings/03](findings/03-root-chain.md) |
| Firewall ACCEPT | `iptables -S INPUT` and `-S FIREWALL_IN_EULAON` show `-p tcp --dport 8008 -j ACCEPT` at the head | [findings/03](findings/03-root-chain.md) |
| Boot persistence | a second cold boot re-ran the hook and root SSH worked again | [findings/03](findings/03-root-chain.md) |
| Root-home ownership trap | first boot rejected the key with `/APPS/.re_sshd/root_home must be owned by user or root`; `chown -R root:root` fixed it | [findings/03](findings/03-root-chain.md) |
| Root shell PATH | `/usr/sbin:/usr/bin:/sbin:/bin`; `id`, `uname`, `tail`, `tty` absent; `/usr/local/bin/busybox` works | [findings/03](findings/03-root-chain.md) |
| OTA switch | `/OAD/AppUpgradeSwitch.json` is a 10-byte regular file whose content is `/dev/null` | [findings/03](findings/03-root-chain.md) |
| PFM mkdir primitive | `fs.mkdirSync('/var/local/...')` as uid 314 succeeded and was removed; the PFM lane itself was not armed | [findings/01](findings/01-recon.md) |
| RemoteNow pairing / MQTT control | pairing completed with the vendor app credentials; keys, app list and arbitrary page loads worked (2026-11-28) | owner session |
| Launcher lane | not exercised on this unit | — |
| Developer-tools forge | not exercised; `checkIdentifier()` is unconditional, `setDebugPort` still needs a security level | — |
| euladpp | not exercised | — |

## Stock constants (quoted from the unit)

`/etc/rc.d/rc.local` (root, every boot):

```sh
if [ -e /var/local/otaTest.sh ]; then
     chmod +x /var/local/otaTest.sh
     /var/local/otaTest.sh  &
fi
```

`/etc/passwd` root line (the USB-key gate is why the daemon needs the
`fill_passwd` patch):

```
root:x:0:0:root:/:/usr/local/scripts/rootlogin.sh
```

`/etc/shells` is absent. `/dev/ptmx` is `crw-rw---- root:509`; `/dev/pts/ptmx`
is `c---------`. The unit is permissive SELinux. `/proc/version`:

```
Linux version 5.4.225 ... #1 SMP PREEMPT Fri Dec 22 19:04:24 CST 2023
```

`/OAD/AppUpgradeSwitch.json`: `-rw-r----- UhisApp` 10 bytes, content
`/dev/null`. The durable OTA freeze remains an open item.

Unit identifiers (serial, MAC, device code) are redacted; LAN addresses in this
guide are placeholders.
