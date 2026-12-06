# GPU renderer on the TV: works, but slower than the CPU path (2026-12-01)

Three unattended navigation trials (`run-fmtv.py --execute --navigation-only`)
of the binary built with the Bootlin GCC 8.4 toolchain
(`tv-runner/setup-arm-runtime.py`). Each trial captured the dock and the Apps
grid with the vendor screenshot tool and restored stock `hisenseUI` on the same
boot.

| Trial | Renderer line from the UI process | Result |
| --- | --- | --- |
| `fmtv-20261201T051336Z`, `--gpu off` | `gpu=disabled` | pass |
| `fmtv-20261201T051511Z`, `--gpu auto` | `gpu=unavailable step=egl-init` | pass on CPU fallback |
| `fmtv-20261201T051738Z`, `--gpu auto`, mali group kept | `gpu=active gl=3.2 platform=0x3ff1` | pass, 9 of 9 frames on the GPU |

## Trap: the UI process could not open the Mali driver

`/dev/mali0` is `root:mali` (gid 3016, 0660). The launcher's UI process keeps
only groups 3010 and 3013, so `eglInitialize` failed with the driver message
"Failed creating base context during opening of kernel driver". Stock
`hisenseUI` holds 3016. `native_replacement.cpp` now keeps 3016 as well, only
when `ALVIDAA_GPU` is not `0` and the node matches root:3016 with group
read/write. The earlier EGL probes (findings 34 and 35 on the research branch)
ran as root, which hid this.

The failed trial is also the first evidence that the fallback worked on the TV:
the launcher drew every frame on the CPU and the trial passed. (The redesign
below removes the fallback; this case now ends the UI with
`gpu=failed step=egl-init`.)

## Frame times on the TV (milliseconds, `renderMicros` per frame)

| Frame | CPU (stage 1 caches) | GPU |
| --- | ---: | ---: |
| First frame | 107 to 125 | 307 |
| Dock with inputs | 182 to 195 | 220 |
| Second page, each step | 2.5 to 31 | 43 to 166 |
| Apps grid, first draw | 163 to 183 | 518 |
| Apps grid, focus move | 19 to 24 | 22 to 37 |

The GPU path is slower in every row. It draws offscreen and reads the pixels
back with `glReadPixels`; the readback and first-use texture uploads cost more
on this Mali than the CPU drawing they replace. The host benchmark that showed
a gain ran on a software GL driver and does not predict the TV.

`run-fmtv.py --gpu` therefore defaulted to `off` at the time (changed by the
redesign below). The before-optimisation figure
for an Apps grid frame was about 700 ms (finding 141), so the CPU stage 1 work
is the real gain: about 170 ms for a first draw and about 20 ms per focus move.

## Picture check

The dock capture from the CPU run and the GPU run differ by at most 2 levels
per channel outside the clock. The Apps grid captures differ only where app
icons had finished loading in one run and not the other.

## Open

- A direct EGL window surface would avoid the readback and is the only route
  left by which the GPU could win. It has never been tried on this TV.
- Timings are from one run each; the TV was busy (stock `hisenseUI` and AirPlay
  were using CPU before takeover).
- Full-screen animated photos, where the host showed the largest gain, were
  not exercised on the TV.
- Navigation only: no app launch, input switch or settings run on this binary.

## Direct presentation (same day, later)

`ALVIDAA_GPU=direct` (`run-fmtv.py --gpu direct`) removes the readback and the
CPU frame copy: an EGL window surface is created on the launcher's DirectFB
window surface, the offscreen framebuffer is put on it with one full-screen
pass, and `eglSwapBuffers` presents. Four navigation trials passed
(`fmtv-20261201T062331Z`, `T063723Z`, `T063838Z` and one more), captures
correct, stock restored each time.

What the driver reported: config `0x1`, RGBA 8/8/8/8, surface type `0x407`,
swap behaviour `destroyed`, no buffer-age extension, swap interval range 0 to 1.
`eglCreateWindowSurface` works on a slave DirectFB window surface with a NULL
native display.

End to end, with the CPU path's lock/copy/flip now timed as well
(`fmtv-20261201T063608Z`):

| ms | CPU | GPU direct |
| --- | ---: | ---: |
| Apps grid focus move, draw | 22 to 43 | |
| Apps grid focus move, lock/copy/flip | 24 average, 40 worst | |
| Apps grid focus move, total | about 45 to 65 | 38 to 58 |
| First frame, total | about 140 | 290 to 320 |
| Apps grid first draw, total | about 205 | 410 to 520 |

