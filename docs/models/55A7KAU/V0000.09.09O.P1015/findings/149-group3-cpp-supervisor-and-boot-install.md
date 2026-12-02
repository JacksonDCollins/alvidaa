# Group 3: standalone C++ supervisor and safe boot-time install (2026-12-02)

Work on the 55A7KAU (`V0000.09.09O.P1015`) DirectFB native launcher.

> **Verification boundary:** All Group 3 code, ARMv7 cross-compilation, ABI
> checks, and offline host integration tests are complete and passing. **Live
> TV execution and cold-boot verification on 55A7KAU are intentionally deferred
> per owner request** (tracked in `TODO.md`). No TV operation was run for this
> change.

## Goal & privilege boundary

Replace the on-TV Node (`phoenix`) supervisor stack (`takeover.cjs`,
`restore-stock.cjs`, `native_service.cjs`, `native_catalog.cjs`,
`native_app_profile.cjs`, `native_app_message.cjs`, `native_plex_profile.cjs`,
`fmtv-guard.sh`) with a small standalone C++11 root supervisor binary
(`alvidaa-supervisor`), plus reversible boot-time install/uninstall tooling with
automatic fallback to stock `hisenseUI`.

The security boundary is unchanged:

- **UID 311 UI binary (`alvidaa-ui` / `native_replacement.cpp`)** stays
  unprivileged (`setgroups` `{3010, 3013, 3016}`, `setgid(311)`, `setuid(311)`,
  zero effective capabilities, `PR_SET_NO_NEW_PRIVS`,
  `PR_SET_PDEATHSIG(SIGKILL)`).
- **Root C++ supervisor (`alvidaa-supervisor`)** retains only privileged work:
  process baseline checks, reversible bind-mount override of
  `/opt/hisenseUI/startgui.sh`, reading UID-313 `/opt/webengine/configs/<id>_config.json`
  and metadata files (`O_RDONLY | O_NOFOLLOW | O_NONBLOCK` + stat invariance),
  app-launch/return brokerage over the existing FD `3/4/6/7/8/9/10` pipe
  contract, startup deadline monitoring, and stock `hisenseUI` restoration.
- Keeping the exact FD `3/4/6/7/8/9/10` contract avoids breaking `native_replacement.cpp`,
  existing host tests, or host-driven `*-trial.cjs` harnesses.

## C++11 supervisor (`backends/directfb-launcher/supervisor/`)

- **`sha256.hpp`**: self-contained FIPS 180-4 SHA-256 (zero OpenSSL or dynamic
  crypto library dependency) with `O_NOFOLLOW` + stat-invariant file hashing.
- **`hex_json.hpp`**: strict UTF-8 / lowercase-hex codecs, `picojson.h` wrapper,
  strict model object decoder (matching `native_service.cjs::decode`, rejecting
  escapes, duplicate keys, and unknown schemas), and stat-invariant
  `read_file_checked`.
- **`app_profile.hpp`**: C++11 port of `native_app_profile.cjs`,
  `native_plex_profile.cjs`, and `native_app_message.cjs` (engine table `93..102`,
  `NON_BROWSER_IDS`, `NATIVE_FAMILIES` `1,2,3,38,193,2105`, shadow absence
  checks, UID `{0, 313}` non-writable config verification, P1015 SHA-256 pins,
  ads cache reader/reply builder, Exit/Home key envelopes, `exit-profile`, and
  `stoppedRoute`).
- **`catalog.hpp`**: C++11 port of `native_catalog.cjs` — reads `AllAppsData`,
  optional `Appinfo.json` / `brugerInfo.json` / `lockedAppsData` /
  `hotelLockedApp.txt` with stat invariance, merges `launchable` / `locked` /
  `iconKey` markers, and publishes `catalog.json` atomically (`O_EXCL` temp +
  `fchmod(0444)` + `fsync` + `rename`).
- **`broker.hpp`**: C++11 port of `native_service.cjs` (`NativeBroker`) —
  complete `prepare -> baseline -> launch -> activation -> wait-return` state
  machine, private ads reply queue, Exit/Home return, 1000 ms state-based
  settle self-return with up to 4 retries, native status-ID learning (e.g.
  YouTube `"Youtube"`), multi-generation continuation, `source:` generation
  isolation, and fail-closed `cancel\n`.
