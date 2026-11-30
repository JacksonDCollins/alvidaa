# Cached native artwork and cross-lifecycle integration

This is an implementation/qualification checkpoint, not full VIDAA replacement
acceptance. The TV remains on verified stock UI after trial
`fmtv-20261116T072533Z`; subsequent metadata inspections did not launch apps,
change sources/settings, or alter startup.

## Cache evidence

Read-only inspection found 78 app-cache mappings, resolving to 56 PNG and 22 JPEG
files. Files are UID/GID 311:311, mode 0640. Cache filenames are UUID-shaped and
have **no filename extension**; format must come from content, not suffixes.
`local_url` uses `file:///APPS/hisenseUI_applications/UI/launcher/cache/<UUID>`.
The recovered `Se()` preset mapper chooses `showInfo.frontPic`, not an app launch
URL. Image cache entries are still neither installed-app proof nor launch
permission.

`backends/directfb-launcher/native_artwork.cjs` now provides data-only cached
image planning/import. It performs no network requests, SDK calls, layout or
scene generation. Source and destination directory descriptors anchor access;
input files must be bounded regular, single-link, correctly owned files without
symlinks. The importer validates exact FRA1 output dimensions/length and publishes
content-addressed `photo_*` assets. Explicit descriptor chmod avoids the observed
supervisor-umask trap. A rotating four-file budget prevents malformed first
entries from starving later artwork and bounds cached reads as well as decoding.
The cache retains at most 192 owned images, below 7 MiB, with delayed deletion of
unreferenced owned inodes.

The existing Go image converter adds bounded stdin/stdout operation, retaining
its PNG/JPEG size limits and parent-death signal. The supervisor verifies its
binary hash/ownership, executes the verified inode through FD3, supplies no
source paths or model/credential descriptors, drops to UID/GID 311, and checks
actual child UID/GID, supplementary groups and zero effective capabilities
before supplying image data. Decode timeout/cancellation waits for child exit.
Only the pinned decoder binary itself is inherited as FD3.

Packaging now retains the ARM native image decoder for this variant. Supervision
plans artwork alongside metadata publication, permits decoding only while the
native interface is drawing with a matching process identity and at least
262144 KiB available memory, and cancels decoding on lifecycle departure.
Recovery waits for artwork shutdown. Rendering and scene ownership remain C++.
A subsequent data-only TV check exercised the actual ARM decoder and these exact
modules while stock UI stayed running. It planned cached artwork for all 50
catalog entries, decoded/published the bounded first batch of four, and republished
the 50-entry catalog. The decoder's runtime identity checks passed. The receipt
`server/keys/native-device-contracts/artwork-5de46adedb76.json` records unchanged
boot/stock and lower-service identities and complete owned-stage removal. Decoder
SHA256: `2298bf0d4d2f14c17da264fa3210857f2e778a7086429d0417a76a6a13a56a16`.
This did not touch GUI/model operations and does not claim integrated artwork
rendering or conversion of every cached image.

Focused validation: 16 artwork/catalog tests passed, including real execution of
the pinned stream decoder on the host, ownership admission, restrictive umask,
malformed/traversal/ambiguous mappings, bounded output, cancellation, fairness and
no artwork-derived app authority. Existing/new Go conversion tests pass.
Supervisor JavaScript and package-script Python syntax checks pass.

## Parallel implementation review

App/source implementations were imported from isolated snapshots only after
hash comparison showed no conflicting canonical changes. Generic app support
remains qualification-gated; the default shared session is still Plex42.

Independent review reproduced an inactive source supervisor blocking a valid
Plex session. The integrated source supervisor now scopes callbacks/ticks to its
own current generation and selection, and retires that ownership after return
or teardown. Tests now use actual source route identities, not a Plex-name shim,
and cover app scheduling before/after source ownership. Seven source test groups
pass under C++11 with strict warnings. A C++17-only aggregate assignment was also
replaced with C++11-compatible field assignment. Fifty-four app/profile/message
regressions and the shared-session host test pass.

A separate settings cancellation/lifetime blocker was sent back to the settings
worker: unresolved cancellation must prevent navigation-driven ownership changes
and graphics release/destruction. Those settings changes are not yet imported
or enabled. All source contracts and non-Plex target operation contracts remain
unqualified; synthetic host success is not target evidence.
