# task150: GCC termination compatibility and predeployment ABI gate

## Failure and choice

The candidate009 ELF requires `__cxa_call_terminate@CXXABI_1.3.15`, but the
exact copied TV `/lib/libstdc++.so.6` does not export it. Its required SHA-256 is
`2aee41a630f8fac81b138b08929e1a483da75f117d612858f6f9d257a1fb03b8`.
This explains a loader failure before a first frame; it does not establish that
all other runtime or UI behavior is correct.

GCC 15.3 `gcc/cp/except.cc:init_exception_processing` unconditionally creates
this helper declaration; `cp_protect_cleanup_actions` uses it for cleanup
termination. Suppressing exception support or deleting headers is not a fix.
The supplied `libsupc++.a:eh_call.o` contains both `__cxa_call_terminate` and
`__cxa_call_unexpected`. Its terminate implementation calls the private
`__cxxabiv1::__terminate(void (*)())`, which the pinned TV library does **not**
export. Linking the whole archive (or pulling `eh_terminate.o` to satisfy that
reference) would also introduce termination/handler runtime implementation.

Instead, `cxa_call_terminate.cpp` adapts only the missing GNU entry point and
its tiny private handler-invocation operation from GCC 15.3. No static C++
runtime is linked. The TV shared runtime still owns exception allocation,
catch state, exception pointers, and global handlers. `local.map` makes the
new definition executable-local, not a process-wide replacement. It does not
remove or rewrite any imported symbol version.

The helper preserves GNU semantics:

* A non-null unwind exception enters `__cxa_begin_catch` (termination is a
  catch handler), so `current_exception`/rethrow work for native exceptions.
* GNU primary **and dependent** exceptions use their saved throw-time handler,
  not a possibly changed `get_terminate()` value.
* A returning or throwing saved handler aborts; no exception escapes.
* Null or foreign exceptions use the shared runtime's `std::terminate()`.

The architecture-specific header is the supplied GNU `unwind-cxx.h`, not a
handwritten exception layout. Both private builds add that include path only
for this translation unit. The inspected ARM `eh_call.o` loads the saved
handler at unwind-header offset -20 after beginning the catch. The pinned TV
`__cxa_call_unexpected` loads the saved unexpected/terminate pair at -24/-20,
consistent with that layout. ARM execution still needs parent validation.

Source provenance (under the archive's `sources/gcc-15.3.0/libstdc++-v3/libsupc++`):

| Input | SHA-256 |
| --- | --- |
| `unwind-cxx.h` | `4f08a63cddf77d916684d4770f4195b7b9cc00e5374000293a800ea689bdce65` |
| `eh_call.cc` | `757e44f2cc49c06776b6618d19e6ab7b3dd80af32c6ede7fba89c8c528e3b76c` |
| `eh_terminate.cc` | `9633c8593641777dbb2ca129e45b1b2ac31b9bf290a2feb40f8dbda496e6a793` |

GNU GPLv3+ with GCC Runtime Library Exception 3.1 applies to the adapted helper;
matching license texts accompany it. Build receipts record the helper, local
link map, checker, and GNU exception header hashes.

## Mandatory gate

Both copied private `build-fmtv.py` (including `--native-ui`) and `build.py`
link this helper and call `check_abi` after linking and before writing
`build.json`. They invalidate any stale success receipt before building.
An incompatible binary may remain for inspection, but no success manifest is
produced. Do not deploy a binary merely because it exists.

The guard reads each external input once into a private temporary directory
(mode 0700), with read-only snapshot files (0400). All metadata inspection and
receipt hashes use those same snapshots, so replacement of original paths
cannot mix inspected metadata with uninspected bytes. The library pin is
checked before using its dynamic symbol table. The trial runner also invokes
the guard before packaging/target interaction and explicitly matches the
returned digest to its in-memory payload. Regression tests cover candidate
and runtime replacement during inspection and the runner's A/B/A race.

The guard
checks exact symbol **and** version pairs against externally visible exports,
not just the largest version or a blacklist. It covers CXXABI/GLIBCXX versions,
all version names owned by `libstdc++.so.6` in ELF version needs, weak imports,
versioned COPY relocations, and unversioned known/GNU C++ imports. Unversioned
imports must have a default/unversioned export. Failure to parse an ELF or
read the pinned input fails closed. The CLI does not permit pin overrides.

Before deploying the final artifact, rerun:

```sh
python3 backends/directfb-launcher/runtime_compat/check_cxx_abi.py PATH/TO/native-replacement-fmtv
```

The JSON receipt includes both library and candidate hashes and enumerates
requirements. This is a direct-artifact C++ ABI gate, not a GLIBC, libgcc,
vendor-library, machine/loader, or full transitive-dependency verifier. If
additional DSOs are packaged, check each ELF separately. Preserve the existing
other build/deployment safety checks.

## Executable host tests

```sh
python3 backends/directfb-launcher/runtime_compat/test_runtime_compat.py
```

Requires host `cc`, `g++`, GNU `readelf`, and the supplied GNU source headers.
`TASK150_GNU_ABI` can select the matching header directory for host tests only.
No TV, vendor executable, network, or ARM code is executed. Guard fixtures
are host ELF DSOs referencing constructed versions, checked against the exact
pinned ARM library as data. Tests cover positive imports and missing symbols,
missing/wrong versions, weak imports, alternate provider version namespaces,
unversioned imports, bad hashes and malformed ELFs. Semantic subprocesses
cover primary/dependent/null/foreign exceptions, saved versus current handler,
active exception rethrow, abort on returning/throwing handlers, compiler-generated
noexcept and double-exception cleanup termination, ordinary catchability, and
local linkage. Core dumps are disabled for intentional abort probes.

## Parent validation still required

1. Independently review the scoped diff, helper semantics and ELF checker.
2. Build fresh ARM outputs with the supplied toolchain, including native UI;
   no ARM compilation was performed by this implementation worker.
3. Require successful `cxxAbi` receipts against the pin; rerun the CLI on each
   final binary. Confirm `__cxa_call_terminate` is a local defined symbol and
   has no dynamic version need, while other imports remain versioned. Inspect
   the ARM helper's generated calls and EHABI unwind entries.
4. Reproduce the guard's rejection of the original candidate009 and acceptance
   of candidate004 using the parent's canonical read-only candidate paths.
5. Only the parent may approve/run the existing recovery-controlled TV trial.
   Validate loader start/first frame, navigation, recovery, and unchanged lower
   processes/settings/source behavior. Do not treat host semantic tests as
   proof of ARM/TV runtime success.

## Minimal diagnostic follow-up (not implemented here)

`replacement-trial-001/takeover.cjs:131` calls `identity(child.pid)` and throws
`replacement absent` immediately after `spawn` (line 129), **before** registering
error/close listeners (line 172) and stdout/stderr collectors (line 174). An
early loader exit can therefore lose its loader stderr and collapse into the
identity error. Separately attach bounded error/close and stdout/stderr capture
immediately after spawn, then perform the existing exec/identity qualification
without weakening process identity or recovery rules. Add a fast-exit child
fixture retaining loader-style stderr. No supervisor or target changes were
made in this task.
