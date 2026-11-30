# Native versions of the current web apps: feasibility (2026-11-18)

Read-only research by a subagent. Web access was mostly blocked, so the
"no native VIDAA builds exist" conclusion rests on the TV's own app
classification and one public source; treat it as inference. No installs were
made.


Read-only research. No TV/SSH contact, no repo edits, no builds, no binary
execution. Facts are tagged with a source; everything else is marked
**[inference]**. Web access in this session was mostly blocked (DuckDuckGo
returned a bot-challenge; `vidaahub.com`/`developer.vidaa.com` did not
resolve/connect; Hisense's own site 403'd). One usable public source was
retrieved: the Hisense/VIDAA Wikipedia article. Everything else below is
drawn from this repo's own device-measured findings and source bundles.

## 1. Native app/runtime mechanisms this firmware actually has

**Package format and location** [fact, `findings/02-root-ssh.md`,
`/tmp/native-app-facts/tv-listing.txt`]: packages are opkg `.ipk` files.
`Architecture:` in the control file must be `mtk9602` (this SoC) or `all`;
other archs are rejected by opkg. Vendor-shipped packages live read-only
under `/opt/pkgs/<pkg-id>/` (squashfs, e.g. `tv.vidaa.app.browser`,
`tv.vidaa.lib.odin`, `tv.vidaa.res.webengine`, `tv.vidaa.app.phoenix`).
A parallel, writable tree exists at `/APPS/pkgs/<pkg-id>/` on the `ext4`
`/APPS` partition; opkg's status DB is `/APPS/pkgs/opkgmeta/status`
(43Q60SEVS README: `GET_PKG_DEST <pkg>` prefers the `/APPS/pkgs` copy over
`/opt/pkgs` — "rw-package preferred lookup").

**Signatures** [fact, listing]: `/opt/pkgs/rsa_public_2048.key` and
`rsa_public_4096.key` exist alongside `opkg.conf`, `pkgAppInfo.json`,
`opkgmeta/`. Their exact enforcement point was **not** exercised in the
documented exploit chain — the chain used `opkg --force-reinstall install`
directly from a root-equivalent context reached via the `superwatch`
FaaS bridge, not the consumer app-store client, and it succeeded without
needing to forge a signature. Whether a normal install path checks these
keys (and whether `--force-reinstall` bypasses that check) is **unknown**
(U2 below).

**Who may install** [fact]: the only documented install path on this model
is root-equivalent: TV browser page → `vowOS` FaaS `fetcher` → places files
as uid 314 → `superwatch_server` (root) → `/usr/local/scripts/ipk_install.sh`
→ `opkg --force-reinstall install <ipk>` → postinst runs as uid 0
(`findings/02-root-ssh.md`). This is the same chain used to root the TV, not
a consumer feature. `pkgmgr` (`jsservice.system`) exposes a
`debugForceInstall` method but answers "Not in debug mode" on this build.

**"Packaged" apps** [fact, `firmware/55a7kau-09.09o/native-offline-contracts/app.js`]:
the vendor app-start code has `packagedProcess()` which sets
`startParam.Packaged = appId.isPackage`; app records also carry `StoreType`,
`openMode`, `configUrl`/`configUrlDownload`, and `URL` fields. This is the
underlying flag that splits "web app" (loaded by URL in the browser engine)
from "native/packaged app" (opened as an installed package) in the stock
platform — consistent with the owner's existing web/native split.
`sdk.js` exposes a `pkgapps` module and references a cloud
`appstore-vidaa.vidaahub.com` catalog.

**Can third-party native code be installed and registered as a launchable
app by the stock app manager?** Partially yes, with caveats:
- [fact, `docs/models/43Q60SEVS/V0000.09.60W.Q0612/README.md`, a *different*
  model/firmware] an opkg-installed package's `appinfo.json`
  `pkgapp://<pkg>/<script>` "nativeType" entry makes that app *launchable*
  through the model/app-service. **Verified negative on that same model**:
  registering the entry did **not** add a home-screen tile — registration
  and store/UI integration are separate, and the tile list is not built from
  `appinfo.json`.
- This has **not** been verified on the 55A7KAU specifically (U1 below).
- There is no evidence anywhere in this repo of a *supported* (non-exploit)
  path for a third party to get a signed native `.ipk` onto a stock,
  non-rooted TV the way Netflix/YouTube/Prime Video got theirs — those are
  baked into the read-only `/opt` image at manufacture/OTA time. The only
  working install path measured here requires the same root chain used for
  this project's own research.

## 2. Do native VIDAA builds of these services exist?

