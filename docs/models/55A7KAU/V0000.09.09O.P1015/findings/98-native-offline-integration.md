# Native alvidaa: offline integration follow-up

This follow-up changes local source and builds only. No TV commands, deployment,
reboot, startup changes, or interruption of the existing temporary Free My TV
session were performed. Everything remains uncommitted. The full suite is deferred
at the operator's request; compilation is not hardware acceptance.

## Implemented

- Data-only catalog importer (`backends/directfb-launcher/alvidaa/catalog.cjs`),
  wired into static asset preparation, emulator CLI and private offline packager.
  It accepts local app/input snapshots, validates bounded metadata, strips unrelated
  fields, and optionally converts local PNG/JPEG artwork to hashed native assets.
  It does not load the stock SDK or fetch URLs.
- Imported catalogs explicitly carry snapshot status. Saved input status is labeled
  SAVED and cannot start automatic switching. Missing signal information is UNKNOWN,
  not a fabricated no-signal result. Locked entries are rejected before dispatch;
  metadata still cannot grant device authority.
- Emulator view checkpoint/restore across display-process replacement. Private
  session state preserves page, selection and keyboard draft separately from durable
  preferences. Firmware keeps its existing in-memory controller lifecycle.
- Standard DirectFB digit symbols reach the native controller, with browser numeric
  transport as well. No vendor scancodes were guessed. Delivery on the physical
  remote has not been verified.
- UTF-8 rename limits count characters, and app focus survives recent-order rebuilds
  by identity. Browser pointer coordinates are converted to integer native pixels;
  pointer frame tags advance after image load, not merely after a state poll.
  Stale frame-image requests are rejected.
- Full-size opaque untinted images have a row-copy raster path instead of per-pixel
  bilinear interpolation and alpha blending. Other image modes retain the existing
  path. This is a code optimization, not a measured TV speedup.

## Build discoveries

The digit route initially failed the ARM build because the `launcher_key` function
name hides the enum type in C++. The cast now explicitly names `enum launcher_key`.

The extra `GLIBCXX_3.4.20` requirement came from checked string operations in the
native shell, including backspace's suffix erase. Using bounded construction and
resize preserves those operations without introducing that newer throw helper.
The final ELF has **no additional GLIBC/GLIBCXX/CXXABI version requirements** versus
`fmtv-home-candidate`; the shared-library set also has no additions. This comparison
is not proof of complete target compatibility.

Final ARM candidate:

- 2,191,208 bytes
- SHA256 `1798fdea0d656fd6cb934e25f1986c0feb25096139b929d1fdcea157d6e9ed4a`
- Private export: `replacement-trial-001/alvidaa-offline-bundle-v3/`
- 68 payload files, 46,663,483 bytes excluding `files.json`
- No `.js`, `.cjs` or `.html` UI files in the export
- Export report explicitly says `offline-native`, `execute:false`

The export uses the default Plex-only catalog; it does not invent an installed-app
or input inventory. The importer can prepare a separate package from an explicit
local snapshot using `--catalog FILE --art-root DIRECTORY`.

## Still unfinished

A complete device replacement is **not** claimed. Live app/input discovery,
non-Plex application lifecycle adapters, physical source switching, native TV
settings and vendor TTS remain unconnected/unqualified.

Read-only inspection of saved firmware JavaScript found SDK-level
`getCurrentShowApps`, `getAllInputsData`, `getPhysicalInputInfo`, and `changeSourceTo`
entry points. Those are not standalone native contracts. Saved model-library
strings identify source keys but do not establish the complete typed catalog and
switch-policy ABI. The saved TTS library exposes framework listeners and structured
messages, not a sufficient verified standalone speech binding. No guessed calls
were added and no libraries were executed during this inspection.

The existing physical Plex gesture/profile/policy gate is unchanged. Catalog rows
cannot enable arbitrary apps, source actions, settings or TTS. Stock Home/app206 is
not used as a fallback to manufacture an owned return.

## Checks and deferred work

Host and ARM compilation and JavaScript/Python syntax checks succeeded. An active
LSP probe confirmed three of five source files clean; two timed out, so that probe
is not blanket validation. Unrelated cached pairing, HE40 recon and site-generator
findings were explicitly deferred, not fixed or declared clean.

New catalog validation checks, view/lock smoke assertions and an opaque-blit versus
interpolation regression case were added **but not run**. Run those with the full
suite later, including emulator owned return, failure recovery, pointer freshness,
UTF-8 editing, numeric input and snapshot behavior. Then separately qualify the
remaining device contracts before enabling actions, and obtain authorization before
interrupting the currently running temporary TV session. Hardware performance and
acceptance remain outstanding.
