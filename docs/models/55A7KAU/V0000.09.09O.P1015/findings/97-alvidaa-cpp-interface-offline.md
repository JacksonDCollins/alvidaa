# 97 — alvidaa C++ interface, offline build

The requested interface target is upstream alvidaa
`28e771c8fbb6e10bbbfc5a3a63d78a2e9a614163`, not its Vue runtime. Its actual
render source uses six 264×180 input tiles and a seven-column app overlay;
older prose describing five-column layouts is not the implementation contract.

Implemented `backends/directfb-launcher/alvidaa/`: C++ controller/preferences,
native keyboard, app/source views, favorites/groups/recent ordering, idle/wake,
clock and native scenes using the existing C raster/DirectFB presentation.
Upstream wallpaper and device silhouettes are converted at build time. The
native package contains no JavaScript UI/controller/worker files. Existing
non-rendering supervision and policy transport remains in use.

## Build trap

The ARM compiler rejected picojson 1.3.0's default/null constructors because
copying a null value copied an uninitialized union. Initialized that storage
rather than disabling the compiler warning. The original upstream hash, patched
hash and two-line patch are recorded in the native interface's `sources.json`
and `vendor/initialize-null.patch`. The library's original license remains.

## Evidence and scope

- Native host and ARM builds succeeded.
- A native smoke rendered home, shortcuts, apps, settings, keyboard and idle;
  checked wake-only dismissal, preferences, suspend/resume and malformed UTF-8.
- The software TV completed native → Plex stand-in → native, with clean release
  and no JavaScript UI runtime. This is not an ARM/MediaTek hardware test.
- Separate candidate: 2,182,588 bytes, SHA-256
  `25408fbc2b1a4cdce024b8efa53283c63cb96651a006ede95241b5ec1d147134`.
- Separate offline bundle: 68 files, 46,654,863 bytes (`alvidaa-offline-bundle-v2`), excluding `files.json`.
- No TV commands, deployment, startup changes or reboot were performed for this
  work. The previously running temporary session was not intentionally altered.

The device adapter retains Plex-only action authority, qualified physical
navigation/Home input, ownership/profile/policy gates and guarded restoration.
Unqualified source switching, other app launches, vendor settings and vendor TTS
remain unavailable. Numeric hotkeys are implemented in the controller but not
added to the qualified firmware key route. No TV performance claim is made.

The latest local commit was uncommitted as requested, with its tree contents
preserved and its former tip retained at `refs/backup/pre-alvidaa-native-port`.
No replacement commit was created. All work remains available together for review.
