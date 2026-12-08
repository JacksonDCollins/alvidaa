# common/ — shared host helpers for u7q and ur9s

Shared host-side scripts and HTTP server logic extracted from
[`../u7q/`](../u7q/README.md) and [`../ur9s/`](../ur9s/README.md). Both model
trees keep thin wrappers at their original paths so existing commands and doc
links work unchanged.

## Layout

| Path | Contents |
|---|---|
| [`scripts/pair.sh`](scripts/pair.sh) | Pair this machine with the TV through a `sidee` checkout. |
| [`scripts/install.sh`](scripts/install.sh) | Build the model's IPK (`$MODEL_ROOT/scripts/make_installer.py`), populate `$MODEL_ROOT/web/pub/`, start `$MODEL_ROOT/web/server.py`, optionally launch a tile, and poll `$MODEL_ROOT/web/captures/`. |
| [`scripts/trigger.sh`](scripts/trigger.sh) | Start `$MODEL_ROOT/web/server.py`, optionally launch `trigger.html`, and poll `$MODEL_ROOT/web/captures/`. |
| [`scripts/launch_tile.py`](scripts/launch_tile.py) | Launch a tile over MQTT using the `sidee` session. |
| [`web/server.py`](web/server.py) | Shared LAN HTTP server (`make_handler` / `serve`), parameterized by each model's `web_dir` and `PAGES` route table. |

## What stays in `u7q/` and `ur9s/`

- **Model-specific artifacts and scripts**: `bin/`, `web/pub/`, `web/captures/`,
  `build_dropbear_a7k.sh`, `u7q` `*-u909.html`/`rearm.html`/`make_min_installer.py`,
  and `ur9s` SFTP/localization/quick-settings helpers.
- **Allowlisted legacy payload files (pending owner decision)**:
  `faas/sw2.js`, `web/install.html`, `web/trigger.html`, and
  `scripts/make_installer.py` currently remain in `tools/u7q/` and
  `tools/ur9s/` because `scripts/check-payloads.sh` rejects new tracked paths
  matching those patterns outside `scripts/payloads-legacy.allow`.
  - Real `make_installer.py` deltas in `ur9s` vs `u7q`: `Installed-Size: 4500`,
    bundled `sftp-server` + `sftp-srvr.sh`, `/APPS/.re_sshd/sh` profile wrapper
    in `postinst`, `dropbear.log` stderr redirect, and `echo "bash present"`
    newline fix.
  - Real `web/install.html` delta: `u7q` includes the `#137` `{ok, text}`
    `writeFile` fix; `ur9s` still has the older `indexOf("true")` check until
    the shared move is approved.
