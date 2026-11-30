# Native model service candidate — not yet qualified

Profile: 55A7KAU / V0000.09.09O.P1015, 2026-11-14.

## Implemented connection

`backends/directfb-launcher/native_model_service.hpp` now binds the actual
P1015 model client, rather than supplying simulated service replies. It connects
current-source, app-status and source-switch action observers, reads integer
policy properties, and contains the typed source-switch invocation. The action
symbol was checked against the captured library exports. The action observer's
vendor RTTI cast and access-pointer layout are checked before use.

The native entry's separate opt-in `--replacement-firmware-session` mode exposes
this transport over the existing private fd3/fd6 channels. `model-launch` is
accepted only for the shared controller's current generation in `Launching`,
after local window/input/DirectFB release. Replays are refused. Calls have a
five-second watchdog; callback queues and receipts are bounded. Ordinary trial
and external-service modes remain separate.

`native_service.cjs` translates transport receipts into the shared controller's
service protocol. It denies admission by default. A caller must qualify the
remaining profile policies; basic EULA/general-DPP, parental-mode, timeshift,
network and hotel-mode checks alone are not treated as complete admission parity.
The ZOD release flag must be zero if supported; the vendor explicitly treats an
absent property as zero. No release action or policy override is issued.

Activation logic requires both post-baseline notifications, matching getters,
Plex ID `42` / `started`, browser source, and the requested timestamp as the
current-source session ID. The snapshot carries a native callback-revision
barrier so queued pre-launch events cannot become fresh activation evidence.
**The timestamp/session correlation is still a qualification hypothesis, not a
live acceptance result.** Submission and action-result notification are not
reported as activation.

This is currently a single-handoff candidate. The broker deliberately emits no
return messages: neither `paused`, `stopped`, Home source nor focus alone is an
owned return intent. Action result arguments and the genuine owned exit route
remain unqualified. The private live takeover runner does not enable this mode.

The start payload's `pid: "206"` is the vendor's normal caller metadata, not an
instruction to open app 206 or `/Launcher`. Whether that metadata introduces a
stock-GUI dependency must be checked during qualification. No Home-page fallback
has been added. App configuration/update and other interceptor requirements must
also be resolved before enabling launch.

## Admission work still required

The captured APC `ht.handle()` sequence includes update status, ZOD, factory,
UI-page, Miracast, PVR, country, mutual exclusion, network, app status, duplicate
start, EULA, parental lock, app configuration, URL update and packaged-app checks.
Special-case bypass branches in the vendor code are **not** permission to bypass
these checks in the replacement. The default-deny qualifier remains in place.

## Preserve the installed browser configuration

The installed Plex profile is `/opt/webengine/configs/42_config.json`, 228 bytes,
SHA256 `b8eaf4c0b434efd188f35fec8ab9c743b6a3c2f9ea9bc7a45901e0e41452b085`.
It is mode 0440, owned by `UhisBrowser:CGhisIQQI`. The other paths in the vendor's
configuration lookup order had no Plex configuration at inspection time. The
profile specifies web/720P operation and an APPMessage permission; omitting it
from the native payload would not preserve the installed configuration.

The candidate now accepts a controller-pinned, read-only regular-file descriptor
on fd7, reads at most 10240 bytes before native bootstrap, closes the descriptor,
and preserves the contents as `option.AppConfigs`. No extra browser group is
granted. Missing configuration denies launch, independently of caller approval.
The guarded read-only runner verifies the exact profile hash before handing over
the descriptor. Captured contents remain under `server/keys/`; receipts expose
only `profileProvided`, not the configuration contents. This descriptor path has
passed host tests but not the latest hardware check, which stopped at preflight.

## Tests and runtime compatibility

A host fake-DSO test executes the binding's real connection/getter/invocation
code, checks every implemented policy denial, verifies positional arguments,
rejects malformed/replayed commands, and checks that launch before local release
is refused. Broker tests cover default denial, newer callbacks, wrong timestamps,
ambiguous JSON, duplicate submissions, correlated errors and broken pipes.
The initial candidate passed 19 native tests, 113 JS tests, the ARM cross-build,
repository checks and whitespace checks. After configuration forwarding, 19
native tests, 114 JS tests, the ARM build, repository checks and whitespace
checks passed. Active LSP checks of the five changed source/test files were clean.
Tests additionally cover
configuration serialization, missing configuration, writable descriptors and
writable files. The new candidate is 104408 bytes, SHA256
`082611025bf1ee5831712c907b6db2fe5ffb13d149f0af603bd2e907096b108b`.
These tests do not establish firmware acceptance.

The ARM candidate built with the new transport. Its required C++ versions are
`CXXABI_1.3`, `GLIBCXX_3.4`, `3.4.11`, `3.4.14` and `3.4.21`. A read-only capture of
the TV runtime found all of them: 1277848 bytes, SHA256
`2aee41a630f8fac81b138b08929e1a483da75f117d612858f6f9d257a1fb03b8`.
This resolves the symbol-version question, not general ARM runtime correctness.

## Live check blocked before staging

A connection-only `--replacement-service-check` was added. It performs no action
invocation, registration or graphics takeover. The guarded attempt did not reach
that code: available memory was 193024 KiB, below the existing 196608 KiB floor.
The same boot ID and all four stock identities were present; no query stage
remained. No processes were killed to reclaim memory, and the floor was not
lowered.

`check-20261114T024419Z.json` was empty because the old host wrapper discarded
stderr when Phoenix returned zero after its async preflight failed. The wrapper
now preserves this case. A single guarded retry,
`check-20261114T025328Z.json`, explicitly records `Insufficient available memory`.
The retry explicitly refused before staging; no stage was found after the first
attempt, whose original stderr was lost. A later shell-only measurement, without
loading the Phoenix supervisor, found 152604 KiB available. Thus removing that
supervisor's overhead would not restore the required reserve.

## Authorized app exit and successful service attachment

The owner then explicitly authorized closing apps. Ordinary remote controls,
including bringing Plex forward through the existing stock launch route and
sending Exit, restored available memory to 228164 KiB. No process signals,
reboot, power toggle or reduced reserve were used.

`check-20261114T032819Z.json` records successful native service attachment and
primitive policy reads: exit 0, unchanged stock identities and removed staging.
Current source was `dmp`, session ID `1794626816102_NotUpdateLastSource`; status
was app `42` / `stopped`. The host initially rejected the completion receipt
because it also contained normal `timeMs` metadata. The assertion was corrected
and the saved evidence revalidated, without rerunning the probe. This qualifies
attachment and the then-implemented getters, **not any action invocation**.

The later configuration-enabled probe, `check-20261114T040438Z.json`, again
refused at the unchanged memory floor, before staging or native execution.
A shell-only read found 173440 KiB available. A HAL screenshot showed the stock
screensaver; one ordinary Exit key was submitted, after which available memory
was 185908 KiB—still below the reserve. Key submission alone is not input
acceptance evidence. No further speculative app launches or process kills were
used to reclaim memory.

Configuration transport, the added hotel/ZOD checks, native source-switch
launch/action results and owned return remain unaccepted on hardware. No
launcher takeover or persistent TV change was made in this increment. Private
captures remain gitignored.