[fact, Wikipedia, "Hisense" article, VIDAA infobox, en.wikipedia.org/wiki/VIDAA,
retrieved today] VIDAA OS is described as "Written in C, C++, HTML5,
JavaScript" — i.e. the platform is explicitly a mix of native (C/C++) and
web (HTML5/JS) app hosting, matching the two engines actually present on
this TV: a Cobalt-style engine for the system UI and YouTube, and the
browser/webengine stack (`tv.vidaa.app.browser`, `tv.vidaa.res.webengine`)
for third-party web apps.

No VIDAA developer-portal page or per-app "supported platforms" listing was
reachable this session (DuckDuckGo gave a captcha challenge;
`vidaahub.com`/`developer.vidaa.com` refused connection; `hisense.com` 403'd).
The following is therefore **[inference]**, based on general, well-documented
industry patterns (the same split exists on Tizen/webOS: only a handful of
apps with heavy licensing/DRM requirements — Netflix, Prime Video, and on
some platforms Disney+/Spotify — get vendor-native SDK builds; long-tail and
regional services are HTML5-only), not a fresh citation per app:
- Netflix, YouTube (Cobalt), Prime Video: plausibly native on VIDAA
  generally, and **confirmed native on this specific TV already**
  (project context; `findings/100-native-app-catalog.md` shows Netflix at
  runtime ID 1 via the native app-service, independent of this question).
- Plex, Stan, Binge, Kayo, 9Now, SBS, ABC iview, 7plus, 10 play,
  Paramount+, Crunchyroll: no evidence of a VIDAA-specific native build;
  most of these (regional AU streamers, Plex) do not even maintain native
  apps on bigger platforms like Tizen/webOS, and the fact that this TV's own
  catalog classifies them as web apps is itself first-party evidence they
  are not native here.
- Disney+ and Spotify have native clients on *other* TV platforms, but that
  does not establish a VIDAA-native build exists; this TV's own
  classification (web app) is the best evidence available and contradicts
  a VIDAA-native build being used here.

## 3. "Native" alternatives on this hardware

**(a) Service's own Linux/embedded client.** Plex ships official Linux
clients (Plex Media Player/HTPC) in principle, but porting one to this
armv7/MTK9602 box would need a matching libc/ABI, a display path
(DirectFB/EGL, not X11), ALSA-compatible audio, and separate handling of
Plex's lighter DRM. A follow-up check of ready-made builds confirmed no
drop-in 32-bit ARMv7 VIDAA package exists: Plex HTPC Linux builds are
x86-64; Plezy's Linux builds are x86-64/ARM64 (its ARMv7 build targets
Android); and legacy Plex Media Player, RasPlex, and Kodi + PlexKodiConnect
are not drop-in VIDAA installs. Without custom porting, the options are the
stock VIDAA Plex web app or an external streamer (Roku, Google TV, Apple
TV). **[inference]**: feasibility low-to-medium, large
unexplored integration effort; not attempted in this repo. The other named
services (Disney+, Stan, Binge, Kayo, 9Now, SBS, ABC iview, 7plus, 10 play,
Paramount+, Spotify, Apple TV, Crunchyroll) have **no official Linux
client at all** — this path does not exist for them.

**(b) A different web runtime (Cobalt).** [fact,
`findings/15-cobalt-web-parity-probes.md`, device-measured] the Cobalt-style
engine used for this TV's native system UI/YouTube was probed directly and
lacks: Canvas 2D context (`getContext`/`toDataURL` absent), SVG
class/namespace support, `Intl`/`FontFace` constructors, and same-origin
relative-path XHR to local JS. It does support DOM/CSS layout, custom-event
bubbling, CSS transforms/shadows/gradients, remote image `onload`, and one
vendor file-bridge HTTP endpoint. **[inference]**: this is a materially
smaller HTML5 surface than the stock browser engine that currently hosts
Plex/Disney+/etc.; real-world streaming-service web clients rely on Canvas,
video elements, and other APIs not shown present here, so redirecting a
web app from the browser engine into Cobalt would likely break it rather
than make it "native." No evidence here that third-party URLs can even be
pointed at this engine (U4 below) — in this firmware it is a closed vendor
shell plus the YouTube player, not a general app host.

**(c) Open clients (Kodi/Jellyfin/mpv) for local media.** [fact] this repo's
DirectFB/graphics research (`findings/24-29`, `69-70`, and the `70-141`
native-launcher series) built a 2D DirectFB-rendered replacement *Home
launcher* with input capture — it replaces the home-screen shell, launching
the same vendor apps via the app-service. It does **not** demonstrate
GPU (Mali)/EGL-accelerated video decode or a V4L2/OMX/MMAL hardware-decoder
path exposed to a non-vendor process. The one explicit note found —
"followed by the Mali/DirectFB EGL investigation" (`29-directfb-live-trials.md`)
— lists that work as a **deferred next step**, not completed. **[inference]**:
without that missing EGL+decoder integration, a Kodi/Jellyfin/mpv-class
client's feasibility on this board is unverified/low-confidence; and even if
built, it would only serve the owner's own local-media/self-hosted-Jellyfin
use case, not any of the DRM-gated streaming services.

