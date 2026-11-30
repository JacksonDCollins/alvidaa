# Native alvidaa shell

Source: carteakey/alvidaa `28e771c8fbb6e10bbbfc5a3a63d78a2e9a614163`.
`reference/` is an immutable design/behavior reference, never executed by the shell.
See `sources.json` and the upstream MIT notice. The actual source, rather than
older prose, specifies **six 264×180 dock tiles** and a **seven-column app overlay**.

## Implementation contract

- Native C++ state, input, preferences, layout and animation; native C
  FreeType/HarfBuzz rasterization and owned DirectFB presentation.
- No Vue, browser, DOM, JavaScript controller/layout, scene-file producer or
  JavaScript UI worker. A non-rendering transport/policy broker may remain.
- Input dock, signal status, last-used/smart focus, number shortcuts, device
  silhouettes, background art, clock/date, second-view shortcuts/favorites.
- App overlay with filtering, stable recent ordering, named groups and focus.
- Home settings, visibility, five favorites, input renaming/reset, native
  six-column keyboard, only-list clearing, idle and auto-switch settings.
- Bounded atomic owned preferences; unavailable actions are explicit. The
  native shell never uses stock Home to manufacture a successful app return.
- Retain the existing bootstrap, privileges, input ownership, graphics release,
  Plex consent/profile validation, correlated Home/Exit return and restoration.
- Catalog metadata is data only: it cannot grant permission to launch an app,
  switch an input, open vendor settings or speak through a vendor TTS service.
- Existing TV hardware services remain. This replaces the GUI framework, not
  the kernel, video/audio drivers or protected playback implementation.

Work is in the current repository, uncommitted. The already running interactive
session is not modified by this port. Deployment and startup changes are separate.
