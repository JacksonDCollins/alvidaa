# 88 — Free My TV native port: source and state-layer checkpoint

The requested scope is a full Free My TV feature port to the DirectFB launcher,
using the retained source rather than fetching a different upstream revision.
This checkpoint is **not a completed port or hardware acceptance**.

## Source and behavior

The retained `felipericardo/tv-launcher` revision is
`f2d984c51edca1544e39f2d44cdf86b75b0b6703`. All 57 manifest files matched their
SHA-256 entries (1,250,031 bytes). The upstream snapshot remains unchanged.
MIT attribution is retained beside the new state modules; font/icon licensing
must also accompany any eventual packaged assets.

The first headless modules reuse the pinned upstream localization helpers and
port shelf selection/editor behavior, menu/settings navigation, preference save
hooks, duplicate-key handling and idle/visibility state. A source detail worth
preserving: the All Apps grid contains apps **not already in the shelf**;
default shelf order follows brand matching rather than blindly taking every
installed app in its catalogue order. Changing configured shelf names resets a
saved order once, using the upstream `shelfConfig` marker.

Display records do not authorize operations: capability sets default to empty,
app identity survives shelf reordering, and vendor launch payloads/credentials
are excluded from scene-facing catalogue data. These hooks have not been wired
to real app or settings operations.

## Validation and remaining work

- 13 new headless state/localization tests pass.
- Full public DirectFB/emulator suite: 157 JavaScript tests and 19 native tests
  pass, including the existing process/graphics lifecycle checks.
- Repository and whitespace checks pass.
- No TV interaction, deployment or persistent startup change was performed.

The DirectFB renderer and visible emulator still use the six-tile prototype.
Native fonts/shaping/images, scene integration, pointer and geometry-dependent
navigation, durable preferences, clock/live feeds, screensaver presentation and
qualified TV adapters are still pending. Availability of translated strings on
the host does not prove glyph coverage or localized date formatting on the TV.
The accepted Plex lifecycle is unchanged, and physical remote/playback acceptance
remains deferred by the operator.

See the [native port checklist](../../../../../backends/directfb-launcher/FREE-MY-TV-PORT.md)
for the full scope and implementation status.
