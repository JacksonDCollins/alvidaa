# alvidaa — C++ / DirectFB interface

This is an **offline-built native interface**, not the upstream Vue component.
The TV renderer, navigation, preferences, keyboard and layout are C/C++.
There is no browser, DOM, JavaScript UI worker or JavaScript-generated scene file.
The existing non-rendering supervision/policy transport remains separate.

`reference/` records the upstream design, including its MIT notice and device-art
notices. It is never shipped as executable UI code. `assets.cjs` is a **build-time**
converter for static images/fonts. See [the contract](PORT.md) and `sources.json`.
The JSON header has a recorded two-line initialization patch: the ARM compiler
caught a null value's uninitialized union being copied. Its original and patched
hashes are recorded; the library's license remains in its header.

## Run the software TV

```sh
node backends/directfb-launcher/emulator/cli.cjs --alvidaa --port 8778
```

Open the printed loopback URL. This viewer transports native-rendered pixels and
input; it does not implement the launcher layout. It uses the **same `shell.cpp`,
`presentation.cpp` and C raster** as the ARM candidate. The services and Plex app
are stand-ins, not ARM or MediaTek emulation. No TV connection is made.

- Arrows navigate; Enter selects; Escape/Backspace goes back; Home opens the dock.
- Down from the input dock opens Apps, favorites, TV settings and Home settings.
- App visibility/pinning, input naming and the on-screen keyboard are native.
- Home settings → App groups creates/renames groups with the native keyboard,
  edits membership, and deletes groups after confirmation. The entry is appended
  after the existing Home settings rows.
- Preferences live under `$XDG_STATE_HOME/alvidaa/native` (or
  `~/.local/state/alvidaa/native`); `--state DIR` selects a different private directory.
- Only Plex is connected to the emulator's app-session contract. Input switching
  and vendor settings deliberately report unavailable.
- The emulator checkpoints its native view into a private session directory before
  releasing the display process and restores it on app return. This is separate
  from durable preferences and carries no action authority. The firmware integration
  retains its controller in memory while releasing raster/graphics resources.
- Digits 1–9 select input slots; 0 focuses the first input. Browser transport and
  standard DirectFB digit symbols are wired; vendor digit delivery remains unverified.

Build prerequisites are `pkg-config`, FreeType/HarfBuzz dev headers, a C/C++
compiler, Go (stdlib only), and `rsvg-convert` (`librsvg`). The primary `Inter`
font is pinned in the repository; Noto Devanagari/Thai/CJK fallback fonts are
optional. No desktop toolkit or TV OS is required.

## Local app configuration

Groups use the existing `alvidaa_groups` preference: at most 32 groups, nonempty
trimmed names up to 80 UTF-8 bytes, and at most 128 saved app IDs per group.
New groups and memberships append; existing group/member order is retained.
The overlay displays each app once: the first group containing it claims it,
then unclaimed apps appear under Other apps. Empty groups remain editable but
are omitted from the overlay. Hidden apps can be members without becoming
visible. Removed catalog IDs remain saved and appear as unavailable membership
rows so they can be removed; toggling a member off removes all duplicate IDs.
Delete removes only the group, never apps or their visibility preferences.

Back cancels a name draft or delete confirmation without a preference write;
Home also abandons the draft. Back returns to the relevant parent row. Durable
changes survive restart. An ephemeral view checkpoint of a group editor returns
to the group list, intentionally discarding drafts/confirmation rather than
restoring a potentially stale group index. No second preference store is used.

Apps rows show **effective visibility**. A nonempty `alvidaa_only_apps` list
matches IDs or case-insensitive names and overrides `alvidaa_hidden_apps`.
While active, visibility edits are blocked for both included and excluded apps;
Home settings → Only-list active → Clear is the explicit way to remove it.
Clearing applies the existing hidden list; it does not erase that list. The
schema uses an empty only-list to mean unrestricted, not “show none,” so native
per-entry only-list editing is deliberately unavailable. Pinning is independent.

Atomic preference failures before rename leave the model and original file
unchanged and keep editors open for retry. If rename succeeds but directory
sync fails, the new file/model are adopted and the UI reports **Settings saved;
restart durability uncertain**. This is not reported as a rollback or retried
implicitly. Host regressions in `app_groups_tests.cpp` exercise these boundaries
through the existing native settings workflow runner; they grant no device or
vendor write authority.