Where the GPU time goes: texture uploads about 400 ms in total over the trial
(`glTexImage2D` is slow on this Mali); start-up about 155 ms each time the
raster is opened, which happens on every return to the launcher; the
full-screen pass 15 to 22 ms per frame; `eglSwapBuffers` about 1 ms. The swap
does not wait for vertical sync, and swap interval 0 made no real difference.

So the frame copy did cost about 24 ms per frame on the CPU path, but the
GPU's own final pass costs about the same and its first draws are slower.
Direct mode stayed opt-in and the CPU renderer stayed the default, until the
redesign below.

Not tried: suspend and resume (app launch, input switch) with direct mode on;
drawing the scene straight into the window with no offscreen buffer (every
frame would be a full redraw, because the driver discards the back buffer);
keeping the GPU context and textures alive across suspends.

## Redesign: draw straight into the window, GPU by default (2026-12-02)

- No offscreen framebuffer and no `glReadPixels`: each changed frame is cleared
  and redrawn in full straight into the window surface's back buffer, then
  swapped. Unchanged frames skip the draw and the swap. The full-screen copy
  pass (15 to 22 ms per frame above) is gone, and the tiler never has to
  reload an old frame.
- One shader program and one vertex layout for rectangles, text and images;
  the frame's quads are recorded on the CPU and drawn with one vertex upload
  and one draw call per image texture change. Icons and artwork up to 256 px
  share an RGBA atlas; glyphs go into an R8 atlas with one sub-upload per frame.
  On the TV, draw calls averaged 2.2 to 2.9 per frame (was 93 first draw, 17
  per focus move in the earlier GPU design).
- Uploads: FRA1 bytes go to `glTexSubImage2D` as they are (BGRA swizzled in the
  shader), into `glTexStorage2D` storage; only non-opaque pixels are
  premultiplied on the CPU; glyphs are copied once from FreeType's bitmap.
- The linked program is kept as a driver binary in process memory, so a
  reopen after a suspend skips shader compilation when the driver supports
  `glGetProgramBinary`. Everything EGL/GL is still released on suspend, in the
  same order as before; textures are uploaded again on each reopen.
- The GPU is the default in the native-UI build; `ALVIDAA_GPU=0`
  (`run-fmtv.py --gpu off`) selects the CPU renderer. There is no fallback: a
  GPU failure fails the draw with `fmtv-raster: gpu=failed step=... err=0x...
  renderer=none`, the UI leaves the window loop and exits non-zero (126), and
  the trial supervisor restores stock. The UI keeps the mali group unless
  `ALVIDAA_GPU=0`.

### TV results (six unattended trials on 55A7KAU, same binary)

Six trials passed on the same boot with stock `hisenseUI` restored each time
(`recovery.ok: true`, `sameBoot: true`, `lowerUnchanged: true`,
`stageRemoved: true`, no trial errors):

| Trial | Mode | Key result |
| --- | --- | --- |
| `fmtv-20261202T003524Z` | `--status-only --gpu on` | 3/3 GPU frames, `start=140.02 ms`, `draws_avg=3.0` |
| `fmtv-20261202T003654Z` | `--navigation-only --gpu on` | 12/12 GPU frames, `upload=68.52 ms`, `draws_avg=2.9`, `submit_avg=0.50 ms`, `swap_avg=0.44 ms` |
| `fmtv-20261202T003824Z` | `--navigation-only --gpu on --gpu-finish` | 11/11 GPU frames with `glFinish` before swap (`avg_ms=99.63`, `draws_avg=2.7`) |
| `fmtv-20261202T004000Z` | `--navigation-only --gpu off` | 13 CPU frames, `avg_ms=48.14` + `cpu_present_avg_ms=17.51` (`max=19.36`) |
| `fmtv-20261202T004128Z` | `--source-trial --gpu on` | HDMI3 switch + Home return; `start` dropped `87.96 ms -> 2.68 ms` on gen-2 reopen |
| `fmtv-20261202T004301Z` | `--plex-trial --gpu on` | 50 GPU frames (`avg_ms=24.99`, `draws_avg=2.2`), full DirectFB/EGL teardown, Plex launch/exit, gen-2 reopen (`start` `96.12 ms -> 6.52 ms`, `draws_avg=2.0`) |

Same-day navigation frame times (ms): CPU `renderMicros` excludes
lock/copy/flip, so the CPU column adds the run's `cpu_present_avg_ms`
(`17.51 ms`) for end-to-end totals; `--gpu on` measures CPU time through
asynchronous `eglSwapBuffers`; `--gpu on --gpu-finish` adds `glFinish()` before
swap to measure full Mali completion:

