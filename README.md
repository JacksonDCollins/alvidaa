# alvidaa

**Replace the ad-filled VIDAA home screen with your own.** A clock, your HDMI
inputs, your real apps — nothing sponsored, nothing recommended, running on a
Hisense TV you own.

![The alvidaa launcher live on a Hisense VIDAA TV: a clock, HDMI inputs with
live signal, and real app icons — captured from the TV itself](docs/img/launcher-home.png)

Every Hisense VIDAA TV boots to the same thing: sponsored tiles, an app store
you never open, "recommendations" for services you don't pay for. alvidaa gives
you a home screen that is only what you put on it, installed by the TV itself
through its own APIs, and designed so every step can be undone.

**Read it as a site:** <https://carteakey.github.io/alvidaa/>

---

## What you get

- A full-screen home: **clock, your HDMI inputs** (with live-signal detection
  and auto-focus), and **your real apps** as tiles. No ads, no store, no feed.
- **Installs itself** as a native "Home" app through VIDAA's own web-app APIs.
- **Reversible by design** — uninstall the app or stop the server and the stock
  home returns. Nothing is flashed; verified boot stays untouched.
- Runs **entirely on your LAN**, on a TV you own, over the same control channel
  the official Hisense remote app uses.

## What works, and what it doesn't

Set expectations before you install — especially if your reason for installing
is a cleaner, calmer screen for the family.

**Still works, untouched:**

| | |
| --- | --- |
| **Netflix and every other app** | They open exactly as before. alvidaa only replaces the *home screen*; app tiles come from the TV's own catalogue and launch over the normal channel. |
| **Live TV, HDMI inputs, Settings** | All native functions stay. The remote works as usual; keys `1`–`9` become tile shortcuts. |
| **Going back** | Uninstall the Home app (Lane 1) or flip the kill-switch (Lane 2) and the stock launcher is back. |

**What it does *not* do — read this:**

- **It is not a content filter or parental control.** alvidaa removes the
  sponsored tiles and recommendations *on the home screen* — the billboard you
  see every time the TV turns on. It does **not** filter ads or content *inside*
  apps (Netflix, YouTube and the rest show whatever they show). If you need
  in-app content controls, use each app's own parental settings.