## Device boundary

`native_replacement.cpp`, compiled with `ALVIDAA_NATIVE_UI`, uses the native
presentation and local input. Normal modes reject broker-supplied `ui-*` actions. A native
Plex selection still consumes the owned gesture and enters the existing qualified
session/profile/policy flow. Catalog contents cannot grant device authority.

The private packager recognizes `build.json`'s `ui: native-alvidaa`, ships no
JavaScript UI files, starts no UI worker, and retains the existing guard,
privilege drop, memory gates and restoration. Native execution requires explicit
interactive, status-only, or navigation-only mode; the older synthetic Free My TV
sequence is not reused against a different UI.

`run-fmtv.py --execute --navigation-only` is a separate bounded screenshot trial,
exclusive with interactive/status/bundle modes and native-alvidaa candidates only.
It starts `--replacement-fmtv-navigation` and accepts exactly Down press/release,
then Select press/release over the inherited private FD6: fresh Dock → Apps shortcut
→ Apps grid. Actual private page/focus, generation, step receipts and a newer
presented revision gate progression. Physical UI input, app/source/settings actions,
speech, settings-adapter admission and view restoration are denied. Broker launch
qualification is also denied. It never enters the global input/Plex script.

The supervisor allows at most 65 seconds, fails a missing step receipt/redraw after
3 seconds, and retains existing heartbeat, identity/resource floors and watchdog
recovery. Separate `capture-now` and `capture-after-key` requests each require a
positive host acknowledgment within 25 seconds; elapsed time never advances the
trial. The host keeps bootstrap stdin open only for these navigation-only capture
acknowledgments after upload. Disconnect, failure, late/replayed/wrong-phase receipts
or an unexpected view fail the trial. Native identity/stock absence and the 196608 KiB
renderer floor are rechecked immediately before controls and capture acceptance.

Each capture is bound to a unique request, phase, generation, step, page/focus and
minimum displayed revision. The native owner must maintain that view while capture
is pending. The revision is a lower bound, **not exact pixel-frame identity**: clock
and artwork redraws may continue. Python requires exactly two newly created, regular,
non-symlink PNG/JPEG image receipts, positive helper exits, bounded sizes, signatures,
1920×1080 PNG dimensions and SHA256 hashes, matched remote acceptance/completion,
and successful stock recovery. Evidence files are private (0600). Header checks are
not an independent full decoder or proof of depicted content; the existing capture
helper decodes with ffmpeg, and parent screenshot inspection remains required.
Timeout, unexpected state, missing receipts or capture failure cannot pass acceptance.
Evidence is injected UI navigation only—not physical-remote acceptance or app-launch
qualification.

Without a supplied catalog, the TV package still supplies **Plex only and no inputs**.
Other app launches, source switching, vendor settings and vendor TTS are not
implemented/qualified by this presentation port. Those limitations are not silently
replaced with stock Home.

## Import captured metadata offline

```sh
node backends/directfb-launcher/emulator/cli.cjs --alvidaa \
  --catalog /private/catalog.json --art-root /private/icons
```

The catalog contains `apps` and `inputs` (or `sources`) arrays. IDs/names can use
canonical `id`/`name` or captured `appId`/`appName`, `sourceId`/`rename` fields.
Optional `iconName` is a local PNG/JPEG basename under `--art-root`; `iconKey`
can reference an existing asset. Artwork import requires generated assets, not
`--assets`. The private `run-fmtv.py` packager accepts the same two options.

`catalog.cjs` only normalizes data and imports bounded local artwork. It never
loads the stock SDK, fetches URLs or grants launch authority. Imported inputs are
marked **SAVED**, do not trigger automatic switching, and are not live discovery.
Unknown signals are not reported as no-signal; locked catalog entries are rejected
before dispatch, in addition to the authoritative device policy gate.

The full native catalog is polled from the private state's `catalog.json`; a future
verified live provider can publish updates there without JavaScript UI rendering.
The CLI import itself is a startup snapshot, not an external-file watcher.

## Delivery evidence

See the [current port ledger](../../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/141-directfb-port-ledger.md)
and [native-apps TV results](../../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/144-native-apps-on-tv.md)
for the latest TV and host verification results on `candidate023`.
