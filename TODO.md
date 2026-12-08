# TODO

Lightweight scratchpad for small loose ends not worth filing as an issue. Tracked bugs, roadmap items, and research tasks live in [GitHub Issues](https://github.com/carteakey/alvidaa/issues).

Rules that still apply: generated tables are never edited by hand (`./scripts/check.sh`), every TV state change needs a teardown path, and claims without a device observation stay labelled as unverified.

## Loose ends

- **VIDAA Homebrew Channel** (`tools/homebrew/` + `launcher/homebrew.html`):
  - Live TV trial of `homebrew.py install` / `status` / `uninstall` on `50A51HUV` (tile + `doom-fb`) and an SELinux-enforcing `--selinux` unit.
  - Prototype `alvidaa-ambilight` (`libcapture-screen` / `libHui` → downscaled RGB → HyperHDR/Hyperion/WLED over UDP; non-DRM sources only).
  - Package hardware-verified Moonlight ARMv7 build recipe alongside existing web tiles.
- **DirectFB launcher (Lane 4)** ([DIRECTFB-NATIVE-LAUNCHER.md](docs/launcher/DIRECTFB-NATIVE-LAUNCHER.md) / [FUTURE-WANTS.md](backends/directfb-launcher/FUTURE-WANTS.md)):
  - Parental PIN unlock/change (`PinConfirm` / `ChangePin` + writable `ParentalLock`) — kept gated pending a safe auth-verdict path (stock Settings escape hatch covers it for now).
  - Live second-SoC hardware validation (`MTK9655` / `MTK9618` `SystemUI`): `auto-systemui` `trial` (`/APPS/alvidaa/directfb` staging, `SystemUI` takeover, GPU, remote, catalog, Netflix/YouTube + Home return, reboot restore) is live-verified on `100U7SAU` `V02.09.50U.Q0311`; persistent boot hook, native sideloading under enforcing SELinux, and `MTK9618` remain pending.
