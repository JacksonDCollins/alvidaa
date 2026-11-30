# Native device contracts: resumed TV work

The operator authorized TV access again to finish the native integration. Work
remains uncommitted and temporary; no reboot-based reset or persistent startup
installation is authorized by this follow-up.

## Current ownership and read-only probe

The previously running Home-fixed Free My TV session is still active. Its process
name is `hisenseUI`, but `/proc/<pid>/exe` identifies the owned replacement under
`/dev/shm/alvidaa-replacement-…/replacement`, not the stock executable. UID/GID
are 311 with zero effective capabilities. The boot ID remains
`543b59ed-f384-44d1-90cb-b1d397d5d9e3`. Process names alone cannot establish stock
restoration.

The existing bounded native query was extended with `--native-device-read-only`:
no registration, focus, graphics, input, setters, launch or action invocation.
The host controller pins the active replacement's binary as well as the existing
vendor libraries, compares lower-service and UI process identities before/after,
and removes its owned temporary stage. Query receipts are private under
`server/keys/native-device-contracts/`.

The first device query completed with exit 0, unchanged process identities and
stage removal. The existing temporary UI was not stopped or replaced.

## Newly recovered SDK definitions

The saved firmware archive contains the complete SDK at
`hisenseUI/static/js/sdk.js` inside the stock `hisenseUI.tar.gz`. Earlier isolated
app captures did not include this module. It supplies exact model keys and field
mappings; there is no need to infer them from shared-library names.

- `kilby.sl2.vstr.source.input.name` is model type **4**, a string vector grouped
  in fours: source ID, signal code, rename, source type. The SDK interprets signal
  code **2** as present.
- `kilby.sl2.cec.input.names` is also type 4. Entries are `sourceId-deviceName`;
  split only at the first hyphen.
- Source blocking combines parental switch mode plus
  `kilby.sl2.str.parental.lock.inputSource`, and hotel mode plus
  `kilby.sl2.str.hotelmode.source.lock`. Metadata cannot replace fresh action policy.
- The live read returned TV, AVS, HDMI1, HDMI2 and HDMI3; all reported signal code
  0 at that instant. CEC names were present for two HDMI sources. Current input
  was HDMI3. Parental and hotel modes both read 0.
- The exact vector getters are `AccessVectorStringImpl::getSize(int&)` and
  `getVector(std::vector<std::string>&)`. The read-only query verified the same
  primary-interface offset and C++11 string ABI used by existing model access.

Speech uses model action `kilby.sl2.action.tts.start` with one text argument and
`kilby.sl2.action.tts.stop` with no arguments. The SDK has support, menu-audio and
focus-audio controls; these must be respected, not forced on. During this query,
TTS support and menu audio both read 0, focus audio read 1 and language was `eng`.
No speech or setting mutation was attempted.

## App catalog trap

`launcher/AllAppsData` contains cloud tiles, not authoritative native runtime IDs.
For example, the Netflix cloud tile ID was 356, while the SDK's native application
constant is 1. Do not turn those tile IDs directly into native launch authority.
The stock service's `Se()` mapping uses **`tile.appInfo.unifiedAppName`** for
runtime IDs and `tile.showInfo.title` for names. Its `we()` collector uses the
first column and skips entries without an app URL. The appconfig index is a
separate download/config index, not proof that every entry is installed.

The stock service merges installed `AppInfo` rows (`Id`, `Title`, `URL`,
`StoreType`) with cached `brugerInfo.json.storeApps`. On this TV,
`/APPS/websdk/Appinfo.json` is UID 314 / GID 713 / mode 0660; the native renderer's
existing UID/groups do not grant access. Do not expand its groups just to read
this metadata. `AllAppsData` and `brugerInfo.json` are UID/GID 311, mode 0640.
The `cache_appindex.json` and `cache_storeindex.json` files are **image URL
mapping arrays**, not app catalogs. None of these mutable metadata files grants
launch authority; visibility, fresh policy and independent profile validation
still need integration.

## Other traps and remaining work

The Phoenix Node executable requires the target library search path even for a
built-in-filesystem-only inspection. Calling it without that path failed with
missing `libapp-manager-client.so`; retrying with the established library path
worked without loading the SDK or interacting with the UI.

The build recipe needs pyelftools. The default Python environments did not have
it; the existing native ABI virtual environment built the probe successfully.

The SDK's `setCurrentSource()` constructs a source-switch request containing
`[timestamp, 9, sourceId, 1]`, optionally followed by serialized options. Its
wrapper also checks timeshift and changes main-play blocking. Recovering this
argument list does not qualify bypassing those policies or establish owned
source return; no source-switch action was invoked in this investigation.

## Native code follow-up

The candidate now polls physical-input metadata while drawing. The native shell
overlays those inputs, uses CEC names for otherwise generic labels, preserves
custom names and expires live freshness on query failure. Repeated identical
metadata does not reset idle time. Digit enum values are explicit, without
inventing vendor key codes.

Native focus/error announcements are connected through the C API to a debounced
speech hook. Submission requires current launcher ownership plus support,
menu-audio and focus-audio flags all equal to 1. The implementation does not
change those flags. The captured disabled flags therefore prevent submission;
this is not an audible speech qualification.

The focused host smoke and ARM compilation passed after these changes. The
candidate is 2,207,432 bytes, SHA256
`0c2b2fa03b80b9919dfd52eb49d4a440f11c6f688f3983ea34cf31e865b855ff`.
The full suite was not run and this candidate has not been deployed. The original
temporary Home-fixed session was not interrupted.

This is still **not completion of the full port**. Live app catalog/artwork,
source switching and owned return, non-Plex app lifecycle, native TV settings,
and target qualification of the new input/speech code remain tracked work.
No stock-Home fallback is permitted to disguise an owned return, and no capability
is enabled solely because a model key exists.