| Frame | CPU total (`--gpu off`, draw + ~17.5 ms present) | GPU async swap (`--gpu on`) | GPU finished (`--gpu on --gpu-finish`) |
| --- | ---: | ---: | ---: |
| First frame | ~128 (`110.2` draw) | 202.1 (incl. `104.4` start) | 243.6 (incl. `102.1` start) |
| Dock with inputs | ~210 (`192.4` draw) | 95.5 | 130.3 |
| Second page, each step | ~20 to 44 (`2.8`–`26.6` draw) | 13.1 to 54.3 | 42.2 to 67.5 |
| Apps grid, first draw | ~183 (`165.2` draw) | 71.6 | 153.5 |
| Apps grid, focus move | ~39 to 71 (`21.2`–`54.0` draw) | 20.1 to 22.9 | 95.0 to 104.3 |
| Average per changed frame | ~65.7 (`48.1` + `17.5`) | 52.9 | 99.6 |

What changed compared to the earlier direct design (`fmtv-20261201T062331Z` et al.):

- **Uploads and draw calls:** cumulative texture upload across the navigation
  trial fell from about 400 ms to 59–69 ms; draw calls fell to 2.2–2.9 per
  frame (`submit_avg` 0.50–0.53 ms, `swap_avg` 0.39–0.60 ms).
- **Suspend/resume and `glProgramBinary`:** both `--source-trial` (HDMI3 switch
  and Home return) and `--plex-trial` (full DirectFB/EGL teardown, Plex browser
  handoff, exit, and reopen) succeeded cleanly. Reopen `start` time dropped
  from `87.96 ms` to `2.68 ms` (`--source-trial`) and from `96.12 ms` to
  `6.52 ms` (`--plex-trial`), confirming Mali accepts the cached program binary
  and skips shader recompilation.
- **Big redraws vs small focus moves (`--gpu-finish`):** on full-screen transitions
  (dock with inputs, Apps grid first draw), the GPU is now faster than the CPU
  even when waiting for `glFinish()`. On small focus moves, `eglSwapBuffers`
  returns to the UI thread in 20–23 ms, while Mali takes roughly 75–80 ms to
  finish rasterizing a full 1920x1080 frame (`95–104 ms` with `glFinish()`),
  versus ~39–71 ms for CPU dirty-rect redraw + copy/flip. Because Mali's window
  surface has `swap=destroyed` and no `EGL_EXT_buffer_age`, every changed frame
  redraws all 1080p pixels; the main remaining GPU cost is full-screen fragment
  work on the unified shader.
- **Picture parity:** comparing the 1920x1080 PNG captures from `--gpu on`
  (`T003654Z`) against `--gpu off` (`T004000Z`) shows at most 2 levels per
  channel outside the clock on the dock (`gt2 = 0` pixels) and at most 2 levels
  per channel across all 2,073,600 pixels of the Apps grid (`gt2 = 0` pixels).
  The `--gpu on` and `--gpu-finish` Apps captures are bit-for-bit identical.

Still not exercised on the TV at that point:

- The forced GPU-failure path (`gpu=failed` -> exit 126 -> supervisor stock
  restore) was verified in host tests (`test_fmtv_gl_raster.py`,
  `plex-takeover.test.cjs`), not injected on the TV.
- Rapid physical-remote key repeat and full-screen animated photos.

## Removal of the CPU renderer and Mali shader rewrite (2026-12-02, later)

Keeping bit-for-bit parity with the CPU rasterizer forced the GLES3 renderer into
a single `highp` branching `discard` uber-shader (with integer staircase corners
and per-fragment UV clamping), which was the cause of the ~75–80 ms Mali fragment
cost measured above (`95–104 ms` per Apps-grid frame with `--gpu-finish`).

The CPU software renderer (`pixels[1920*1080]`, CPU dirty-rect/image/glyph
caches, `ALVIDAA_GPU=0`, `run-fmtv.py --gpu`, and `test_fmtv_raster.py`) has now
been removed completely:

- **Six tiny branchless, zero-`discard` GLES3 shaders** (`PROG_SOLID`,
  `PROG_CORNER`, `PROG_GLYPH`, `PROG_IMAGE`, `PROG_IMAGE_TINT`, and lazily
  compiled `PROG_IMAGE_ROUNDED` for rare rounded photos), each cached via
  `glProgramBinary` across suspends.
- **`GL_BLEND` disabled** for opaque solid/gradient rectangles and opaque images
  (avoiding framebuffer read-modify-write on Mali).
