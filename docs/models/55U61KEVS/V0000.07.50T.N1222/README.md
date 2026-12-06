# 55U61KEVS / V0000.07.50T.N1222 — boot-persistent root via FaaS require execution and a noexec symlink boot hook (MTK9618, EU_A/DNK)

**Status:** verified 2026-11-29 on the owner's unit — boot-persistent root,
key-only Dropbear SSH on 8008, PTY, and an 8008 ACCEPT at the head of both
`INPUT` and `FIREWALL_IN_EULAON`. The launcher lane, the developer-tools forge,
the euladpp lane and the PFM alternative were not exercised on this build.

> **Applies to `55U61KEVS` (retail `55U7KQ`) on MTK9618, VIDAA `U07.50`,
> region `EU_A/DNK`, firmware `V0000.07.50T.N1222` (build 2023-12-22).** The
> same internal model ships on `V0000.09.62C.Q0924` (U09.62) with a different,
> newer package/superwatch chain — see the sibling guide. This guide is the
> U07.50 build only.

> **Contributed by [@davidfeldner](https://github.com/davidfeldner).** Own device;
> developed from the browser bridge and the FaaS surface, then verified across
> a cold boot.

## Fingerprint

| Field | Value |
| --- | --- |
| Retail model / internal model | `55U7KQ` / `55U61KEVS` (serial type `55U6KE`) |
| SoC | MTK9618 (`mt5879`), aarch64 kernel + **32-bit ARM hard-float userland** |
| Kernel | Linux `5.4.225`, built `2023-12-22` (Linaro GCC 5.5-2017.10) |
| VIDAA OS / API / browser | `U07.50` / `3.0.1` / Chromium `100.0.4896.127` |
| Firmware / system version | `V0000.07.50T.N1222` / `V0000.07.50B.N0614` |
| Region | `EU_A`, country `DNK` |
| Panel | 3840×2160 |
| SELinux | permissive (`/sys/fs/selinux/enforce` = `0`) |

## What the chain rests on

The properties of this build that make the result possible, in dependency
order. This is the architecture, not a sequence of commands.

1. **A writable FaaS require base.** The phoenix service host exposes
   `POST /faas/<name>`; the handler `require`s `./<name>` **relative to
   `/APPS/phoenix/faas`**. That directory is writable by the phoenix uid (314),
   and a browser page can write files there through `hiutils.fileWrite` (mode 6,
   base `/APPS`). The module's top-level code runs in the FaaS child as uid 314
   with `child_process`; no directory creation is needed because the base
   directory already exists. This is the build's missing *exec primitive*.
2. **A noexec mount consumed by a root boot hook.** `/var/local` is mounted
   `noexec`, and `/etc/rc.d/rc.local` (root, every boot) runs
   `/var/local/otaTest.sh` if it exists. A **symlink** at that path to a script
   on the exec `/APPS` mount is resolved by the kernel before the `MNT_NOEXEC`
   check, so `execve` succeeds. The symlink is created by the uid-314 primitive
   above. This is the same property the 65A70LAVT record used; on this build it
   is reachable without a separate symlink primitive.
3. **SELinux is permissive.** `/sys/fs/selinux/enforce` is `0` and
   `/etc/selinux/config` is `SELINUX=permissive`; no policy blocks the
   source/exec.
4. **The package/superwatch lane is absent.** There is no
   `/var/run/superwatch_socket`, no `/etc/opkg.conf`, no `/APPS/pkgs`; the
   U09.6x `fetcher → superwatch → postinst` chain is not available on this
   build. The boot hook is the persistence.
5. **A key-only SSH daemon is buildable.** The unit is 32-bit ARM (EABI5
   hard-float) on an aarch64 kernel, so a static musl Dropbear runs. The stock
   root shell is the USB-key gate `/usr/local/scripts/rootlogin.sh` and
   `/etc/shells` is absent, so the daemon needs the `fill_passwd` and
   `/APPS/shell` adaptations documented for the project's other reports.

## What was measured

| Claim | Evidence | Source |
| --- | --- | --- |
| FaaS `require` execution as uid 314 | verified — the FaaS child returned `uid=314`, gid 314, the phoenix groups, and ran `child_process`; the module was deleted after the probe | [findings/02](findings/02-exec-as-314.md) |
| `/APPS/phoenix/faas` writable by 314 | verified — marker write and unlink-delete as 314 | [findings/02](findings/02-exec-as-314.md) |
| FaaS `fetchFile` write, unlink-on-error delete, `fetchresponse` SSRF | verified | [findings/02](findings/02-exec-as-314.md) |
| noexec symlink exec | verified — a `/var/local` symlink to an `/APPS` script executed as 314 | [findings/03](findings/03-root-chain.md) |
| rc.local runs the hook as root | verified — boot log `uid=0(root)`, dropbear pid uid 0 | [findings/03](findings/03-root-chain.md) |
| root SSH | verified — `Uid: 0 0 0 0`, `CapEff 0000003fffffffff`, key-only, PTY | [findings/03](findings/03-root-chain.md) |
| firewall ACCEPT | verified — 8008 ACCEPT at the head of `INPUT` and `FIREWALL_IN_EULAON` | [findings/03](findings/03-root-chain.md) |
| boot persistence | verified — the hook re-ran on a second cold boot and root login succeeded | [findings/03](findings/03-root-chain.md) |
| root home ownership trap | verified — the first boot rejected `/APPS/.re_sshd/root_home`; `chown -R root:root` fixed it | [findings/03](findings/03-root-chain.md) |
| root shell PATH | verified — `id`/`uname`/`tail` are absent; `/usr/local/bin/busybox` works | [findings/03](findings/03-root-chain.md) |
| OTA switch | verified — `/OAD/AppUpgradeSwitch.json` is a 10-byte file containing `/dev/null` | [findings/03](findings/03-root-chain.md) |
| PFM `mkdir` primitive | verified — `fs.mkdirSync` in `/var/local` as 314; the PFM lane itself was not armed | [findings/01](findings/01-recon.md) |
| RemoteNow pairing/control | verified 2026-11-28 — not required by this chain | — |
| launcher lane | untested | — |
| developer-tools forge (`checkAccessCode`/`setDebugPort`) | untested | — |
| euladpp | untested | — |

## What this guide includes and leaves out

| Included | Left out |
| --- | --- |
| the fingerprint and firmware constants | the boot-hook script and the FaaS module source |
| the chain at the property level | the static Dropbear binary and build artifacts |
| the evidence for each claim | key material, host/user keys, tokens |
| the teardown path | vendor binaries and firmware dumps |

The properties transfer to the next build; the artifacts only shorten the
window. This follows [the publication policy](../../../DISCLOSURE.md).

## Teardown

All changes are additive and live on the rw `/APPS` and `/var/local`
partitions; the read-only rootfs, `/OAD` staging and verified boot are never
written. As root:

```sh
kill "$(cat /tmp/dropbear.pid)" 2>/dev/null
rm -f /var/local/otaTest.sh
rm -rf /APPS/.re_sshd
rm -f /APPS/shell
/basic/bin/iptables/iptables -D INPUT -p tcp --dport 8008 -j ACCEPT 2>/dev/null
/basic/bin/iptables/iptables -D FIREWALL_IN_EULAON -p tcp --dport 8008 -j ACCEPT 2>/dev/null
```

Remove any helper written to `/APPS/phoenix/faas/` for the staging step. Before
the first root boot, the symlink alone can be removed through the same uid-314
FaaS primitive, which disarms the hook without a reboot. Residual state: a
40-byte `/var/local/.alvidaa_probe` marker left by the earlier recon session;
it is inert and disappears with a factory reset or root cleanup.

## Open items

- **Durable OTA freeze.** The hook carries a best-effort in-kernel backstop
  (OTA/upgrade/auth hosts + DoH); the launcher `tvfw`/AdGuard lane is the
  durable version and should be applied after first login.
- **Launcher lane** on this build (untested here; the U09.62 sibling has it).
- **Developer-tools forge.** `serviceManager.checkIdentifier()` returns `true`
  unconditionally, but `setDebugPort` still requires a security level from
  `checkAccessCode`; untested.
- **euladpp / PFM alternative.** The FaaS uid-314 primitive also provides
  `fs.mkdirSync`, which unblocks the PFM `source`-as-root lane; it was not
  armed because the symlink lane was simpler.
- **Firewall re-apply.** The vendor repopulates `FIREWALL_IN_EULAON` after
  rc.local; the hook re-applies the 8008 ACCEPT every 30 s. The live state was
  verified after boot.
- **PTY and PATH.** Root can allocate a PTY (`/dev/ptmx` is `0660 root:509`;
  root has `CAP_DAC_OVERRIDE`). The root shell PATH is
  `/usr/sbin:/usr/bin:/sbin:/bin`, which lacks `id`, `uname` and `tail`; use
  `/usr/local/bin/busybox`.

## Cross-reference

- Sibling same model, newer firmware: [55U61KEVS / V0000.09.62C.Q0924](../V0000.09.62C.Q0924/README.md)
- The noexec symlink property on another SoC: [65A70LAVT / V0000.09.60A.Q0707](../../65A70LAVT/V0000.09.60A.Q0707/README.md)
- The PFM `source`-as-root lane: [65A85QEVS / V0000.09.60A.Q0602](../../65A85QEVS/V0000.09.60A.Q0602/README.md)
- The FaaS write primitive on other builds: [100U7Q / V0000.09.60I.Q0813](../../100U7Q/V0000.09.60I.Q0813/README.md)
- Method catalogue: [EXPLOITS.md](../../../research/EXPLOITS.md)
- Publication policy: [DISCLOSURE.md](../../../DISCLOSURE.md)
