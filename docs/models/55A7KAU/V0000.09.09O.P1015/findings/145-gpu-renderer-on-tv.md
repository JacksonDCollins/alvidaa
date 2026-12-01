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

The failed trial is also the first evidence that the fallback works on the TV:
the launcher drew every frame on the CPU and the trial passed.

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

`run-fmtv.py --gpu` therefore defaults to `off`. The before-optimisation figure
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
