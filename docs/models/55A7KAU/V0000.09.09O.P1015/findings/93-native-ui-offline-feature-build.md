# Native UI offline feature build

The operator redirected work from further visual-comparison campaigns to implementing the remaining port, and explicitly selected **offline implementation only**. No TV connection, trial, wake, reboot or persistent change was made.

## Implemented

- Native photo crossfade (2.4 seconds), gradual zoom/pan (24 seconds), the existing 12-second photo rotation, bottom shading and glass clock panel.
- Rounded native vertical gradients for the home background, shelf, app tiles and sheets.
- Measured text centering and right alignment through the same HarfBuzz/FreeType path, including fallback-font runs. Shelf names no longer rely on estimated string widths.
- Drawer icons, disconnected-input styling and separation between inputs and shortcuts.
- Shelf scrolling that preserves the viewport when moving back through already visible apps, with overflow indicators.
- Dark app sheets with branded tiles; larger settings text and right-aligned values.
- Price/change columns, change colors, and expansion of the weather panel when quote widgets are disabled.
- Saver artwork is prioritized during cache eviction without increasing the cache budget. Clock-only saver activation redraws immediately without continual animation updates.

Photo animation is scheduled at 100 ms intervals; ordinary static home updates remain minute-based. The actual rate achievable on the TV is not measured by this offline build.

## Renderer and package

FMTV2 gained bounded operations 5 (photo opacity/crop motion), 6/7 (center/right-aligned text) and 8 (rounded vertical gradient). Existing geometry, asset-path and total-work bounds remain. Older renderers reject these operations; the private packager now requires an explicit compatible build receipt rather than accidentally combining new UI code with the earlier hardware-qualified executable.

The native compiler caught a misleading-indentation warning during implementation; it was corrected before producing the builds. The shared host renderer compiled and ran a combined animation/gradient/aligned-text scene. The ARM renderer built successfully, and the exported package's UI worker started successfully. No additional screenshot-comparison campaign was run.

- ARM executable: **2,048,288 bytes**
- SHA256: `64541ceb1075bf421b9d39d15a486c01ab6cd1e0e3c097dcad60733c84722b0d`
- Private candidate: `firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/fmtv-offline-candidate/`
- Private exported bundle: `firmware/55a7kau-09.09o/directfb-launcher/replacement-trial-001/fmtv-offline-bundle/`
- Payload: **151 files, 33,131,850 bytes**, plus the exported `files.json` inventory.

The build script accepts `--output`; the package script accepts `--candidate` and `--bundle`. Export refuses an existing destination and cannot be combined with `--execute`. Host-only comparison tooling is excluded from the TV bundle. Both the accepted legacy binary and the earlier hardware-qualified UI candidate are preserved.

## Device boundary

The native UI continues to use explicit action capabilities and the existing ownership/policy boundary. Additional app/input/TV-settings actions remain disabled until their exact firmware contracts are qualified. This build does not confer new hardware qualification, authorize playback, or install a persistent launcher.