- **`process_guard.hpp` & `supervisor_main.cpp`**:
  - CLI modes: `--run`, `--restore`, `--status`, `--self-check`.
  - **Reversible override:** bind-mounts a tmpfs `exit 0` stub over
    `/opt/hisenseUI/startgui.sh` via `mount(..., MS_BIND, ...)` (never writes
    to `/opt` or flash), verifies `dev`/`ino` before `umount2`, and verifies
    original `startgui.sh` SHA-256 after unmount.
  - **Independent forked watchdog:** forked before mounting or stopping stock
    `hisenseUI`. Monitors parent pipe EOF and `/proc/<parent>` identity; if the
    supervisor dies unexpectedly (e.g. `SIGKILL`/OOM) before `DISARM\n`, the
    watchdog kills the verified UI child, unmounts the override, restores stock
    `hisenseUI` (waiting for APM respawn or single-claim
    `/usr/local/bin/secure_exec hisenseUI /opt/hisenseUI/startgui.sh`), and
    writes a boot-scoped fallback marker.
  - **Startup deadline & boot-loop guard:** requires `first-frame` within
    `--first-frame-timeout-ms` (default 20 s). On timeout, unexpected UI exit,
    or fatal broker error, restores stock `hisenseUI` and writes
    `<boot-state>/fallback.json` keyed by `/proc/sys/kernel/random/boot_id`. Any
    subsequent `--run` on the same `boot_id` exits 0 immediately
    (`fallback-active-for-boot`), leaving stock `hisenseUI` running and
    preventing boot loops. Clean stops (`SIGTERM`, `SIGINT`, or `--stop-file`)
    restore stock without marking a failure.

## ARMv7 build & ABI receipt (`build-fmtv.py --supervisor`)

Built with the pinned Buildroot ARMv7 toolchain (`-std=gnu++11 -O2 -fPIE -Wall -Wextra -Werror`,
`local.map`, `-Wl,-z,relro,-z,now`):

- **Binary size:** `245,708` bytes (~240 KiB) vs ~20+ MiB RSS for Node (`phoenix`).
- **`check_cxx_abi.py`:** `compatible` against pinned TV `libstdc++.so.6`
  (`GLIBCXX_3.4.21` max).
- **`check_glibc_versions`:** `GLIBC_2.4`, `GLIBC_2.17`, `GLIBC_2.28`
  (<= `GLIBC_2.30`).
- **`DT_NEEDED`:** `libpthread.so.0`, `libstdc++.so.6`, `libm.so.6`,
  `libgcc_s.so.1`, `libc.so.6` only (zero vendor graphics/OpenSSL/Node libs).

## Safe boot-time install & rollback (`tv-runner/`)

- **`alvidaa-directfb-boot.sh`**: installed at `/var/local/alvidaa/directfb/boot.sh`.
  Checks `enabled` / `disabled` kill-switches first, waits (bounded up to 90 s)
  for `/proc/uptime >= 15` and all 4 stock services (`systemserver`, `tvmain`,
  `app_man`, `hisenseUI`), then `exec`s `alvidaa-supervisor --run` in the
  background (logs to `/dev/shm` so flash is not worn). Any missed precondition
  exits 0 cleanly, leaving stock untouched.
- **`alvidaa-directfb-hook.sh`**: delimited `# BEGIN ALVIDAA_DIRECTFB_LAUNCHER_V1`
  ... `# END ALVIDAA_DIRECTFB_LAUNCHER_V1` background hook fragment matching
  the `tools/launcher-host/native-feed-boot.sh` pattern.
- **`install-standalone.py`**:
  - Loads `tools/launcher-host/never-touch.json` and runs its entire `selfTest`
    matrix at startup; every target TV path is checked through
    `NeverTouchGuard.assert_allowed()` before any write.
  - Verifies both `alvidaa-ui` and `alvidaa-supervisor` `build.json` SHA-256
    and `cxxAbi` receipts before staging.
  - Subcommands: `plan` (read-only), `install`, `status`, `disable`, `enable`,
    `uninstall`.
  - Live TV operations require explicit `--execute` (dry-run by default);
    `--local-root <dir>` supports full offline staging and testing.
  - Optional `--hook-script` or `--ipk-path` patching validates syntax with
    `sh -n`, takes a once-only SHA-256-recorded backup (`backup/hook.orig`),
    and restores the original file byte-for-byte on `uninstall` (plus optional
    `--keep-prefs` preservation of `state/alvidaa-prefs.json`).
  - **Storage note for future live install:** `install-standalone.py plan`
    measured `49,751,555` bytes (~47.4 MiB) for UI + supervisor + default
    `prepareAssets` bundle (dominated by static raster/wallpaper assets). Verify
    `/var/local` free space satisfies `totalBytes + 32 MiB` reserve before any
    live `--execute` install.

## Offline test results

- `test_supervisor_broker.py`: SHA-256 vectors + `O_NOFOLLOW`, strict model
  decoding, `BrowserApps` resolution/shadow/native families, `NativeCatalog`
  atomic publish, `NativeBroker` Plex + YouTube state-settle + retry + browser
  app + fail-closed lifecycles.
- `test_supervisor_lifecycle.py`: 5 end-to-end tests against the compiled
  `alvidaa-supervisor` binary covering `--self-check`/`--status`, happy path +
  FD `3/4/6/7/8/9/10` + clean stop-file restore, `first-frame-timeout` +
  same-boot crash-loop refusal, mid-session UI crash fallback, and independent
  watchdog recovery after `SIGKILL` of the supervisor.
- `test_install_standalone.py`: 5 tests covering `never-touch.json` refusals
  and `..` traversal defense, `--execute` gate, full `plan -> install -> status
  -> disable -> enable -> uninstall` with byte-for-byte shell and IPK rollback,
  `--keep-prefs`, and `alvidaa-directfb-boot.sh` kill-switches.
