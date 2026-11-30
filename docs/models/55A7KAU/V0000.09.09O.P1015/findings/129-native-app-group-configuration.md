# Native app-group editing and effective visibility

The native C++ shell now exposes Home settings → App groups, with create/rename
through the existing native keyboard, membership editing, and cancel-first
delete confirmation. It uses the existing owned preference file and its bounds:
32 groups, 80-byte names, 128 saved members per group. Group/member ordering and
first-group duplicate precedence are retained. Hidden apps do not become visible
through membership; missing catalog IDs remain removable as unavailable members.

Visibility labels now follow the same only-list precedence as the Apps overlay.
While a nonempty only-list is active, visibility edits explain that it must be
cleared first. Clearing preserves the hidden list. No empty-allowlist-as-show-none
semantics were invented. Favorites remain independent.

Pre-rename save failures preserve the prior file/model and permit retry. A
successful rename followed by failed directory sync instead adopts the committed
model and reports uncertain restart durability; it does not claim rollback.
Group drafts/delete confirmations are discarded when restoring a view checkpoint.

## Parent review correction

The first implementation could edit the wrong app after a live catalog reorder:
its membership page retained an index rather than the selected app identity.
Parent added a failing reproduction, then retained row identity across catalog
replacement for membership and visibility pages. Added cases cover reorder in
both pages and retention of a removed app's saved-membership row.

## Validation and limits

- Canonical native suite: **67 tests passed**, including **17 executable group
  scenarios**, with real raster assets and no reported skips.
- Parent red/green logs: `/tmp/groups-parent-red.log` and
  `/tmp/groups-parent-green.log`; canonical log `/tmp/groups-canonical-tests.log`.
- Four-file baseline-checked import; prior files preserved under
  `/tmp/groups-import-8ttai04s/backup/`.
- ARM candidate008: 2,409,956 bytes, SHA256
  `c64c2869f658d3e13a6865cf0e052ccabea7f24170362ea06d51cc51e8649e45`.
  Build log `/tmp/groups-canonical-arm.log`. **Not deployed.**

No vendor actions, TV access, PIN reads, reboot or startup changes occurred.
Keyboard entry still uses the existing ASCII layout; stored UTF-8 names remain
supported. Direct group reordering and per-entry only-list editing are not
provided. These host/build results do not qualify physical input, source switching,
device settings or full replacement. The isolated worker's incomplete standalone
syntax probe lacked Boost headers; the configured parent ARM build succeeded
without removing required production includes.
