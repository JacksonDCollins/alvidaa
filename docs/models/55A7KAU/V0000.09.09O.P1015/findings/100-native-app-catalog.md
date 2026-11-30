# Native launcher: device catalog publication

The native-mode supervisor now has a data-only catalog publisher in
`backends/directfb-launcher/native_catalog.cjs`. It reads bounded vendor JSON,
normalizes app IDs/names/lock indicators and atomically publishes `catalog.json`
to the existing private native state directory. The C++ shell continues to own
layout, input and rendering; no stock SDK or JavaScript UI worker is loaded.

The temporary takeover supervisor refreshes metadata every two seconds, emits
availability transitions without exposing vendor URLs, and stops publication
before recovery. Errors preserve the last complete snapshot. App data remains
explicitly a snapshot of vendor files, not proof of installation, availability,
consent or launch authority. Source freshness still comes from native model
queries. Existing packaged artwork is retained by runtime app identity; automatic
artwork refresh is not implemented by this change.

## Device evidence and traps

A standalone invocation of the same publisher on the TV produced **50 apps**,
with Netflix runtime ID **1**, Plex present and a successful unchanged refresh.
Its owned temporary directory and publication were removed afterward. This
exercise did not load a GUI, invoke a model action, stop the running session or
change startup files. It does not establish that all 50 apps can launch.

The first invocation rejected the installed catalog because it contained the
launcher entry `vidaa-home`, not a numeric vendor app ID. The adapter now excludes
that launcher entry before numeric-ID validation, as well as stock Home ID 206.
A regression assertion covers this case. No attempt was made to launch either
Home entry or to use stock restoration as owned return.

`Appinfo.json` is read by the existing privileged supervisor, not by granting
additional groups to the renderer. The publisher checks expected UID/GID,
regular-file identity, size, UTF-8 and before/after file metadata; reads are
bounded even if a file grows. It does not copy URL, token, package or action fields
into the UI catalog. Cloud tile IDs are never used as runtime IDs.

The focused five-test metadata suite passed. Supervisor JavaScript syntax passed.
The integrated native UI candidate has not yet been deployed; source lifecycle,
non-Plex lifecycle, native TV settings and artwork refresh remain unfinished.
No full-suite or persistent-installation claim follows from this checkpoint.

## Expanded settings requirement

The operator explicitly selected the entire native VIDAA settings replacement,
including network setup, channel tuning, parental dialogs and the broader settings
hierarchy. A small everyday-controls panel is not completion of that requirement.
Stock-UI fallback, reboot/reset testing and OTA staging writes remain excluded.

The saved archive has 258 settings JavaScript modules totaling 1,943,874 bytes.
A private lexical inventory records their hashes and 1,692 candidate method names;
these names are not 1,692 qualified native contracts. Those modules contain no
direct `kilby.*` strings: contract recovery must follow their SDK wrappers.
The pinned RPC library exports integer `setValue(int)`, string
`setValue(const std::string&)` and vector-element setters. Exported symbols alone
are not write permission or runtime qualification; no setter was invoked here.

### Numeric settings range qualification

The bounded read-only probe subsequently verified the integer `getMin()` and
`getMax()` ABI on the TV, alongside current values inside each reported range:

| Control | Minimum | Maximum |
| --- | ---: | ---: |
| Main volume | 0 | 100 |
| Main mute | 0 | 1 |
| Balance | -50 | 50 |
| Headphone volume | 0 | 100 |
| Lip sync | 0 | 10 |
| Backlight | 0 | 100 |
| Brightness | 0 | 100 |
| Contrast | 0 | 100 |
| Sharpness | 0 | 100 |

The probe itself initially completed successfully, but its host receipt checker
rejected the new `device-range` records. The checker now validates the exact
ordered property list, integer fields and value/range consistency before filtering
those records from the existing lifecycle sequence. The rerun passed with unchanged
process identities and owned-stage cleanup.

`native_settings.hpp` records these explicit bounded controls. Candidate model
service methods read ranges/values and implement constrained relative changes,
with fresh existing policy checks and no caller-supplied model key. A focused
host test covers invalid IDs/directions, range expansion, overflow-sized values,
clamping and mute toggling. That test and the ARM build passed. These methods are
not connected to UI actions yet, and no settings write has been executed on the
TV. This is foundational code, not the full settings UI or write qualification.
