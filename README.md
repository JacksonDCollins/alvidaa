# alvidaa 👋

![The alvidaa home screen on a Hisense VIDAA TV — a clock, HDMI inputs with live-signal badges, and your own apps, in place of the stock launcher's sponsored tiles. Captured from the TV itself.](docs/img/launcher-home.png)

**[Docs site](https://carteakey.github.io/alvidaa/)** · **[Latest release (`v3.1`)](https://github.com/carteakey/alvidaa/releases/tag/v3.1)** · **[Tested models (<!-- COUNT:BUILDS -->40<!-- /COUNT:BUILDS --> builds / <!-- COUNT:GUIDES -->37<!-- /COUNT:GUIDES --> guides)](#tested-models)** · **[Security & disclosure](SECURITY.md)** · **[Publication policy](docs/DISCLOSURE.md)**

Every Hisense VIDAA TV boots to the same billboard: sponsored tiles, a store you never open, recommendations for services you don't pay for. **alvidaa gives you the screen back** — a clock, your HDMI inputs with live-signal badges, and your real apps, with nothing sponsored in between. The TV installs it itself, over your LAN, and every change is reversible.

Two projects in one repo, both own-TV-only:

1. **A clean home screen — no root required.** The launcher above, served over a bridge without root (or, on rooted sets, natively inside the vendor home engine — `native-alvidaa` / `Free My TV`).
2. **Root research for 2024+ VIDAA.** The first publicly documented root paths for modern VIDAA firmware across MediaTek and Novatek boards — no hardware mods, no flashed system partitions, verified boot stays locked and green.

---

## Start here

| If you want to… | Go to |
| --- | --- |
| **check your TV safely (100% read-only)** | Serve `launcher/` (`python3 -m http.server 8765`) and open `http://<pc-ip>:8765/fingerprint-full.html` in the TV browser — zero writes, zero pairing |
| **replace your home screen** — no root, reversible | [Quickstart — the launcher](#quickstart--the-launcher) |
| **root the TV** | [docs/models/](docs/models/) — match your model *and* firmware string, then read [SECURITY.md](SECURITY.md) |
| **see what works on which TV** | [Tested models](#tested-models) and [EXPLOITS.md](docs/research/EXPLOITS.md) |
| **contribute a report** | [TESTED-MODELS.md](docs/research/TESTED-MODELS.md) — PR (docs + JSON only), not issue |
| **understand what's published and why** | [SECURITY.md](SECURITY.md) and [DISCLOSURE.md](docs/DISCLOSURE.md) |

---

## What you get

The launcher replaces the **home screen** only — the rest of the TV stays exactly as it was.

- **Your apps still work.** Netflix, YouTube, Prime and the rest open as before; alvidaa lists them as tiles and launches them over the TV's own channel.
- **Live TV, HDMI inputs and Settings are untouched.** The remote behaves as usual; number keys `1`–`9` become tile shortcuts.
- **Nothing is permanent.** Uninstall the Home app or stop the bridge and the stock launcher returns.

Two honest limits:

- **It is not a content filter or parental control.** alvidaa clears the sponsored tiles and recommendations *on the home screen* — the first thing you see every time the TV wakes — but it does **not** filter ads or content *inside* apps. Use each app's own parental settings for that.
- **Network ads and telemetry are a separate job.** Pair it with DNS blocking on your router (see the [quickstart](#quickstart--the-launcher)) to stop the data leaving the TV.

**Will Netflix, Disney+ and 4K still work?** Yes. alvidaa launches the TV's own streaming apps through the vendor's app service — exactly the way the stock home does — so they keep using the TV's licensed **Widevine / PlayReady** DRM and play at the same quality, 4K and HDR included. There is no "root drops Netflix to SD" effect here: alvidaa never circumvents DRM, and even the rooted lanes write only to the TV's user storage, never its signed system partitions or secure boot, so the DRM stack is left intact. The flip side of not touching DRM is that these services **can't** be moved into a custom or third-party app (the keys live inside the vendor stack) — alvidaa doesn't try, and nothing here helps pirate content.

---

## Is my TV supported?

alvidaa is for Hisense TVs running **VIDAA** — not the Android / Google TV models Hisense also sells. Two things decide everything: your **model** and your **firmware version**.

1. **Read them off the TV.** Model is under *Settings → Support → System info*; firmware version is under *Settings → About* (menu names vary a little by VIDAA version). For an exact, copy-pasteable readout, serve the `launcher/` folder and open `fingerprint-full.html` in the TV browser — it is **100% read-only** (no writes, no pairing) and prints your model, firmware, and chip.
2. **Look them up** in [Tested models](#tested-models). The **Launcher** column says whether the no-root home screen is known to work on that build; the **Root** column says whether the rooted lanes have been done on it.
3. **Not listed yet?** That means "not reported," not "won't work." The launcher (Lane 1) depends on the VIDAA *generation*, not the exact model, so it often works on unlisted sets from the same era — run the read-only fingerprint and try it. Root is the opposite: it needs an **exact** model + firmware match. Either way, [reporting what you find](docs/research/TESTED-MODELS.md) helps the next owner.

---

## Requirements

### Lane 1 — the launcher (no root)

**One computer to act as the "server."** Besides the TV, this is the only machine you need. It runs a small program (`server/vidaa_server.py`) that talks to the TV and serves your home-screen page. Pick whatever you have:

- a **Raspberry Pi** or **NAS** — cheap, silent, already on 24/7, so the launcher is always ready (best for daily use);
- a **spare PC, Mac, or your laptop** — fine for trying it out, but the launcher only works while that machine is awake and on the network.

It must be on the **same Wi-Fi / LAN as the TV**, and you run every command in **a terminal on that machine** — never on the TV itself.

On that machine you'll also need:

- **Python 3** and the `paho-mqtt` package (installed in step 2).
- **`openssl`** with `-legacy` support, to read the TV certificate.
- The official **VIDAA / RemoteNow mobile-app package**, to extract that certificate once (`res/raw/client_mobile_android.p12`).
- Your **TV's IP address and Wi-Fi MAC** (both under Settings → Network on the TV; pairing needs the MAC).

**Comfort level:** if you can open a terminal, run a few copy-paste commands, and edit a JSON file, Lane 1 is for you — no programming required.

### Root lanes (2–4)

An exact **model + firmware** match in [docs/models/](docs/models/) — root is model-specific, so confirm your firmware string first. Lane 2 also needs a **Go toolchain** to build the on-TV bridge. **Comfort level:** higher — you'll work in an SSH shell, follow a model-specific guide closely, and accept the trade-offs below.

---

## Four ways to run the launcher

All four put the **same home screen** on your TV and differ only in how it is hosted: Lanes 1–2 serve it as a web page (from your server box, or from the TV itself once rooted); Lane 3 builds it into the TV's own home app, so there's no browser step and no one-second stock-home flash; Lane 4 is an experimental full replacement of the vendor interface. The table and diagram below lay them out — most people only ever need Lane 1.

| Lane | Where it runs | Root | Notes |
| --- | --- | --- | --- |
| **1. External bridge** | Python/Go bridge on a Pi, NAS, or PC + watcher bounce | No | **Default for most owners** — safe, reversible, no root needed |
| **2. On-TV bridge** | `alvidaa-bridge` on TV loopback (`127.0.0.1`), kept alive at boot | Yes | Self-contained on the TV — no external box to keep awake |
| **3. Native Home** | Vue/DOM component inside the vendor `operation-ui` engine | Yes | **Default for rooted TVs** — zero browser bounce, zero stock flash, preserves stock Settings (`native-alvidaa` & `Free My TV`) |
| **4. DirectFB C++** | Standalone C++/GLES3 UI + C++ supervisor (`backends/directfb-launcher/`) | Yes | **Experimental (55A7KAU / MTK9602)** — stops `hisenseUI` completely, ~17 ms Mali GLES3 frames, offline software-TV emulator |

<picture>
  <img alt="Four ways to run the launcher. Lane 1 (no root): TV browser to a Pi/NAS/PC bridge to the TV over MQTT/TLS — the external box stays awake. Lane 2 (root): TV browser to an on-TV bridge on 127.0.0.1 to the same TV over loopback — no external box. Lane 3 (root): the vendor home engine's /Launcher route is replaced by native-alvidaa / Free My TV — no browser bounce or stock flash. Lane 4 (root, experimental, 55A7KAU): a supervisor stops hisenseUI and runs a C++ GLES3 DirectFB UI." src="docs/img/lanes.svg" width="100%">
</picture>

Details: [docs/launcher/LANES.md](docs/launcher/LANES.md), [launcher/README.md](launcher/README.md), [tools/launcher-host/IMPLEMENTATIONS.md](tools/launcher-host/IMPLEMENTATIONS.md), and [docs/launcher/DIRECTFB-NATIVE-LAUNCHER.md](docs/launcher/DIRECTFB-NATIVE-LAUNCHER.md).

### What each lane costs you

- **Lane 1 (no root) — lowest risk.** No firmware is modified and nothing is flashed; the TV keeps receiving updates and the warranty is untouched. Undo it any time by uninstalling the Home app. The only catch: the stock home flashes for about a second before the launcher loads, and your server machine has to stay on.
- **Lanes 2–4 (root) — you take the TV off the leash.** These modify the TV's software to run the launcher (and more) on the set itself. In exchange you give up two things: **Hisense's OTA security updates** — accepting an update removes root, so keeping root means declining patches ([SECURITY.md](SECURITY.md)) — and, realistically, **your warranty**, since modifying the software is on you. The research writes nothing to read-only partitions and keeps verified boot green, so a permanent brick is unlikely but not impossible; a wrong step can leave the TV needing a documented recovery. Do this only on a set you own and don't mind tinkering with.

---

## Quickstart — the launcher

Type these in a terminal **on your always-on host** (the Pi / NAS / PC from [Requirements](#requirements)), inside a clone of this repo, on the same LAN as the TV — not on the TV. The server reaches the TV over the LAN (the RemoteNow MQTT channel); the TV's own browser then loads the launcher page back from the server. You don't need an AI agent to run any of this — that's only how the project was built.

```sh
# 0. Clone this repo and work inside it (on the host)
git clone https://github.com/carteakey/alvidaa && cd alvidaa

# 1. Extract the 2024 client cert (details: docs/models/50A51HUV/09.01O.P0813/findings/01-mqtt-bridge.md)
#    Unzip res/raw/client_mobile_android.p12 from the official VIDAA Smart TV APK, then:
openssl pkcs12 -legacy -in client_mobile_android.p12 \
  -passin pass:186e990688070325a1c4b0ce275d2388 \
  -clcerts -nokeys -out server/keys/vidaa_cert.pem
openssl pkcs12 -legacy -in client_mobile_android.p12 \
  -passin pass:186e990688070325a1c4b0ce275d2388 \
  -nocerts -nodes -out server/keys/vidaa_key.pem

# 2. Pair (TV displays a 4-digit PIN; type it when prompted)
cd server && python3 -m venv venv && ./venv/bin/pip install paho-mqtt
TV_MAC=<tv-wifi-mac> ./venv/bin/python pair.py <tv-ip>

# 3. Serve
./venv/bin/python vidaa_server.py <tv-ip> 8765

# 4. On the TV itself (with the remote, not the terminal): open the TV browser,
#    go to http://<server-ip>:8765/ -> "+ INSTALL AS APP" -> OK -> restart TV -> open "Home"
```

- **Where the cert comes from:** `client_mobile_android.p12` lives in `res/raw/` of the official VIDAA/RemoteNow mobile app package — the same credential the phone remote uses to reach your TV. Full walkthrough: [findings 01](docs/models/50A51HUV/09.01O.P0813/findings/01-mqtt-bridge.md).
- **Live config:** Edit `server/config.json` to hide preset apps, rename tiles, toggle the watcher, or set `"autoSwitch": true` to jump straight to a single active HDMI input on boot. One server per TV (the paired MQTT identity is exclusive).
- **`09.60`+ self-install gated?** If direct browser `fileWrite` returns `503 appconfig`, see [docs/launcher/ALVIDAA-HOME-INSTALL.md](docs/launcher/ALVIDAA-HOME-INSTALL.md) for the reversible external-server workflow.
- **Always-on & native guides:** [DEPLOY.md](docs/launcher/DEPLOY.md) (Pi/systemd), [BRIDGE_DEPLOY.md](docs/launcher/BRIDGE_DEPLOY.md) (Lane 2), and [tools/launcher-host/IMPLEMENTATIONS.md](tools/launcher-host/IMPLEMENTATIONS.md) (Lane 3 native Home).
- **Block ads & telemetry on the network:** the launcher clears the home screen; to stop the data leaving the TV, block VIDAA's ad/telemetry hosts at your router's DNS. Background and endpoints: [STORY.md](docs/project/STORY.md) and [SECURITY.md](SECURITY.md).

---

## Root

Root is specific to your **exact model and firmware**. The chip inside the TV (its SoC) decides which method works, so a chain proven on one set does nothing on another — even one that looks similar (a `50A51HUV` and a `100U7Q` use entirely different chips). [Find your model and firmware](#is-my-tv-supported), open the matching guide under [docs/models/](docs/models/), and check the firmware string **character for character** — following a guide written for a near-miss build can leave the TV needing recovery. Read [SECURITY.md](SECURITY.md) before you start.

```text
Reference MTK9602 chain (50A51HUV / 09.01O.P0813):
cert-gated MQTT ─► browser file bridge ─► ../ escape ─► unauth local API
    ─► rc.local boot hook ─► root at every boot ─► key-only SSH
```

Newer `09.09` / `09.60` / `09.62` builds use different paths (such as `basic/fetcher` → `superwatch` → `opkg postinst` + `re_sshd` service autostart, or Novatek `PFMCheck`) — see [EXPLOITS.md](docs/research/EXPLOITS.md) for every documented class, evidence grade, and known dead end.

> [!NOTE]
> Use `launcher/fingerprint-full.html` for 100% read-only checks. `launcher/recon.html` includes write probes and a legacy hook action — inspect it before use.

---

## Repo map

| Path | What lives there |
| --- | --- |
| `launcher/`, `server/`, `bridge/` | No-root web launcher, Python MQTT server, and Go loopback bridge |
| `tools/launcher-host/` | Lane 3 native Home scaffold (`native-alvidaa`, `Free My TV`, rollback & verification) |
| `backends/directfb-launcher/` | Lane 4 (experimental) standalone C++/GLES3 DirectFB launcher, C++ supervisor, and offline software-TV emulator |
| `docs/models/<Model>/<FW>/` | **<!-- COUNT:GUIDES -->37<!-- /COUNT:GUIDES --> model- and firmware-specific guides**, evidence, and modding notes |
| `docs/research/` | `inventory.json`, `exploits.json`, [TESTED-MODELS.md](docs/research/TESTED-MODELS.md), [EXPLOITS.md](docs/research/EXPLOITS.md), and the patched-firmware playbook |
| `docs/launcher/` | Deployment guides, lane architecture ([LANES.md](docs/launcher/LANES.md)), and Android launcher comparisons |
| `docs/project/` | [STORY.md](docs/project/STORY.md) and the AI prompt ladder ([HACK-YOUR-OWN.md](docs/project/HACK-YOUR-OWN.md)) |
| [docs/README.md](docs/README.md) · [AGENTS.md](AGENTS.md) · [TODO.md](TODO.md) | Full docs index, AI session briefing, and open roadmap |

---

## Tested models

Compact scan — model / firmware / launcher / root / reporter. The full table with SoC, region, browser, and capability notes lives in [TESTED-MODELS.md](docs/research/TESTED-MODELS.md); both regenerate from `docs/research/inventory.json`.

<!-- INVENTORY:START -->
| Model | Firmware | Launcher | Root | Tested by |
| --- | --- | --- | --- | --- |
| 50A51HUV | 09.01O.P0813 | working | achieved | [@carteakey](https://github.com/carteakey) |
| 55S7NEVS | 09.60X.Q0609 (2026-06) | untested | achieved | [u/possibly_matt](https://reddit.com/user/possibly_matt) |
| 55A60LEVS | 09.60V.Q0612 (2026-07 EU_A) | untested | blocked | [u/Affectionate-End-601](https://reddit.com/user/Affectionate-End-601) |
| 43A60LEVS | 09.60V.Q0612 (2026-07) | untested | untested | [u/Wing-Tsit-Chong](https://reddit.com/user/Wing-Tsit-Chong) |
| ? | 09.60V.Q0612 (build date unconfirmed) | untested | untested | [u/____dls](https://reddit.com/user/____dls) |
| 65U8HAU | V0000.06.29X.P0813 (AU) | working | blocked | [@MewX](https://github.com/MewX) |
| 65U7H | V0000.06.29X.P0813 (IN) | untested | blocked | [u/pavanjadhaw](https://reddit.com/user/pavanjadhaw) |
| HE40E5600FFWTS | V0100.01.00A.N0410 | untested | achieved | [@oOHiyoriOo](https://github.com/oOHiyoriOo) |
| 100U7Q | V0000.09.60I.Q0813 | untested | achieved | [@oOHiyoriOo](https://github.com/oOHiyoriOo) |
| 75UR9S | V0000.09.60W.Q0624 | untested | achieved | [@EvzenP](https://github.com/EvzenP) |
| 43E7DS | 09.60W.Q0612 (EU_A) | working | achieved | [@ryjr2ddznn-lab](https://github.com/ryjr2ddznn-lab) |
| 50A6Q | V0000.09.61B.Q0721 | untested | achieved | [@aadnaane](https://github.com/aadnaane) |
| 55A7KAU | V0000.09.09O.P1015 | working | achieved | [@JacksonDCollins](https://github.com/JacksonDCollins) |
| 75U8QTUK | V0000.09.60I.Q0813 (UK) | working | achieved | [@kingpandacc](https://github.com/kingpandacc) |
| 43A5LE | V0000.09.60A.Q0707 | working | untested | [@antmagl](https://github.com/antmagl) |
| 43A5FE | V0010.09.09A.P0930 | working | achieved | [@gitgost-sa2](https://github.com/gitgost-sa2) |
| 55E7QTUK | V0000.09.09D.P1001 (UK) | working | achieved | [@damiennnnn](https://github.com/damiennnnn) |
| 32A35HUV | V0000.09.01O.P0814 | working | achieved | [@EmoFa](https://github.com/EmoFa) |
| 50A7HAU | V0000.06.12X.N1212 | untested | untested | [@gonzule](https://github.com/gonzule) |
| 55E75LEVS | V0000.09.61B.Q0704 | working | achieved | [@mustafaGlobal](https://github.com/mustafaGlobal) |
| 55U61KEVS; 75E86GAVS | V0000.09.62C.Q0924 | working | achieved | [@miramaki](https://github.com/miramaki), [@jaypaulb](https://github.com/jaypaulb), [@JustSchwendi](https://github.com/JustSchwendi), [@phaltmea](https://github.com/phaltmea) |
| 43A6K | V0000.09.09C.P0930 | working | achieved | [@Hlushok](https://github.com/Hlushok) |
| 65C350LE | V0000.09.09H.P0930 | untested | untested | [@VaheSaroyan](https://github.com/VaheSaroyan) |
| 50U7DSE | V0000.09.62N.Q0923 | working | achieved | [@roelven](https://github.com/roelven) |
| VS1165UD1_0400 | V0000.06.10S.N1222 | untested | untested | [@PureBreadBagel](https://github.com/PureBreadBagel) |
| 65A85QEVS | V0000.09.60A.Q0602 | working | achieved | [@LastThylacine](https://github.com/LastThylacine) |
| 55U67LEVS | V0000.09.60A.Q0707 (55U67LEVS) | untested | achieved | [unit owner](https://github.com/carteakey/alvidaa) |
| 75U7KQ; 65E86GEVS; 65A67GEVS | V0000.09.09O.P0930 | working | achieved | [@noctonca](https://github.com/noctonca), [@aleskxyz](https://github.com/aleskxyz), [@FloGerber](https://github.com/FloGerber) |
| 65A70LAVT | V0000.09.60A.Q0707 (65A70LAVT) | untested | achieved | [u/sl3yr84](https://reddit.com/user/sl3yr84) |
| 55U65QEVS | V0000.09.60A.Q0602 (55U65QEVS) | working | achieved | [@gwerneckp](https://github.com/gwerneckp) |
| 65U7NQTUK | 09.61B.Q0704 | blocked | untested | [@ponciusz](https://github.com/ponciusz) |
| 65U70QEVS | V0000.09.60I.Q0804 | working | achieved | [@jasimancas](https://github.com/jasimancas) |
| 100U7SAU | V02.09.50U.Q0311 | working | achieved | [@rtype-cpu](https://github.com/rtype-cpu) |
| 55A6NV | V0000.09.60L.Q0623 | working | untested | [@TioLen](https://github.com/TioLen) |
| 85U7SE | V0000.09.62M.Q0921 | untested | achieved | [@vsinh14](https://github.com/vsinh14) |
| 65UR9S | V0000.09.60V.Q0618 | untested | achieved | unit owner |
| 43E7HQ | V0000.09.09G.P0930 | untested | achieved | [@AlexBsrd](https://github.com/AlexBsrd) |
| 85U75LEVS | V0000.09.61B.Q0704 (EU_B) | untested | achieved | [@vitokornelio](https://github.com/vitokornelio) |
| 55U61KEVS | V0000.07.50T.N1222 | untested | achieved | [@davidfeldner](https://github.com/davidfeldner) |
| 55U77SL | V0000.09.60B.Q0516 | working | achieved | [@Malifer1](https://github.com/Malifer1) |
<!-- INVENTORY:END -->

**Report yours by PR, not issue** — run `python3 scripts/report.py` (or add a row to [inventory.json](docs/research/inventory.json) and run `scripts/gen-inventory.py`). Model report PRs are **docs + JSON only** (`./scripts/check.sh` enforces this).

---

## Contributors

<p class="contrib">
<a href="https://github.com/carteakey" title="carteakey — the project, 50A51HUV / MTK9602"><img src="https://github.com/carteakey.png?size=96" width="48" height="48" alt="carteakey"></a>
<a href="https://github.com/oOHiyoriOo" title="oOHiyoriOo — HE40 and 100U7Q guides and tooling"><img src="https://github.com/oOHiyoriOo.png?size=96" width="48" height="48" alt="oOHiyoriOo"></a>
<a href="https://github.com/EvzenP" title="EvzenP — 75UR9S / V0000.09.60W.Q0624"><img src="https://github.com/EvzenP.png?size=96" width="48" height="48" alt="EvzenP"></a>
<a href="https://github.com/ryjr2ddznn-lab" title="ryjr2ddznn-lab — 43E7DS / 43Q60SEVS, MTK9603"><img src="https://github.com/ryjr2ddznn-lab.png?size=96" width="48" height="48" alt="ryjr2ddznn-lab"></a>
<a href="https://github.com/MewX" title="MewX — 65U8HAU / V0000.06.29X.P0813, MTK9900 (VIDAA U6)"><img src="https://github.com/MewX.png?size=96" width="48" height="48" alt="MewX"></a>
<a href="https://github.com/damiennnnn" title="damiennnnn — 55E7QTUK / V0000.09.09D.P1001, MTK9603"><img src="https://github.com/damiennnnn.png?size=96" width="48" height="48" alt="damiennnnn"></a>
<a href="https://github.com/JacksonDCollins" title="JacksonDCollins — Lane 3 scaffold, Free My TV native Home, and Lane 4 DirectFB C++ launcher (55A7KAU)"><img src="https://github.com/JacksonDCollins.png?size=96" width="48" height="48" alt="JacksonDCollins"></a>
<a href="https://github.com/Kingpandacc" title="Kingpandacc — 75U8QTUK native DOM Home"><img src="https://github.com/Kingpandacc.png?size=96" width="48" height="48" alt="Kingpandacc"></a>
<a href="https://github.com/EmoFa" title="EmoFa — 32A35HUV / V0000.09.01O.P0814"><img src="https://github.com/EmoFa.png?size=96" width="48" height="48" alt="EmoFa"></a>
<a href="https://github.com/antmagl" title="antmagl — 43A5LE / V0000.09.60A.Q0707"><img src="https://github.com/antmagl.png?size=96" width="48" height="48" alt="antmagl"></a>
<a href="https://github.com/gonzule" title="gonzule — 50A7HAU / V0000.06.12X.N1212"><img src="https://github.com/gonzule.png?size=96" width="48" height="48" alt="gonzule"></a>
<a href="https://github.com/aadnaane" title="aadnaane — 50A6Q / V0000.09.61B.Q0721 (Novatek aarch64)"><img src="https://github.com/aadnaane.png?size=96" width="48" height="48" alt="aadnaane"></a>
<a href="https://github.com/roelven" title="roelven — 50U7DSE / V0000.09.62N.Q0923"><img src="https://github.com/roelven.png?size=96" width="48" height="48" alt="roelven"></a>
<a href="https://github.com/miramaki" title="miramaki — 55U61KEVS / V0000.09.62C.Q0924"><img src="https://github.com/miramaki.png?size=96" width="48" height="48" alt="miramaki"></a>
<a href="https://github.com/jaypaulb" title="jaypaulb — 75E86GAVS / V0000.09.62C.Q0924"><img src="https://github.com/jaypaulb.png?size=96" width="48" height="48" alt="jaypaulb"></a>
<a href="https://github.com/LastThylacine" title="LastThylacine — 65A85QEVS / V0000.09.60A.Q0602"><img src="https://github.com/LastThylacine.png?size=96" width="48" height="48" alt="LastThylacine"></a>
<a href="https://github.com/aleskxyz" title="aleskxyz — 75U7KQ / free-my-tv-09o"><img src="https://github.com/aleskxyz.png?size=96" width="48" height="48" alt="aleskxyz"></a>
<a href="https://github.com/rtype-cpu" title="rtype-cpu — 100U7SAU OperationUI 9.05.00 native Home & bridge"><img src="https://github.com/rtype-cpu.png?size=96" width="48" height="48" alt="rtype-cpu"></a>
<a href="https://github.com/TioLen" title="TioLen — reversible external-server Alvidaa Home workflow (55A6NV)"><img src="https://github.com/TioLen.png?size=96" width="48" height="48" alt="TioLen"></a>
<a href="https://github.com/jasimancas" title="jasimancas — 65U70QEVS aarch64 MT9655"><img src="https://github.com/jasimancas.png?size=96" width="48" height="48" alt="jasimancas"></a>
<a href="https://github.com/vsinh14" title="vsinh14 — 85U7SE / V0000.09.62M.Q0921"><img src="https://github.com/vsinh14.png?size=96" width="48" height="48" alt="vsinh14"></a>
<a href="https://github.com/vrunk11" title="vrunk11 — 65UR9S / V0000.09.60V.Q0618"><img src="https://github.com/vrunk11.png?size=96" width="48" height="48" alt="vrunk11"></a>
<a href="https://github.com/mustafaGlobal" title="mustafaGlobal — 55E75LEVS / V0000.09.61B.Q0704"><img src="https://github.com/mustafaGlobal.png?size=96" width="48" height="48" alt="mustafaGlobal"></a>
<a href="https://github.com/Hlushok" title="Hlushok — 43A6K / V0000.09.09C.P0930"><img src="https://github.com/Hlushok.png?size=96" width="48" height="48" alt="Hlushok"></a>
<a href="https://github.com/VaheSaroyan" title="VaheSaroyan — 65C350LE / V0000.09.09H.P0930"><img src="https://github.com/VaheSaroyan.png?size=96" width="48" height="48" alt="VaheSaroyan"></a>
<a href="https://github.com/PureBreadBagel" title="PureBreadBagel — VS1165UD1_0400 / V0000.06.10S.N1222"><img src="https://github.com/PureBreadBagel.png?size=96" width="48" height="48" alt="PureBreadBagel"></a>
<a href="https://github.com/noctonca" title="noctonca — 65E86GEVS / V0000.09.09O.P0930"><img src="https://github.com/noctonca.png?size=96" width="48" height="48" alt="noctonca"></a>
<a href="https://github.com/gwerneckp" title="gwerneckp — 55U65QEVS / V0000.09.60A.Q0602 & HamService ACR analysis"><img src="https://github.com/gwerneckp.png?size=96" width="48" height="48" alt="gwerneckp"></a>
<a href="https://github.com/guyiyu" title="guyiyu — native-alvidaa input hiding and dock reordering"><img src="https://github.com/guyiyu.png?size=96" width="48" height="48" alt="guyiyu"></a>
<a href="https://github.com/MaxonT" title="MaxonT — native-alvidaa saved favorites first-frame hold"><img src="https://github.com/MaxonT.png?size=96" width="48" height="48" alt="MaxonT"></a>
<a href="https://github.com/JustSchwendi" title="JustSchwendi — V0000.09.62C.Q0924 report"><img src="https://github.com/JustSchwendi.png?size=96" width="48" height="48" alt="JustSchwendi"></a>
<a href="https://github.com/sinimiini" title="sinimiini — 43A5FE local-launcher checks"><img src="https://github.com/sinimiini.png?size=96" width="48" height="48" alt="sinimiini"></a>
<a href="https://github.com/ponciusz" title="ponciusz — 65U7NQTUK / 09.61B.Q0704"><img src="https://github.com/ponciusz.png?size=96" width="48" height="48" alt="ponciusz"></a>
<a href="https://github.com/AlexBsrd" title="AlexBsrd — 43E7HQ / V0000.09.09G.P0930 & switch-home script"><img src="https://github.com/AlexBsrd.png?size=96" width="48" height="48" alt="AlexBsrd"></a>
<a href="https://github.com/vitokornelio" title="vitokornelio — 85U75LEVS / V0000.09.61B.Q0704"><img src="https://github.com/vitokornelio.png?size=96" width="48" height="48" alt="vitokornelio"></a>
<a href="https://github.com/FloGerber" title="FloGerber — 65A67GEVS / V0000.09.09O.P0930 report & model profile"><img src="https://github.com/FloGerber.png?size=96" width="48" height="48" alt="FloGerber"></a>
<a href="https://github.com/davidfeldner" title="davidfeldner — 55U61KEVS / V0000.07.50T.N1222"><img src="https://github.com/davidfeldner.png?size=96" width="48" height="48" alt="davidfeldner"></a>
<a href="https://github.com/phaltmea" title="phaltmea — 65U6KE / V0000.09.62C.Q0924"><img src="https://github.com/phaltmea.png?size=96" width="48" height="48" alt="phaltmea"></a>
<a href="https://github.com/Malifer1" title="Malifer1 — 55U77SL / V0000.09.60B.Q0516"><img src="https://github.com/Malifer1.png?size=96" width="48" height="48" alt="Malifer1"></a>
<a href="https://github.com/lobobg8-hub" title="lobobg8-hub — 50C350LS / V0000.09.09M.P1124"><img src="https://github.com/lobobg8-hub.png?size=96" width="48" height="48" alt="lobobg8-hub"></a>
</p>

See the full live list on [GitHub Contributors](https://github.com/carteakey/alvidaa/graphs/contributors). Native Home architecture is thanks to **JacksonDCollins** and **Kingpandacc**; community reports from [u/pavanjadhaw](https://reddit.com/user/pavanjadhaw), [u/possibly_matt](https://reddit.com/user/possibly_matt), [u/LulzTigre](https://reddit.com/user/LulzTigre), [u/sl3yr84](https://reddit.com/user/sl3yr84), u/Affectionate-End-601, u/Wing-Tsit-Chong, u/____dls, u/uzueta, and anonymous contributor [@gitgost-sa2](https://github.com/gitgost-sa2).

---

## Credits & safety

- **Prior art:** Inspired by [dumbtv](https://github.com/humblemuzzu/dumbtv) and [CleanMyTV](https://github.com/wingedpanther/cleanmytv) on Android/Fire TV ([comparison](docs/launcher/EXISTING-LAUNCHERS.md)). Built on the shoulders of [Bananamafia's hisensehax](https://bananamafia.dev/post/hisensehax/), [d3nd3/Hisense-mqtt-keyfiles](https://github.com/d3nd3/Hisense-mqtt-keyfiles), [Krazy998/mqtt-hisensetv](https://github.com/Krazy998/mqtt-hisensetv), [stevene1919/hisense_vidaa](https://github.com/stevene1919/hisense_vidaa), and [Zfinix/vidaa-launcher](https://github.com/Zfinix/vidaa-launcher) (mechanism reference only — independent implementation).
- **How this was produced:** Built in AI coding sessions (primarily **DeepSeek 4.1 Flash** and **GLM 5.3 Flash**, plus other models along the way).
- **Safety:** No read-only system partitions are written; verified boot stays locked and green. Changes are designed to be reversible, and `server/keys/` is gitignored — never commit device credentials or tokens.
- **Disclosure:** See [SECURITY.md](SECURITY.md) for security notes and the OTA tradeoff; see [docs/DISCLOSURE.md](docs/DISCLOSURE.md) for contributor publication boundaries.
