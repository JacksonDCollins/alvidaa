# Native alvidaa first TV frame and settings readback

## Scope and candidate

The operator requested full completion, including the entire native VIDAA settings
replacement, and authorized TV access. This checkpoint is **partial integration**,
not completion of that request.

The native candidate is 2,213,056 bytes, SHA256
`5be4bda951e6a80e0277e314d3aa1ec47991a3a21d139919c73ccc034a00a179`.
It adds no GLIBC/GLIBCXX/CXXABI symbol versions relative to the qualified Home-fixed
Free My TV baseline. An intermediate use of `sscanf` added GLIBC_2.7; bounded
manual parsing removed that avoidable requirement before deployment.

The native TV-settings page displays the nine sound/picture controls recorded in
finding 100. Values and ranges come from native model access, cached for 500 ms.
Change requests use compiled control IDs and relative directions, fresh policy
and range checks, and current owned key context. Metadata cannot supply a model
key or grant write permission. General network, tuning, parental and other
settings screens are not implemented by this first panel.

## Trial and real-device evidence

The old Home-fixed session `fmtv-20261116T011203Z` was stopped through its verified
host stop marker. Guarded recovery and independent verification confirmed stock
UI, unchanged lower-service identities, same boot and removed startup override.
No historical PID was signalled.

Trial `fmtv-20261116T072533Z` then reached a native first frame and interactive-ready
state. The publisher reported available device metadata, and the GUI had no
JavaScript UI worker. Private evidence is under
`server/keys/native-plex-profile/trials/` with that trial prefix.

The initial screenshot exposed a real publication bug: the root supervisor's
umask reduced requested catalog mode 0444 to **0440**, owned by root/group 0.
UID/GID 311 could not read it, producing a catalog-unavailable toast despite the
publisher having completed successfully. Both startup publication and periodic
publication now apply `fchmod` to the open file descriptor, explicitly setting
0444 inside the existing private mode-0700 state directory. This does not use a
path-based chmod susceptible to symlink replacement. A restrictive-umask test
covers publication readability; all six catalog tests passed.

For this live trial, the exact catalog inode was corrected after checking the
candidate executable hash, live executable identity, owner/group, file type,
link count and bounded size. The subsequent screenshot showed the native home
without the catalog error. A first repair attempt expected mode 0400 and rejected
the actual 0440 mode before changing anything; inspection established the real
mode before retrying.

A bounded navigation sequence was injected through the previously used IR-device
event path after checking the device identity and candidate. It opened the native
TV-settings panel, which displayed actual model values including volume 13,
mute off, balance 0, headphone volume 10, lip sync 3 and backlight/brightness 50.
This is software-injected navigation, **not physical-remote acceptance**. It did
not change a setting value. No settings-write, non-Plex launch or source-switch
qualification is claimed.

## Checks and teardown

- Focused native UI smoke passed, including the new settings page, owned action
  dispatch, held-key suppression and unavailable-control rejection.
- Native settings bounds/direction tests passed.
- ARM compilation and ABI-version comparison passed.
- The full regression suite was not run. Active LSP checks confirmed one of four
  paths clean; three were unconfirmed, not blanket clean.

The new trial was stopped using its own verified stop marker. Recovery reported
success with no trial/upload errors. A separate SSH check confirmed all of:
unchanged boot, unchanged lower-service PID/start identities, exactly the stock
roles, no startup override, original startup-script hash, and removed trial stage.
The TV is on stock UI. No reboot, persistent installation or commit occurred.

Remaining work includes live artwork refresh, source switching and owned return,
non-Plex lifecycle, the full settings hierarchy, and device qualification of
settings mutations. Neither the 50-entry catalog nor the first settings panel
establishes completion of those features.
