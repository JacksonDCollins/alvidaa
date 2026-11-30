# 89 — Free My TV native rendering and UI integration

Work continues from [the state-layer checkpoint](88-free-my-tv-native-port-start.md).
This is an implementation record, not a claim of completed hardware acceptance.

## Native presentation

A CPU scene renderer now uses FreeType and HarfBuzz for text and bounded ARGB
assets for images. DirectFB presentation locks the owned surface, copies the
completed frame, unlocks and flips it. The same implementation runs in the
software emulator. The existing window creation, hidden-first-frame validation,
focus-loss/cancellation and resource-release paths remain shared in `window.c`.
No browser renderer, WebView, screen-streamed web page or stock GUI is involved.

The first inspected offline frame showed the archived For You/tab/shelf design,
clock and source artwork. It reported zero missing glyphs and released all four
emulated display resources. A subsequent interactive test navigated into the
drawer and back, launched the Plex stand-in through the actual shared C++ session
controller, released the display, and reacquired it after the owned return.
This is emulator lifecycle evidence, not another real-Plex hardware result.

The renderer loads the original Inter font plus OFL fallback fonts for Hindi,
Thai and CJK. CJK fallback is Noto Sans CJK SC Regular, release `Sans2.004`,
SHA-256 `2c76254f6fc379fddfce0a7e84fb5385bb135d3e399294f6eeb6680d0365b74b`.
The retained release license SHA-256 is
`6a73f9541c2de74158c0e7cf6b0a58ef774f5a780bf191f2d7ec9cc53efe2bf2`.
These were fetched on the build host, not the TV. Build manifests retain hashes
of the generated assets and license files.

The TV's lack of ICU requires more than catalogue strings. The port reuses the
existing generated locale-table adapter for dates/numbers and adds cardinal
rules for the 25 pinned catalogues. The initial comparison against host ICU,
covering 0–999, fractional values and million boundaries, found no differences.
Native glyph/shaping and complete screen tests are still being expanded.

## Firmware candidate and ownership

The optional native UI mode uses separate, inherited directory descriptors for
static assets and writable scene/cache data. UI interpretation cannot grant an
app launch: a short-lived, one-use token comes from an owned native OK press,
and the unchanged native model/session admission still checks Plex policy and
resources. UI workers do not register a launcher identity. The worker drops
root and supplementary groups before loading UI/feed code.

A separate ARM candidate was built using the retained HarfBuzz sources and
static font/image dependencies. Its first build was 2,042,804 bytes. It did not
replace the accepted trial executable. Dynamic dependencies remain the system
C/C++/math/thread/loader libraries, not a new Qt or browser runtime.

A read-only SSH probe found the required GLIBC 2.29 version tags in the TV's
libc/libm. This is **not** a runtime loading or full symbol-resolution test.
The first probe omitted `LD_LIBRARY_PATH` and Phoenix failed with
`libapp-manager-client.so: cannot open shared object file`; repeating it with
the established `/lib:/usr/local/lib:/basic/lib` path succeeded. No wake packet,
app launch/stop, GUI takeover, persistent startup or configuration change was
performed for this ABI probe.

## Subsequent offline verification

The final run at this checkpoint passed **170 JavaScript tests, 20 native tests
and the Go image-decoder tests**, plus repository and whitespace checks. The
native suite still includes 92 injected window failures and the real
process/gate/fd5 harness with an emulated vendor ABI. All 25 settings catalogues
reported zero missing glyphs in the real C renderer. Two emulator Plex cycles
released and reacquired that same renderer through the shared C++ controller.

The rebuilt ARM candidate is 2,048,224 bytes, SHA-256
`0f72ac04357d06b80a85bdba1f3853c080ecdf7261ccc902042282e3b5e9251c`.
This remains a separate, undeployed candidate. A scoped LSP probe reported no
errors, but confirmed only two files clean and left 17 unconfirmed; compilation
and tests, not that inconclusive probe, are the validation evidence.

Tests found and fixed three integration traps:

- A release receipt could supersede the press sequence before the UI worker's
  selection reply arrived. The broker now keeps a distinct, one-use OK token;
  its release does not invalidate the same gesture.
- A completed image download did not change scene command bytes, so hash-based
  redraw suppression hid the newly available artwork. Image completion now
  forces a new revision. Static assets and mutable pictures have separate FDs.
- Pointer input could arrive after state changed but before the new C frame was
  displayed. `FMTV2` carries a rendered revision; stale pointer input is denied.

Every-minute geometry checks also caught a screensaver caption extending ten
pixels past the right edge. The caption and long-drawer viewport are bounded.
Image tests verify actual ARGB-to-BMP pixels, not just receipt counts. Converter
cancellation and parent-death handling prevent work surviving a closed UI worker.
Settings now use source-style graphical toggles rather than untranslated On/Off
fallback labels. Native home/settings screenshots were inspected locally;
fixed-data comparisons of all screens with upstream are still outstanding.

## Acceptance boundary

The two-cycle real-Plex result in finding 87 remains the accepted hardware
baseline. The new UI has not replaced that baseline or gained acceptance for
physical input, playback/audio, additional app/source/settings operations or
persistent startup. Those boundaries remain explicit while implementation and
offline validation continue.
