# Finding 02 — kilby debug boot hook: persistent root via `/OAD/start-kilby.sh`

Device: VS1140FE2_0407 / V0000.09.09R.Q0107 (NT72690, U09.09, brand tve). Live-verified 2026-12-06.

## The mechanism

The stock boot script `/usr/local/scripts/init_kilby.sh` (read-only squashfs)
contains a debug hook:

```
kilbyDebug=1

if [ $kilbyDebug -eq 0 ] || [ ! -f /OAD/start-kilby.sh ]; then
    /usr/local/scripts/start-kilby.sh
else
    /OAD/start-kilby.sh
fi
```

Because `kilbyDebug` is hardcoded to **1** in the released firmware, the
condition reduces to: **if `/OAD/start-kilby.sh` exists, run it instead of the
stock boot script**.

## Why this is persistent

- `/OAD/` is a symlink to `/vddt`, which is `mmcblk0p40` — an **ext4
  read-write** partition.
- The root filesystem is **squashfs read-only** (`/dev/root / squashfs ro`),
  so `/etc/init.d/` and `/usr/local/scripts/` cannot be modified.
- But `/OAD/` (and `/mtd_rwarea/`, `/var/local/`, `/APPS/`) are writable and
  survive reboots and power cycles.

A file placed at `/OAD/start-kilby.sh` is therefore **persistent across
reboots** — it runs as root on every boot before the TV's services start.

## What was measured

| Claim | Evidence |
| --- | --- |
| `kilbyDebug=1` in released firmware | read from `/usr/local/scripts/init_kilby.sh` via root command |
| `/OAD/` writable and persistent | file created there survives reboot; `mount` shows `/vddt` as ext4 rw on mmcblk0p40 |
| boot hook executes as root | boot log entries in `/var/local/vidaa-root.log` show timestamps from three separate boots |
| hook can disable SELinux | `getenforce` returns `Permissive` after boot with the hook |
| hook can restore FaaS modules | modules backed up to `/mtd_rwarea/` and restored on boot from there |
| normal boot continues after hook | hook calls `exec /usr/local/scripts/start-kilby.sh` at the end; TV services start normally |

**Boot log evidence (three reboots):**

```
Thu Jan  1 01:00:04 CET 1970 vidaa-root-persist ok
Thu Jan  1 01:00:06 CET 1970 vidaa-root-persist ok
Thu Jan  1 01:00:10 CET 1970 vidaa-root-persist ok
```

(Timestamps reset to epoch because NTP has not run yet at boot time.)

## The partition layout (relevant writable mounts)

| Mount | Device | Type | Purpose |
| --- | --- | --- | --- |
| `/APPS` | mmcblk0p39 | ext4 rw | packages, FaaS modules |
| `/var/local` | mmcblk0p34 | ext4 rw | local data, logs |
| `/vddt` (`/OAD`) | mmcblk0p40 | ext4 rw | OTA staging, **boot hook** |
| `/mtd_rwarea` | mmcblk0p20 | ext4 rw | persistent config, **module backup** |
| `/var/tvservice` | mmcblk0p30 | ext4 rw | TV service data |

## Teardown

**To restore to stock:** `rm /OAD/start-kilby.sh`. The `init_kilby.sh` script
then falls through to the stock path (`kilbyDebug=1` but file absent → runs
`/usr/local/scripts/start-kilby.sh` directly). No other partition changes are
needed for the boot hook itself — the FaaS modules and backup directory are
separate cleanup items documented in the guide README.

## Comparison with other persistence mechanisms

The MTK9618 builds use a **writable-service boot hook** — a module in `/APPS`
that the existing service layer picks up. This NT72690 build has a simpler,
more direct hook: a **vendor debug flag** (`kilbyDebug=1`) left enabled in the
release firmware, combined with a writable partition at the expected path. The
hook runs earlier in the boot sequence (before services start) and as root,
making it more direct than the service-layer approach.

## Withheld

The exact boot-hook script content — working payload per
[DISCLOSURE.md](../../../../DISCLOSURE.md).
