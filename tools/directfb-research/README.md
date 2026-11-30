# DirectFB research: compile-only ABI probe

See the [custom DirectFB launcher](../../backends/directfb-launcher/README.md)
and the [graphics-trial supervisor](SUPERVISOR.md).
This tool **does not initialize graphics, link vendor libraries, connect to the
TV or execute its output**. It produces an ARM32 relocatable data object and a
JSON report of candidate vendor interface layouts.

## Inputs

Host requirements: Python 3.10+, Zig with its C cross-compiler, and GNU `readelf`.
No Python packages are required. Tests do not need vendor headers or Zig; the
window-lifecycle test needs a host `cc` compiler (and explicitly skips if absent).

The initial public source baseline is
[`opensource-hisense/SmartTV-SeriesVidaaU7_NT`](https://github.com/opensource-hisense/SmartTV-SeriesVidaaU7_NT/tree/9de9215994e1880b8451a70d34848c17c1a956cd),
commit `9de9215994e1880b8451a70d34848c17c1a956cd`. Keep any downloaded source under
`firmware/`, retaining its upstream license notices. The needed source root is:

```text
oss/part2/directfb/directfb_1.4.2/1.4.2/
  include/       # original .h files, including generated directfb_build.h
  lib/direct/    # original .h files, including build.h and nested os/ headers
```

A sparse checkout is one way to obtain it without checking out the whole archive:

```sh
src=firmware/55a7kau-09.09o/linux-gui-recon/hisense-source
base=oss/part2/directfb/directfb_1.4.2/1.4.2
git clone --filter=blob:none --no-checkout \
  https://github.com/opensource-hisense/SmartTV-SeriesVidaaU7_NT.git "$src"
git -C "$src" sparse-checkout set "$base/include" "$base/lib/direct"
git -C "$src" checkout --detach 9de9215994e1880b8451a70d34848c17c1a956cd
```

The initial run used 71 headers fetched from those same paths/revision and kept a
private acquisition manifest. Its `include/directfb.h` SHA-256 is
`3ed1faae6fc8257a63ac08cca99020550ab935bfaeaa02c0bc34a8a890d54185`.
The probe records input hashes; it does not authenticate a checkout's provenance
or declare that arbitrary supplied headers match the installed firmware.

## Run on the workstation only

From the repository root, after the sparse checkout above:

```sh
python3 tools/directfb-research/probe.py \
  --headers "$src/$base" \
  --output firmware/55a7kau-09.09o/linux-gui-recon/abi-run-new
```

Choose a **new** output directory each time. Existing evidence is not overwritten.
Output paths resolving outside this repository's `firmware/` are rejected.
A failed run can leave its private intermediate files for diagnosis; use another
output directory for the next run.

The build uses `zig cc -target arm-linux-gnueabihf -c` with strict warnings. The
object is checked for ELF32 little-endian ARM relocatable format and the VFP
calling-convention attribute. No link or execution step exists. The report
includes header/probe/object hashes, compiler version, ARM attributes and measured
sizes/offsets. Its status deliberately remains:

```text
candidate-layout-only-not-runtime-ABI-verified
```

The probe includes `<pthread.h>` before the original vendor header because vendor
`direct/conf.h` uses pthread types without including that header itself. It does
not patch the source headers or manufacture replacement interface definitions.

Optional editor setup: symlink the generated `compile_commands.json` into this
directory (it is gitignored). Without the cross-target database, a host-only
language server will report missing vendor headers and fail the intentional
32-bit assertions. Do not weaken those assertions to make host parsing pass.

## Invisible-window experiment body (not runnable)

`window-probe.c` implements only a small lifecycle function. It accepts an already
verified slave connection and an explicitly selected existing layer, creates a
64×32 ghost window with ghost options set **before** insertion, checks opacity is
zero, then hides/destroys/releases it and releases the layer. It attempts all
cleanup calls while retaining the first error. It never requests focus or input,
sets a display mode, or changes a layer's cooperative level.

It has **no `main`, loader, attachment or handover logic**. Do not add a throwaway
entry point and run it on the TV: independent restoration and safe attachment
are still required. A failed API call can hang or mutate shared state in ways
that host mocks cannot model; this function is not a recovery supervisor.

After obtaining the original headers and creating the output directory above,
compile this body on the workstation without linking it:

```sh
zig cc -target arm-linux-gnueabihf -std=c11 -Wall -Wextra -Werror \
  -I"$src/$base/include" -I"$src/$base/lib" \
  -c tools/directfb-research/window-probe.c \
  -o firmware/55a7kau-09.09o/linux-gui-recon/abi-run-new/window-probe.o
```

The ABI probe also measures the window-description fields, creation option flags
and opacity-readback slot used by this lifecycle.

## Restoration supervisor

The [detached supervisor](SUPERVISOR.md) is implemented with separate trial and
recovery checks, exact renderer ownership checks, and offline failure/IPC tests.
The controller and native entry point passed operator-watched attachment-only and
invisible-window trials on the TV, with normal cleanup and unchanged Home.
See the [live evidence](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/29-directfb-live-trials.md).
Later colour trials returned success without observed pixels. Synchronized
HAL comparisons established captured output on layer 1, not layer 0, with
disappearance and normal cleanup. The custom launcher's
[current findings](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/69-standalone-directfb-offline-prototype.md)
record the resulting display profile and its subsequent trials. This is not physical-panel/all-plane or interactive acceptance.
Real renderer handover, SSH-drop recovery and crash reclamation remain untested.

## Native entry point

`native-entry.c` links with the lifecycle body. It checks the API version and every
slave/session option, supports attachment-only before window work, releases its
root interface and sends bounded numeric diagnostics on a dedicated descriptor.
The separate `--runtime-check` branch exits before vendor loading. Graphics modes
refuse accidental standalone execution without the guardian marker/descriptor.

Using the same original-header directory as above, compile on the workstation:

```sh
out=firmware/55a7kau-09.09o/linux-gui-recon/native-run-new
mkdir "$out" && zig cc -target arm-linux-gnueabihf.2.17 \
  -std=c11 -O2 -g0 -Wall -Wextra -Werror -Wl,--strip-all \
  -I"$src/$base/include" -I"$src/$base/lib" \
  tools/directfb-research/native-entry.c tools/directfb-research/window-probe.c \
  tools/directfb-research/colour-probe.c -ldl -o "$out/probe"
```

This target is based on this TV's measured libc, not a cross-model compatibility
promise. See the [runtime findings](../../docs/models/55A7KAU/V0000.09.09O.P1015/findings/28-native-probe-runtime.md)
for actual loader checks, library-search precedence and preserved TV state.
Runtime compatibility does not establish DirectFB attachment safety.

The `--colour-window` mode defaults to 64×32/two seconds on logical primary layer
0. Build with `-DALVIDAA_COLOUR_LARGE=1` for 320×180/ten seconds, or
`-DALVIDAA_COLOUR_CAPTURE=1` for 320×180/twenty seconds. Add
`-DALVIDAA_COLOUR_LAYER1=1` for the evidenced layer-1 output path on this TV.
Add `-DALVIDAA_COLOUR_UPLOAD=1` to request ARGB and replace Clear with bounded
Lock/CPU-write/Unlock. This fixed research profile passed matched captures and
cleanup; that does not validate a complete application rendering pipeline.
These are fixed profiles, not arbitrary live geometry/duration arguments. Plans
must select `colourProfile` small/large/capture with the corresponding
5,000/15,000/30,000 ms supervisor limit, always coexistence. Pin the exact binary
and build receipt; a plan label alone cannot change a compiled profile.

The separate `vendor-dump` controller mode uses the exact installed dfbdump,
fixed non-mutating arguments, additional library/configuration checks, and a
256 KiB metadata cap. It does not use the native fd-3 protocol or claim native
release attestation. **Never pass `--runtime-check` to dfbdump**: unknown switches
are ignored and would proceed into graphics initialization. Keep this operation
behind the same explicit graphics-ownership and recovery gates.

## Test

```sh
node --test tools/directfb-research/*.test.cjs
python3 -m unittest discover -s tools/directfb-research -p 'test_*.py' -v
```

Tests use synthetic ELF data, not redistributed vendor binaries. They cover
layout decoding, malformed/truncated inputs, wrong target/format, duplicate
records, output containment including symlink escapes, header hashing, compilation
workflow, soft-float rejection and headers changing during compilation.

The additional C lifecycle harness runs **only on the workstation**, linked to
project-owned fake interfaces in `tests/include/directfb.h`. That header is
intentionally not a vendor ABI definition. Thirteen scenarios check normal order,
each API failure, multiple cleanup failures, unexpected visible opacity, missing
handles and a null connection. The separate native-entry harness covers
checked option order, attachment/window modes, poisoned factory failure outputs,
cancellation, release and invalid inputs for both layer selections. Sanitized
colour tests cover all bounded size/hold profiles and acquisition/cleanup errors. No real graphics library is loaded by these tests.

## No-display EGL discovery

The compile-time `ALVIDAA_EGL_QUERY` branch (`egl-query.c`, linked with the native
entrypoint) supports guarded `--egl-query`. It does not initialize DirectFB or
obtain an EGL display. The controller permits only five-second coexistence and
pins the actual EGL/Mali dependencies. Tests cover exact-token matching, bounded
strings, null/error results, cancellation and malformed diagnostic metadata.
The inspected TV advertised the required MST platform.
Successful collection is not successful EGL initialization or rendering.

## Native EGL display and FBO profiles

`egl-display.c` uses the explicitly selected MST platform with the null native
handle accepted by the pinned Mali binary. It retains the DirectFB connection
through EGL teardown. `ALVIDAA_EGL_FBO` adds `egl-fbo.c`: a bounded no-config,
surfaceless GLES context, GLSL shaders, texture/FBO drawing, exact 2×2 readback,
and checked context cleanup. No window is created. The controller requires
`eglProfile: 'fbo'`, a GLES hash pin and complete profile-specific metadata.
Original vendor EGL/GLES headers are used for ARM compilation; the same FBO body
is exercised on host software Mesa with fault/cancellation cases. These research
profiles are separate from the custom launcher's default bitmap-rendering path.

## What this does not establish

The candidate layout report alone is not a live ABI check. Live trials cover only
the exercised attachment/window subset. Compare additional interfaces with installed
library implementations/call sites before calling them. Matching sizes alone do
not prove calling semantics or safe Fusion/layer attachment. Full application
handoff, input routing and display recovery need their own acceptance tests.
The small EGL shader/readback test does not establish those. **Do not copy or
run generic graphics demos on the TV as a substitute.**
