# 03 — Boot hook to root (noexec symlink)

**Label:** verified on the unit (2026-11-29), including a second cold boot.

## The property

`/var/local` is mounted `noexec`. `/etc/rc.d/rc.local` (root, every boot) does:

```sh
if [ -e /var/local/otaTest.sh ]; then
     chmod +x /var/local/otaTest.sh
     /var/local/otaTest.sh  &
fi
```

A **symlink** at `/var/local/otaTest.sh` pointing at a script on the exec
`/APPS` mount is resolved by the kernel before the `MNT_NOEXEC` check, so
`execve` succeeds and the target runs as **root**. The symlink is created by
the uid-314 FaaS primitive (findings/02); the target is an ordinary script on
`/APPS`.

This was tested directly: a `/var/local` symlink to an `/APPS` script was
executed as uid 314 and printed `symlink-exec-ok uid=314` — the same kernel
path rc.local uses, one uid lower.

## The hook's job

The target script is deliberately small and idempotent. It:

1. exits if a `disabled` file is present in `/APPS/.re_sshd/`;
2. writes `/APPS/shell` (`/bin/sh`) for the patched `/etc/shells` lookup;
3. copies the owner-only `authorized_keys` into the root home and the uid-314
   fallback home;
4. **chowns the root home to `root:root`** (see the trap below);
5. generates the ed25519 host key once;
6. opens 8008 at the head of `INPUT` and `FIREWALL_IN_EULAON` with the vendor
   `/basic/bin/iptables/iptables -w`, and re-applies every 30 s (the vendor
   repopulates the chain after rc.local; iptables is RAM-only);
7. starts key-only Dropbear (the hook backgrounds it and waits; rc.local
   backgrounds the hook) and logs the host key, listener, iptables state and
   daemon pid to `/APPS/.re_sshd/boot.log`.

Because rc.local runs it on every boot, this **is** the persistence: no
serviceList entry, no package, no re-arm.

## The trap: root-home ownership

The first boot ran the hook as root and opened the port, but Dropbear rejected
the key:

```
/APPS/.re_sshd/root_home must be owned by user or root, and not writable by group or others
```

The staging step ran as uid 314, so `root_home` was created `314:314`;
`mkdir -p` and `cp -f` do not change ownership. The fix is one line in the
hook: `chown -R root:root "$D/root_home"` (the fallback `home` stays 314:314).
The second cold boot logged `Pubkey auth succeeded for 'root'`.

## Verified root state

```
Uid:     0 0 0 0
Gid:     0 0 0 0
CapEff:  0000003fffffffff
CapBnd:  0000003fffffffff
```

- `Dropbear v2022.83`, key-only, `0.0.0.0:8008`, pid uid 0.
- PTY: `ssh -tt` allocated a terminal (`stty size` answered, `PTY_OK`).
- `iptables -S INPUT` and `-S FIREWALL_IN_EULAON` both show
  `-p tcp --dport 8008 -j ACCEPT` at the head; the EULA chain's default is
  `DROP` after a fixed allowlist (MQTT 36669, ICMP, loopback, and a port list).
- `/APPS/.re_sshd/root_home` is `root:root`; `/var/local/otaTest.sh` is the
  symlink; `/APPS/shell` is `/bin/sh`.
- A second cold boot re-ran the hook and root login worked again.

## Post-root caveats

- **PATH** is `/usr/sbin:/usr/bin:/sbin:/bin`; `id`, `uname`, `tail` and `tty`
  are absent. `/usr/local/bin/busybox` supplies the applets.
- **`/dev/ptmx`** is `0660 root:509` and `/dev/pts/ptmx` is `000`; root works
  through `CAP_DAC_OVERRIDE`. A uid-314 service would need the `chmod 666`
  step the U09.62 sibling used.
- **OTA**: `/OAD/AppUpgradeSwitch.json` is a 10-byte file containing
  `/dev/null`; the durable freeze is still an open item.
- **The firewall chain is repopulated** after rc.local; the hook's 30 s
  re-apply is what keeps 8008 open.

## The PFM alternative

The FaaS primitive also supplies `fs.mkdirSync` as uid 314, so the PFM lane is
no longer blocked: `/var/local/pfmParse/PFMCheck` is `source`d as root by
`init_kilby.rc` when `/var/local/DebugPowerup` exists. It was not armed on this
unit — the symlink lane is smaller and does not self-clean. It remains a
fallback for a build where the symlink route is unavailable.
