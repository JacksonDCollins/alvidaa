# Native App Starter (Lane 4 Sideloading Example)

Minimal MIT-licensed C11 template for building a standalone ARMv7 native app
that installs and launches under alvidaa Lane 4 (`alvidaa-supervisor` +
`alvidaa-ui`).

## What it demonstrates

- **Clean-room DirectFB ABI:** includes [`dfb_abi/include/directfb.h`](../../dfb_abi/include/directfb.h)
  and loads `libdirectfb-1.4.so.0` at runtime with `dlopen` (no vendor headers
  or link-time `.so` stubs).
- **Required slave-process DirectFB flags:** `session=0`, `force-slave`,
  `no-init-layer`, `no-sighandler` — joins the TV's existing Fusion session on
  layer `1` (`1920x1080`, `DSPF_ARGB`) without disturbing video/system services
  or stealing `SIGTERM`.
- **Remote input + clean exit:** moves an on-screen tile with arrow keys, plays
  a short optional ALSA chime via `dlopen("libasound.so.2")` on `OK`, and exits
  cleanly on `Back`/`Home`/`SIGTERM` so Lane 4 resumes immediately.
- **Remote input on every model:** keys are read straight from the Linux input
  devices (`/dev/input/event*` with arrow and OK keys, such as the IR receiver,
  a Bluetooth remote or a USB keyboard). This works on every TV tested so far;
  DirectFB key events do not: on `100U7SAU` (MTK9655) the TV's app manager sends
  remote keys only to the app it has focused, which stays the launcher UI, so a
  sideloaded app receives none through DirectFB. The devices are read without
  `EVIOCGRAB`, so the supervisor's double-`Home` kill switch keeps working. A
  remote that disconnects is picked up again when it comes back, and one press
  reported by two devices counts once. Set `"env": {"STARTER_TRACE_KEYS": "1"}`
  in `app.json` to log every key and the device it came from.
- **Custom tile icon + `runAs: "ui"`:** ships pre-rendered `icon.png` (converted
  on the host to `FRA2` during install with zero external dependencies — no
  `rsvg-convert` or Pillow required, including on Windows) and runs unprivileged
  as `uiUid` (`311`) with supervisor-probed hardware groups.
- **Persistent writable `HOME` (`app-data`):** the app bundle in
  `/APPS/alvidaa/apps/<id>/` is root-owned read-only, while the supervisor sets
  `HOME`, `XDG_CONFIG_HOME`, `XDG_DATA_HOME`, `XDG_CACHE_HOME`, and
  `ALVIDAA_APP_DATA` to a persistent `311:311` (`0700`) directory at
  `/APPS/alvidaa/app-data/<id>/`. Save files and configs written under `$HOME`
  survive app upgrades and reinstalls.

> **Kernel trap warning:** never call `open("/dev/fusion0")` + `close()`
> directly without `FUSION_ENTER` — MTK's `fusion_mtk` driver hits a kernel
> Oops on close and wedges DirectFB until reboot. Always let `libdirectfb` open
> `/dev/fusion0`.

> **Remote input (`EVIOCGRAB`) vs double-Home kill-switch:** the supervisor
> watches the TV's IR `/dev/input/event*` device for a double-`KEY_HOMEPAGE`
> press to force-return to Lane 4 if an app hangs. If your native app opens the
> IR event device directly with `EVIOCGRAB` (e.g. to stop stock services from
> seeing keys), the kernel delivers events exclusively to your process and the
> supervisor's double-Home watcher will not see them. Prefer reading without
> `EVIOCGRAB` — or, if you must grab the device, bind an in-app exit shortcut
> (such as long-press Back/Menu or a dedicated combo) and handle `SIGTERM`
> cleanly so the user always has an exit path.

## Build and install

```sh
# One-time: set up the Bootlin ARMv7 cross-toolchain if you haven't already
python3 backends/directfb-launcher/tv-runner/setup-arm-runtime.py \
  --output firmware/arm-runtime

# Cross-build and stage the package into firmware/directfb-launcher/examples/starter
python3 backends/directfb-launcher/examples/native-app-starter/build.py \
  --arm-runtime firmware/arm-runtime

# Sideload onto your rooted TV running Lane 4 (installs to /APPS/alvidaa/apps/starter)
python3 backends/directfb-launcher/tv-runner/install-standalone.py install-app \
  firmware/directfb-launcher/examples/starter \
  --host <tv-ip> --port <ssh-port> --key server/keys/tv_root_ed25519 \
  --known-hosts ~/.ssh/known_hosts --execute

# Or install through the Homebrew CLI (tracks a receipt + teardown script)
python3 tools/homebrew/homebrew.py install native-starter \
  --artifact firmware/directfb-launcher/examples/starter \
  --host <tv-ip> --port <ssh-port> --key server/keys/tv_root_ed25519 --execute
```

Launch **Native Starter** from the Lane 4 Apps grid. Stdout/stderr land in
`<runtimeDir>/app-starter.log` and can be viewed directly on the TV via
**Home settings → Sideloaded apps → Native Starter → View last log**.

## Quick host compile check (no ARM toolchain required)

```sh
python3 backends/directfb-launcher/examples/native-app-starter/build.py \
  --cc cc --output /tmp/alvidaa-starter-host-check
```
