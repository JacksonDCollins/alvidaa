# 55U61KEVS V0000.07.50T.N1222 — modding notes

## What was changed (all additive, all on rw partitions)

- **Root:** a key-only static ARMv7 Dropbear 2022.83 on `:8008`, staged under
  `/APPS/.re_sshd/` (server, key generator, ed25519 host key, owner-only
  `authorized_keys` for the root home and the uid-314 fallback home).
  `/APPS/shell` contains `/bin/sh` (the patched `/etc/shells` lookup).
- **Boot hook:** `/var/local/otaTest.sh` is a **symlink** to an executable
  script under `/APPS`. `rc.local` (root) runs it every boot; the symlink
  resolves onto the exec `/APPS` mount, past the `/var/local` `noexec`.
- **Firewall:** one 8008 ACCEPT at the head of `INPUT` and
  `FIREWALL_IN_EULAON` (iptables is RAM-only; the hook re-applies every 30 s).
- **OTA:** the hook carries a best-effort in-kernel freeze (OTA/upgrade/auth
  hosts + DoH); the durable freeze is the launcher `tvfw`/AdGuard lane.

The read-only rootfs (`/`, `/application`), `/OAD` staging and verified boot are
never written. No package is installed and no serviceList entry is added — the
package/superwatch lane does not exist on this build.

## Root-home ownership (the one trap that mattered)

Dropbear refuses a root home that is not owned by root. The staging step runs
as uid 314, so `/APPS/.re_sshd/root_home` is created 314:314; `mkdir -p` and
`cp -f` do not change ownership. The first boot failed exactly there:

```
/APPS/.re_sshd/root_home must be owned by user or root, and not writable by group or others
```

The hook now does `chown -R root:root "$D/root_home"` (the fallback `home`
stays 314:314). After that, key-only root login works.

## Firewall behaviour

`/etc/iptables/iptables.conf` only drops TCP `0:1023`; the effective filter is
the vendor `FIREWALL_IN_EULAON` chain (allow MQTT 36669, ICMP, loopback and a
fixed list; final `-j DROP`). The chain is empty at rc.local time and the
vendor repopulates it later, so the hook re-applies the 8008 ACCEPT every 30 s.
The boot-time listing did not show the insert; the verified live rule came
from the vendor `/basic/bin/iptables/iptables` (1.6.0) with `-w`, re-applied
every 30 s. Use `-w` to wait for the xtables lock, and verify with
`iptables -S` after boot.

## Teardown (idempotent, failure-safe)

Run as root; keep the kill last if you still want the session:

```sh
kill "$(cat /tmp/dropbear.pid)" 2>/dev/null
rm -f /var/local/otaTest.sh
rm -rf /APPS/.re_sshd
rm -f /APPS/shell
/basic/bin/iptables/iptables -D INPUT -p tcp --dport 8008 -j ACCEPT 2>/dev/null
/basic/bin/iptables/iptables -D FIREWALL_IN_EULAON -p tcp --dport 8008 -j ACCEPT 2>/dev/null
```

Remove any staging helper written to `/APPS/phoenix/faas/`. Before the first
root boot, deleting the symlink through the uid-314 FaaS primitive disarms the
hook without a reboot. Residual: a 40-byte `/var/local/.alvidaa_probe` marker
from the earlier recon session (inert; gone with a factory reset or `rm`).

## Re-arm after a crash or a manual kill

The hook runs on every boot, so a cold boot re-arms Dropbear. Without a reboot,
re-running the hook as root restarts it. A `disabled` file in
`/APPS/.re_sshd/` keeps the hook inert if one is placed there.

## Caveats measured after root

- **PATH:** the root shell gets `/usr/sbin:/usr/bin:/sbin:/bin`; `id`, `uname`,
  `tail` and `tty` are absent. Use `/usr/local/bin/busybox` for applets.
- **PTY:** root can allocate a PTY (`/dev/ptmx` is `0660 root:509`; root has
  `CAP_DAC_OVERRIDE`). A uid-314 service would need `chmod 666` on
  `/dev/ptmx` and `/dev/pts/ptmx`, as the U09.62 sibling did.
- **OTA:** `/OAD/AppUpgradeSwitch.json` is a 10-byte file containing
  `/dev/null`; do not treat that as a guarantee. Apply the durable freeze.
- **Root shell:** the stock `/etc/passwd` root shell is the USB-key gate
  `/usr/local/scripts/rootlogin.sh`; the daemon's `fill_passwd` patch overrides
  it to `/bin/sh` for uid 0.
