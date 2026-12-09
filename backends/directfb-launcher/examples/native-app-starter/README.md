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
- **Custom tile icon + `runAs: "ui"`:** ships `icon.svg` (converted on the host
  to `FRA2` during `install-app`) and runs unprivileged as `uiUid` (`311`) with
  supervisor-probed hardware groups.

> **Kernel trap warning:** never call `open("/dev/fusion0")` + `close()`
> directly without `FUSION_ENTER` — MTK's `fusion_mtk` driver hits a kernel
> Oops on close and wedges DirectFB until reboot. Always let `libdirectfb` open
> `/dev/fusion0`.

## Build and install

```sh
# One-time: set up the Bootlin ARMv7 cross-toolchain if you haven't already
python3 backends/directfb-launcher/tv-runner/setup-arm-runtime.py \
  --output firmware/arm-runtime

# Cross-build and stage the package into firmware/directfb-launcher/examples/starter
python3 backends/directfb-launcher/examples/native-app-starter/build.py \
  --arm-runtime firmware/arm-runtime

# Sideload onto your rooted TV running Lane 4
python3 backends/directfb-launcher/tv-runner/install-standalone.py install-app \
  firmware/directfb-launcher/examples/starter \
  --host <tv-ip> --port <ssh-port> --key server/keys/tv_root_ed25519 \
  --known-hosts ~/.ssh/known_hosts --execute
```

Launch **Native Starter** from the Lane 4 Apps grid. Stdout/stderr land in
`<runtimeDir>/app-starter.log` and can be viewed directly on the TV via
**Home settings → Sideloaded apps → Native Starter → View last log**.

## Quick host compile check (no ARM toolchain required)

```sh
python3 backends/directfb-launcher/examples/native-app-starter/build.py \
  --cc cc --output /tmp/alvidaa-starter-host-check
```
