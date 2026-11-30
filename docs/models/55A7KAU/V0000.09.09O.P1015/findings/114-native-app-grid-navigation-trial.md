# Native Apps grid: guarded injected-navigation acceptance

## Reviewed implementation and build

The operator explicitly authorized sending control inputs and taking screenshots
while away. The navigation-only mode uses the renderer's private FD6, not global
IR/evdev injection. It admits only Down press/release, then Select press/release,
with fresh Shell state and redraw checks. Physical UI input, app/source/settings
actions, speech, preference writes, view restoration, and settings-adapter
installation are blocked in this mode. Normal sessions cannot use this entry point.

Independent follow-up review closed finding113's capture timing defect at the
implementation/host-test level, with no new concrete findings. Each capture now
needs a phase-bound positive host acknowledgment within25 seconds; the overall
navigation deadline is65 seconds. The host requires exactly two validated local
image receipts, matching remote receipts and completion, then successful recovery.
Renderer memory admission remains196608KiB at control/capture boundaries.

The reviewed18-file delta was imported after baseline/hash checks, with backups
and targeted patch records in `/tmp/navigation-reviewed-import-b44e10k1`.
Canonical execution passed28 native tests,23 navigation capture/CLI tests, and17
JavaScript supervisor tests. The configured ARM build passed:

- Candidate: `native-navigation-candidate-003/native-replacement-fmtv`
- Size: **2,374,864 bytes**
- SHA256: **`9c452a92b596308230a4d2dd53f40cbcea27257572cd565b0dc318c2d2c4dfe2`**

Active changed-file diagnostics confirmed the Python files clean, reported three
existing misleading-indentation warnings in `shell.cpp`, and left two C++ checks
unconfirmed. The real ARM build is separate evidence, not a claim that every LSP
check was clean. Unrelated Python findings remain deferred under task149.

## Target trial

Trial **`fmtv-20261117T031513Z`** ran with `--execute --navigation-only`.
The runner exited0 with no trial, upload, or capture errors. Four private input
steps reached Shortcuts, then Apps. Both1920×1080 captures were validated and
acknowledged while the expected native view/owner remained active:

| View | Minimum displayed revision | PNG SHA256 |
| --- | ---: | --- |
| Dock | 1 | `3b8270fa298395d63cad23175c4c5239bc558318c14280b5e2bed7207fd76fc0` |
| Apps | 11 | `b026d44db399e1124f94795f2769b67410b3d4472561ed97019e4e8e8b40e983` |

Parent visual inspection confirms the native Apps grid and actual cached app
logos, including the first two rows and some subsequent tiles. Other tiles still
show fallback initials; this does **not** establish complete icon coverage.
Artwork publication progressed from4 to28 images across the trial; publication
count is not a claim that all were visible in the captured frame.

Receipts identify a minimum displayed revision for the held view, not exact
pixel identity across permitted artwork/clock redraws. This is **injected UI
navigation and rendering evidence**, not physical-remote or app-launch acceptance.
No application was launched and no setting was changed by the trial.

## Recovery and scope

The bounded supervisor ended the renderer, whose exit126 is the existing forced
ownership-loss outcome. It is **not a clean app-return receipt**. Separately,
recovery verified:

- Same boot and unchanged lower service identities.
- Stock `hisenseUI` restarted (PID6837/start31734096 in this receipt only).
- Temporary startup override removed and trial stage deleted.
- No wake, reboot, reset, or persistent startup change.

A subsequent read-only HAL capture was visually inspected and shows the stock
VIDAA home screen. Revalidate identities before any future action; the recorded
PID is not continuing authority.

Private evidence remains under `server/keys/native-plex-profile/trials/`:
`fmtv-20261117T031513Z.jsonl`, its summary, `-during`, `-navigation`, and `-stock`
images. PIN authorization, safe settings apply/restore completion, generic app
and source qualification, and other full-replacement requirements remain open.
