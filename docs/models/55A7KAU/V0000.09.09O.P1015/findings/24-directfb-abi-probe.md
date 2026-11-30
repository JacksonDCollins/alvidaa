# DirectFB ABI research: first compile-only probe

Initial DirectFB ABI research for the custom native launcher.
This is compile-only evidence, not a launcher deployment.

## Inputs and method

- Public Hisense source revision:
  `9de9215994e1880b8451a70d34848c17c1a956cd`, repository
  `opensource-hisense/SmartTV-SeriesVidaaU7_NT`.
- Downloaded 71 original headers from
  `oss/part2/directfb/directfb_1.4.2/1.4.2/{include,lib/direct}` into private
  `firmware/55a7kau-09.09o/linux-gui-recon/vendor-source/`; recorded acquisition
  paths, revision and SHA-256 hashes in a private manifest.
- Added the project-owned
  [compile-only probe and workflow](../../../../../tools/directfb-research/README.md).
  It uses the original header definitions, not manually reconstructed structs.
- Cross-compiled with Zig for `arm-linux-gnueabihf`. `readelf` reports ELF32 ARM
  relocatable data, ARMv7 and `Tag_ABI_VFP_args: VFP registers`.
- No link step, entry point, library initialization, device access or execution.
  This turn made no SSH connection or TV change.

## Candidate measurements

The successful final build, private `linux-gui-recon/abi-run-003/`, contains
35 layout records, the compiler version and hashes of headers/probe/object.

| Candidate item | Bytes / offset |
| --- | --- |
| Pointer size | 4 |
| `sizeof(Lock4Parameter)` | 32 |
| `Lock4Parameter.size` | 0 |
| `Lock4Parameter.ret_ptr` | 4 |
| `Lock4Parameter.ret_phys` | 8 |
| `Lock4Parameter.ret_pitch` | 16 |
| `Lock4Parameter.ret_fd` | 20 |
| `Lock4Parameter.ret_type` | 24 |
| `Lock4Parameter.ret_offset` | 28 |
| `IDirectFBSurface.Lock4` interface offset | 320 |

These are measurements of the **candidate source ABI**, not of the installed
library's expected interface layout. The report labels itself
`candidate-layout-only-not-runtime-ABI-verified`. Do not call the installed
interfaces based only on this table.

## Build/tooling traps found

- Vendor `direct/conf.h` refers to `pthread_mutex_t`, `pthread_cond_t` and
  `pthread_t` without including the pthread header itself. Include `<pthread.h>`
  before `<directfb.h>` in the probe; do not patch the vendor headers.
- `Lock4Parameter` has a member literally named `size`. The report must distinguish
  the size of the type (`.sizeof`) from the offset of that member (`.size`).
- A host-only editor configuration reports missing headers and fails the intended
  ARM32 assertions. The compiler-generated cross-target compilation database
  resolves this; standalone clangd and active path-scoped LSP checks then pass.
- ELF object header flags alone did not carry an explicit hard-float marker;
  the `.ARM.attributes` VFP argument tag supplies the relevant calling-convention
  evidence. The probe verifies that tag separately from ELF class/machine/type.

## Validation and remaining gate

Nine unit tests pass, including malformed/truncated ELF input, wrong target,
duplicate records, private-output containment, header provenance changes and
soft-float rejection. A real compile against the pinned headers also succeeds
with `-Wall -Wextra -Werror`. No vendor binaries or headers are added to Git.

Next compare the measured layout and interface slot offsets with static evidence
from both installed DirectFB variants and their real clients. Establish Fusion
attachment/configuration precedence and window ownership before compiling any
live display experiment. EGL initialization, drawing and remote input
remain untested at this milestone. Current Home, startup and recovery are untouched.
