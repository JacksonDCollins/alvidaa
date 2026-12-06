# Finding 01 — superwatch commands 52/54/56/58: unquoted shell composition via knode FaaS

Device: VS1140FE2_0407 / V0000.09.09R.Q0107 (NT72690, U09.09, brand tve). Live-verified 2026-12-06.

## The socket

- `/var/run/superwatch_socket` — the daemon (`superwatch_server`, PID 628)
  runs as root and accepts connections from `knode` (uid 314).
- `knode` (`/usr/local/bin/knode -m node -d`, PID 626) runs as uid 314 with
  SELinux context `system_u:system_r:kernel_t`. It has access to Node.js
  `net` module and can connect to Unix domain sockets.
- Frame: `uint32le length`, then `"<SID>:<commandId>:<SID>;<arg>;"`.

## The commands

All 100 command IDs (1–100) were probed from knode. Four accept the connection
and return status 0 while passing the argument through a shell:

| ID | Class name (from binary strings) | Behaviour |
| --- | --- | --- |
| 52 | `RunIpkClearBackupCommand` | returns 0, arg passed to shell |
| 54 | `RunIpkUninstallCommand` | returns 0, arg passed to shell |
| 56 | `RunRecreateSoftlinkCommand` | returns 0, arg passed to shell |
| 58 | `RunIpkInstallCommand` | returns 0, arg passed to shell |

All other IDs either closed the connection, returned non-zero, or timed out.

## The injection

The daemon builds a shell command from the caller-supplied argument **without
quoting or validation**. A `$( ... )` in the argument field is therefore
evaluated by `/bin/sh` as root. The `;` character cannot be used as a shell
separator because it is consumed by the wire protocol's own delimiter — but
`$()` subshell substitution and backtick substitution both work, and `\n` can
separate commands.

## What was measured

| Claim | Evidence |
| --- | --- |
| uid 314 (knode) can connect to the UDS | `net.createConnection` succeeds, server responds |
| all four commands accept crafted args | probed individually, all return 0 |
| root confirmed | output of injected command redirected to file; content read back shows `uid=0(root) gid=0(root)` |
| `/etc/shadow` readable | read back via root command confirms shadow access |
| writable partitions reachable | files created in `/var/local`, `/OAD`, `/mtd_rwarea` confirmed present |
| SELinux was enforcing before disable | `getenforce` returned `Enforcing` before `echo 0 > /sys/fs/selinux/enforce`; `Permissive` after |

## The access path (architecture level)

1. A page served from the LAN is loaded in the TV browser.
2. `HiUtils_createRequest` `fileWrite` drops a knode-compatible JS module to
   the FaaS directory via path traversal from `/APPS/`.
3. An HTTP POST to `localhost:9009/function/basic/fetch/<module>` triggers the
   module. The module uses `net.createConnection` to reach the superwatch
   socket and sends a frame with a crafted argument containing a `$()` shell
   substitution.
4. The daemon executes the composed command as root.

This is the same **unquoted shell composition** class as the MTK9618 chains
but on a different SoC with different command IDs. On the MTK9618 builds the
injection typically uses command 55 (`RunIpkRestoreCommand`) or 53/54
(install/uninstall); here it is 52/54/56/58 — four commands, all injectable.

## Withheld

The exact FaaS module code, the superwatch frame payloads, and the precise
injection strings — working payloads per
[DISCLOSURE.md](../../../../DISCLOSURE.md).