- **Ads and telemetry at the network level** are a separate job. Pair alvidaa
  with **DNS blocking** on your router to stop the TV phoning home; see
  [Configure & harden](#configure--harden).
- **Lane 1 shows the stock home for about a second** before the launcher takes
  over, and needs an always-on box (a Pi or spare PC) to stay up. The rooted
  Lane 2 removes both limits.

## Two ways to run it

| | **Lane 1 — launcher (recommended)** | **Lane 2 — native on-TV (advanced)** |
| --- | --- | --- |
| **Root needed** | No | Yes |
| **Needs** | Paired TV + a small always-on box (Pi/PC) | A root hook on the TV |
| **Reversible** | Uninstall the app / stop the server | Kill-switch; backups kept on-device |
| **Works on** | This VIDAA generation broadly (see matrix) | Model- and firmware-specific |
| **Status** | Safe, the 90% path | The 2.0 end state; root path is being patched by the vendor |

**Start with Lane 1.** It needs no root and is fully reversible. Lane 2 turns
the TV into a standalone appliance but requires the model-specific root chain —
most people never need it. Details: [the two lanes](docs/launcher/LANES.md).

```
LANE 1 — external server (no root)          the box stays up for you

┌─────────────┐   WebSocket    ┌──────────────────┐  MQTT/TLS 36669  ┌─────────┐
│ TV browser  │ ◄────────────► │ server (Pi / PC) │ ◄──────────────► │ VIDAA   │
│ canvas page │   JSON pushes  │ config + watcher │  RemoteNow ctrl  │ TV      │
└─────────────┘                └──────────────────┘                  └─────────┘

LANE 2 — native on-TV (rooted)              no external box; the TV serves itself

┌─────────────┐   WebSocket    ┌──────────────────┐   loopback MQTT  ┌─────────┐
│ TV browser  │ ◄────────────► │ on-TV bridge     │ ◄──────────────► │ same    │
│ canvas page │   JSON pushes  │ 127.0.0.1:8770   │  127.0.0.1:36669 │ TV      │
└─────────────┘                └──────────────────┘                  └─────────┘
```

## Quickstart — Lane 1

You need the VIDAA client certificate (extracted from the official app), then
you pair, serve, and install. About ten minutes.

**1. Extract the 2024 client certificate.** Unzip
`res/raw/client_mobile_android.p12` from the VIDAA Smart TV APK, then:

```sh
openssl pkcs12 -legacy -in client_mobile_android.p12 \
  -passin pass:186e990688070325a1c4b0ce275d2388 \
  -clcerts -nokeys -out server/keys/vidaa_cert.pem
openssl pkcs12 -legacy -in client_mobile_android.p12 \
  -passin pass:186e990688070325a1c4b0ce275d2388 \
  -nocerts -nodes -out server/keys/vidaa_key.pem
```

> The full story of why this cert exists:
> [findings 01 — the MQTT bridge](docs/models/50A51HUV/09.01O.P0813/findings/01-mqtt-bridge.md).

**2. Pair with the TV.** It shows a 4-digit code; type it when asked.

```sh
cd server && python3 -m venv venv && ./venv/bin/pip install paho-mqtt
TV_MAC=<tv-wifi-mac> ./venv/bin/python pair.py <tv-ip>
```

**3. Serve the launcher.**

```sh
./venv/bin/python vidaa_server.py <tv-ip> 8765
```

**4. Install it on the TV.** Open the TV browser →
`http://<server-ip>:8765/` → **+ INSTALL AS APP** → OK → restart the TV →
open **Home**.

For an always-on deployment (systemd on a Pi), see
[DEPLOY.md](docs/launcher/DEPLOY.md). **One server per TV** — the paired MQTT
identity is exclusive, and two servers kick each other off the broker.

## Configure & harden

`server/config.json` is read live — edit it and the launcher updates:

- **`only` / `hidden` / `rename`** — show just the apps you want, hide the rest,
  rename tiles.
- **`autoSwitch: true`** — jump straight to a single active HDMI input on boot.
- **`watcher`** — the poll that bounces the TV back to your Home screen.

The launcher renders at 1080p (`?540p` fallback), caches tiles for an instant
cold paint, and binds remote keys `1`–`9` as hotkeys.

**For the ad/telemetry side of privacy**, block VIDAA's telemetry and ad
endpoints at your router's DNS. The launcher removes the home-screen billboard;
DNS blocking stops the data going out. Context and endpoint notes live in
[the project story](docs/project/STORY.md) and
[SECURITY.md](SECURITY.md).

## Compatibility

Model / firmware / launcher / root / who. The full table with every field is in
[TESTED-MODELS.md](docs/research/TESTED-MODELS.md); both regenerate from
[`inventory.json`](docs/research/inventory.json).

<!-- INVENTORY:START -->
| Model | Firmware | Launcher | Root | Tested by |
| --- | --- | --- | --- | --- |
| 50A51HUV | 09.01O.P0813 | working | achieved | [@carteakey](https://github.com/carteakey) |
| 55S7NEVS | 09.60X.Q0609 (2026-06) | untested | achieved | [u/possibly_matt](https://reddit.com/user/possibly_matt) |
| 55A60LEVS | 09.60V.Q0612 (2026-07 EU_A) | untested | blocked-at-fileWrite | [u/Affectionate-End-601](https://reddit.com/user/Affectionate-End-601) |
| 43A60LEVS | 09.60V.Q0612 (2026-07) | untested | untested | [u/Wing-Tsit-Chong](https://reddit.com/user/Wing-Tsit-Chong) |
| ? | 09.60V.Q0612 (build date unconfirmed) | untested | untested | [u/____dls](https://reddit.com/user/____dls) |
| 65U8HAU | V0000.06.29X.P0813 (AU) | working | blocked-at-origin-gate | [@MewX](https://github.com/MewX) |
| 65U7H | V0000.06.29X.P0813 (IN) | untested | not achieved | [u/pavanjadhaw](https://reddit.com/user/pavanjadhaw) |
| HE40E5600FFWTS | V0100.01.00A.N0410 | custom-UI templates shipped | achieved | [@oOHiyoriOo](https://github.com/oOHiyoriOo) |
| 100U7Q | V0000.09.60I.Q0813 | untested | achieved | [@oOHiyoriOo](https://github.com/oOHiyoriOo) |
| 75UR9S | V0000.09.60W.Q0624 | untested | achieved | [@EvzenP](https://github.com/EvzenP) |
| 43E7DS | 09.60W.Q0612 (EU_A) | working | achieved | [@ryjr2ddznn-lab](https://github.com/ryjr2ddznn-lab) |
| 50A6Q | V0000.09.61B.Q0721 | untested | achieved | [@aadnaane](https://github.com/aadnaane) |
| 55A7KAU | V0000.09.09O.P1015 | working | achieved + boot-persistent | @owner (this session) |
| 75U8QTUK | V0000.09.60I.Q0813 (UK) | working | ACHIEVED 2026-11-06 | [@kingpandacc](https://github.com/kingpandacc) |
| 43A5LE | V0000.09.60A.Q0707 | working | untested | [@antmagl](https://github.com/antmagl) |
| 43A5FE | V0010.09.09A.P0930 | working | achieved | @community |
<!-- INVENTORY:END -->

**Report yours by PR, not issue** — add a firmware entry to
[inventory.json](docs/research/inventory.json) (the single source of truth) and
run `scripts/gen-inventory.py`; every table in the repo regenerates from it. A
report without a model and firmware string stays in
[TESTED-MODELS.md](docs/research/TESTED-MODELS.md) until someone fills the gaps —
that is the entry bar, not a judgement on the report.

## Root research (advanced — own-TV only)

Beyond the launcher, this repo documents the first publicly recorded root path
for 2024+ VIDAA firmware: a browser-exposed file bridge, a sandbox escape found
by reading an errno, a production boot hook, and a key-only SSH shell — **no
hardware, no flashed partitions, verified boot still green.**

Root is **model- and firmware-specific**: the chain that works on a 50A51HUV
does nothing on a 100U7Q. If you go here, start at [docs/models/](docs/models/),
match your model **and** firmware string exactly, read that guide end to end,
and read [SECURITY.md](SECURITY.md) first. The recon probe
([launcher/recon.html](launcher/recon.html)) includes write probes and a
hook-install action — inspect it before use; installing the hook changes your
TV's boot behaviour.

The reference chain, stage by stage:
[the 50A51HUV guide](docs/models/50A51HUV/09.01O.P0813/README.md).

## Security & disclosure

The weaknesses behind the root path were reported to Hisense/VIDAA Product
Security on 2026-10-29 and logged as **`VIDAA-PSIRT-2026-005`**. The vendor
considers the root path already fixed on most devices, with OTA fixes landing
for the rest; the MQTT authentication issue is under investigation. This repo
stays public because the material was already public and mirrored before the
report.

Accepting Hisense's OTA fixes means giving up root; keeping root means declining
those patches. Both are defensible — choose deliberately. Full stance:
[SECURITY.md](SECURITY.md) · what is and isn't published:
[DISCLOSURE.md](docs/DISCLOSURE.md).

Everything here is for a TV **you own**, LAN-local, with no DRM circumvention.
Device keys and tokens live in `server/keys/` (gitignored) — never commit them.

## Docs

| Doc | What it is |
| --- | --- |
| [docs/](docs/README.md) | The full map — every guide, finding and tool |
| [docs/models/](docs/models/) | Per-model, per-firmware root guides |
| [LANES.md](docs/launcher/LANES.md) | The two launcher lanes, in depth |
| [DEPLOY.md](docs/launcher/DEPLOY.md) | Always-on launcher deployment |
| [EXPLOITS.md](docs/research/EXPLOITS.md) | Method inventory: devices, evidence, outcomes |
| [STORY.md](docs/project/STORY.md) | How this was found — the build log turned write-up |
| [AGENTS.md](AGENTS.md) | Briefing for AI sessions working in this repo |
| [TODO.md](TODO.md) | Open work, ordered |

Both JSON files in `docs/research/` are the source of truth; the tables are
generated. Edit the JSON, never the tables.

## Credits & safety

**Safety.** Everything here runs on a TV **you own**, on your LAN, with no DRM
circumvention. No system partitions are written and verified boot stays green.
Changes are designed to be reversible — but a *complete* teardown of the rooted
Lane 2 has not been verified end to end: it also means restoring any edited UI
files and removing the boot hook and its tooling. Device certificates and tokens
live in `server/keys/` (gitignored) — never commit them.

Built on the shoulders of
[Bananamafia's hisensehax](https://bananamafia.dev/post/hisensehax/),
[d3nd3/Hisense-mqtt-keyfiles](https://github.com/d3nd3/Hisense-mqtt-keyfiles),
[Krazy998/mqtt-hisensetv](https://github.com/Krazy998/mqtt-hisensetv),
[stevene1919/hisense_vidaa](https://github.com/stevene1919/hisense_vidaa) and
[Zfinix/vidaa-launcher](https://github.com/Zfinix/vidaa-launcher) (mechanism
reference only — this is an independent implementation).

<p class="contrib">
<a href="https://github.com/carteakey" title="carteakey — the project, 50A51HUV / MTK9602"><img src="https://github.com/carteakey.png?size=96" width="56" height="56" alt="carteakey"></a>
<a href="https://github.com/oOHiyoriOo" title="oOHiyoriOo — HE40 and 100U7Q guides and tooling"><img src="https://github.com/oOHiyoriOo.png?size=96" width="56" height="56" alt="oOHiyoriOo"></a>
<a href="https://github.com/EvzenP" title="EvzenP — 75UR9S / V0000.09.60W.Q0624"><img src="https://github.com/EvzenP.png?size=96" width="56" height="56" alt="EvzenP"></a>
<a href="https://github.com/ryjr2ddznn-lab" title="ryjr2ddznn-lab — 43E7DS / 43Q60SEVS, MTK9603"><img src="https://github.com/ryjr2ddznn-lab.png?size=96" width="56" height="56" alt="ryjr2ddznn-lab"></a>
<a href="https://github.com/MewX" title="MewX — 65U8HAU / V0000.06.29X.P0813, MTK9900 (VIDAA U6)"><img src="https://github.com/MewX.png?size=96" width="56" height="56" alt="MewX"></a>
</p>

Community reports: [u/pavanjadhaw](https://reddit.com/user/pavanjadhaw) ·
[u/possibly_matt](https://reddit.com/user/possibly_matt) ·
[u/LulzTigre](https://reddit.com/user/LulzTigre) ·
u/Affectionate-End-601 · u/Wing-Tsit-Chong · u/____dls · u/uzueta

**How it was built:** this project was produced in AI coding sessions — mainly
DeepSeek 4.1 Flash and GLM 5.3 Flash, with others for smaller pieces. No system
partitions were written; verified boot stayed green. Point your own agent at
[AGENTS.md](AGENTS.md); the prompt ladder that worked is in
[HACK-YOUR-OWN.md](docs/project/HACK-YOUR-OWN.md).
