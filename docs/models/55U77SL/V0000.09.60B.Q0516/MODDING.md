# 55U77SL V0000.09.60B.Q0516 — modding notes

## Root

- Static ARMv7 Dropbear 2022.83 (key-only, `DROPBEAR_SVR_PASSWORD_AUTH 0`), built with the `tools/ur9s/scripts/build_dropbear_a7k.sh` recipe.
- Installer: `tools/ur9s/scripts/make_installer.py --arch mtk9618`.
- Port `:8008` only — 22 / 2222 are filtered/dropped on this build.

## Native Home

- Model profile: `65a85qevs` (CHB path) — the app.js is byte-identical to 65A85QEVS / 09.60A.
- Variant: `free-my-tv-75u8qtuk` (`getAppList` contract).
- Switch script: `tools/launcher-host/switch-home-65a85qevs.sh`.

## Traps

- The postinst PATH has no `id`/`uname`/`tail` — use `/usr/local/bin/busybox`.
- `-s` is invalid in the key-only Dropbear build (no password auth compiled in).
- No `/OAD/AppUpgradeSwitch.json` on this build; `nightupdate.ini` ships with `dcm_update=0` (RUS stock).