- **9-slice rounded rectangles:** up to 3 interior quads on `PROG_SOLID` plus
  only the 4 small `r x r` corners on `PROG_CORNER` with smooth 1 px
  anti-aliased coverage instead of staircase corner rounding.
- **1 px duplicated clamp border** around every tile in the 2048x2048 RGBA image
  atlas (eliminating per-fragment `clamp()` and `vClamp` varyings) and compact
  24-byte vertices.
- **GPU-only everywhere:** `fmtv/raster.c` drops the 8.3 MiB CPU framebuffer and
  all CPU rasterizers; `native_replacement.cpp` always keeps `/dev/mali0` group
  3016; the host emulator (`emulator/build.cjs`) and host tests
  (`test_fmtv_gl_raster.py`, `alvidaa/smoke.cpp`, `settings_tests/raster_smoke.cpp`)
  render via a host-only GLES3 pbuffer (`-DFMTV_HOST_PBUFFER`, never compiled into
  the TV binary).

### TV results (four unattended trials on 55A7KAU, GPU-only binary)

All four trials passed on the same boot with stock `hisenseUI` restored each time
(`recovery.ok: true`, `sameBoot: true`, `lowerUnchanged: true`,
`stageRemoved: true`, no trial errors):

| Trial | Mode | Key result |
| --- | --- | --- |
| `fmtv-20261202T012625Z` | `--navigation-only` | 15/15 GPU frames, `avg_ms=39.01`, `submit_avg=1.82 ms`, `swap_avg=0.62 ms`, `draws_avg=68.7` |
| `fmtv-20261202T012754Z` | `--navigation-only --gpu-finish` | 13/13 GPU frames, `avg_ms=52.89`, **`finish_avg=8.51 ms`**, `submit_avg=2.13 ms`, `swap_avg=1.08 ms` |
| `fmtv-20261202T012936Z` | `--source-trial` | HDMI3 switch + Home return; `start` dropped `87.69 ms -> 3.44 ms` on gen-2 reopen |
| `fmtv-20261202T013103Z` | `--plex-trial` | 51/51 GPU frames (`avg_ms=24.52`, warm Apps-grid focus median `17.05 ms`, min `14.34 ms`), full DirectFB/EGL teardown, Plex launch/exit, gen-2 reopen (`start` `95.97 ms -> 3.14 ms`) |

Comparison against the prior CPU and uber-shader GPU baselines on the same TV
(ms per changed frame):

| Frame | Old CPU total (draw + ~17.5 ms present) | Old GPU uber-shader (`--gpu-finish`) | New GPU-only (`--gpu-finish`) | New GPU-only (async swap) |
| --- | ---: | ---: | ---: | ---: |
| First frame | ~128 | 243.6 | 211.6 (incl. `104.9` start) | 201.8 (incl. `108.6` start) |
| Dock with inputs | ~210 | 130.3 | 92.8 | 79.9 |
| Second page, each step | ~20 to 44 | 42.2 to 67.5 | 19.0 to 21.9 (51.8 w/ icon upload) | 12.9 to 15.3 (36.3 w/ icon upload) |
| Apps grid, first draw | ~183 | 153.5 | 88.1 | 79.9 |
| Apps grid, focus / art redraw | ~39 to 71 | 95.0 to 104.3 | 37.0 to 45.9 (incl. art decode/upload) | 14.3 to 19.0 warm focus (22.6 to 28.1 w/ art) |
| Average per changed frame | ~65.7 | 99.6 | **52.9** (`finish_avg=8.51`) | **39.0** (`24.5` on 51-frame Plex tour) |

Key takeaways:

- **~10x reduction in Mali fragment time:** `glFinish()` wait time averaged
  **8.51 ms** across the navigation trial (down from ~75–80 ms on the old
  uber-shader), dropping finished Apps-grid frames from `95–104 ms` to
  `37–46 ms` (with background artwork decode/upload) and finished navigation
  average from `99.6 ms` to `52.9 ms` — faster than both the old GPU uber-shader
  and the removed CPU renderer (`~65.7 ms`), even when waiting synchronously for
  Mali completion.
- **Warm Apps-grid focus speed:** across 38 warm Apps-grid frames during
  `--plex-trial`, median frame time was **17.05 ms** (min **14.34 ms**).
- **Multi-program binary cache:** all 5 core programs reloaded from process
  memory on gen-2 reopen in `3.14–3.44 ms` (down from `87.7–96.0 ms` cold).
- **Visual check:** inspected both 1920x1080 PNG captures (`T012625Z-during.png`
  and `T012625Z-navigation.png`); text, app artwork, 9-slice anti-aliased rounded
  corners, and focus rings render cleanly with zero atlas edge bleed.