**DRM (explicit, applies to all three alternatives):** Widevine/PlayReady
keys and the CDM live in the vendor's browser/webengine and native-app
stack. This project does not attempt, and will not attempt, DRM
circumvention. Disney+, Stan, Binge, Kayo, Paramount+, Netflix, and Prime
Video are all DRM-gated and **cannot** be made to play in a third-party
native client (Kodi/mpv/a custom build) regardless of packaging format.

**Persistence note:** anything sideloaded via the documented opkg/superwatch
chain lands on the writable `/APPS`/`/APPS/pkgs` ext4 tree, not the
read-only `/opt` squashfs base — reversible, matches this project's
teardown rules, but also means it is not a vendor-signed publish and would
need the root chain re-applied after a factory reset or full reflash.

## 4. Recommendation

Keep all of the listed apps (Plex, 9Now, Disney+, Stan, Binge, Kayo, SBS,
ABC iview, 7plus, 10 play, Paramount+, Spotify, Apple TV, Crunchyroll) as
web apps. Reasons:
- No public/consumer mechanism exists for this project to obtain or
  sideload a vendor-signed native build for any of them — that would
  require the service itself (or Hisense) to publish one to the real VIDAA
  app store, which is outside this project's control.
- The one install path this repo has actually exercised (opkg via the root
  exploit chain) has only been shown, on a *different* model, to make a
  sideloaded package launchable from the app-service — not to add it to the
  stock store UI — and it has never been used here to sideload a
  third-party streaming client (doing so would also be a packaging/signing
  exercise with no DRM benefit for any of these services).
- Plex is the only one with even a theoretical non-web "native-ish" path
  (a self-built Plex Media Player/Linux client), and that is a large,
  unexplored, likely-fragile embedded-build project on this armv7 board,
  not a quick win — not recommended as a near-term change.
- This repo's own native-launcher work (findings 70-141) already gives a
  faster/better-looking *Home screen*, but it launches these same apps
  through the vendor's app-service exactly as stock Home does — it changes
  the launcher, not whether Plex/Disney+/etc. render via the web engine
  underneath. The owner should not expect "native" here to mean a
  different-performing app, just a different host process for the same
  content.

## 5. Unknowns and the read-only observation that would settle each

- **U1** — Does `appinfo.json` `pkgapp://` registration + opkg install make
  a sideloaded package launchable on the 55A7KAU specifically (only shown on
  43Q60SEVS)? → opkg-install a harmless no-op native package with a
  `pkgapp://` entry (reusing the already-demonstrated `re.installer` path),
  then query the stock app-service list for its numeric ID. No launch.
- **U2** — Do `rsa_public_2048/4096.key` actually gate opkg install on this
  firmware, or only OAD/OTA payloads? → read `opkg.conf` and run
  `opkg --version`/`strings` on the installed `opkg` binary (already on the
  TV) to see if signature-checking is compiled in or referenced.
- **U3** — Which apps on *this* TV currently carry `isPackage:true`
  (confirms the full native/web split, not just the five examples named)? →
  read-only dump of the installed app list's `appInfo` fields via the
  existing model/app-service query used in `findings/100`'s catalog
  publisher; no launch, no write.
- **U4** — Can the Cobalt-style engine load an arbitrary third-party HTML5
  URL at all, or only vendor-signed bundles? → point a harmless local test
  page at whatever URL-open entry point that engine exposes (if any) and
  record success/failure; no further changes.
- **U5** — Does this SoC/firmware expose hardware video decode or an EGL
  surface to a non-vendor process (prerequisite for Kodi/mpv/Jellyfin)? →
  run the already-flagged "Mali/DirectFB EGL investigation"
  (`findings/29-directfb-live-trials.md`) as a read-only EGL
  context-creation probe from the existing native-launcher harness; no
  playback attempt.
- **U6** — Do Plex, Disney+, Spotify, Stan, Binge, Kayo, 9Now, SBS, ABC
  iview, 7plus, 10 play, Paramount+, or Crunchyroll publish an official
  native VIDAA SDK build at all? → this needs a working external web
  search/browse tool (unavailable this session — DuckDuckGo
  bot-challenged, `vidaahub.com` unreachable, `hisense.com` 403); a
  follow-up session should check the VIDAA developer portal and each
  service's own "supported devices" page directly.
