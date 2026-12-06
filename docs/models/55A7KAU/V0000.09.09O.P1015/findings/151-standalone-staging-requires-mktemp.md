# 151 — Standalone staging stops before takeover on P1015

An ephemeral recovery trial from `e58ffbf` using the `mtk9602-hisenseui` profile failed at the first supervisor upload. `SshBackend.write_bytes` invokes `mktemp` on the TV for its atomic replacement. The remote shell returned 127; `command -v mktemp` failed and `/usr/local/bin/busybox --list` did not include the applet. The profile selection and both host ARM builds succeeded; neither tests this remote tool dependency.

No binary ran, no signal was sent and no startup hook changed. Removed the empty trial directories with `rmdir`. The stock `hisenseUI` PID was 2297 before and after, no `startgui` override was mounted, and the standalone persistent install directory was absent. This is **not** a watchdog, same-boot fallback or uninstall result. The persistent installer uses the same upload path; do not bypass atomic staging to qualify it. Preference backup also called `mktemp -d`. A later disposable device probe found that neither `ln -P` nor the BusyBox `ln -P` applet established the required physical link; safe uninstall with existing preferences remains unqualified.

## Retest with the repaired host installer, same e58ffbf ARM binaries

The new upload path got as far as executing the supervisor. Before takeover, it emitted `preparation-error`: `untrusted rollback path component: /opt/hisenseUI`. On this firmware `/opt/hisenseUI` is a directory owned by `311:311` with mode `0551`; the regular `startgui.sh` under it is `311:311`, mode `0555`. No first frame was emitted and the harness skipped the kill. Stock PID 2297 remained running, the override count stayed zero, the empty-of-processes trial stage was removed, and a fresh SHA-256 of the stock startup script matched the pre-trial value. The diagnostic's power-cycle advice did not apply: stock was never stopped.

Do not remove the ownership check merely to pass this profile. Before another trial, establish whether the kernel enforces read-only backing for the whole resolved path and how that identity can be verified through activation and rollback. Also review persistent-install teardown before creating an install: `/var/local` is `303:303`, mode `0777`, even though `/var/local/alvidaa` is root-owned, mode `0751`. A root-owned leaf alone does not establish a trusted parent chain.

## Trust checks and outstanding qualification

The parent measured `/` as squashfs (root:root `0775`), and `/opt` and `/usr/local` as ext4, all read-only in **both** the mount options and superblock options. The host-side repair accepts a non-root-owned or writable-mode system component only when the opened inode's mount ID proves that protection. A read-only bind of writable storage is not sufficient. Rollback still checks the live override's identity against the staged file and rechecks the uncovered script and its original hash. The preference snapshot now uses the installed supervisor's bounded, no-follow fd reader, not `ln`. An older supervisor without that operation cannot qualify `--keep-prefs`.

The default persistent path is still refused: `/var/local` (`303:303`, `0777`) and `/APPS` (`0777`) are writable non-sticky ancestors. An owned directory below either does not fix that. No ownership or mode changes to those directories are appropriate. `/data` is **not an approved destination**: the reported ext4 root-owned `0755` and 44,952 KiB free warrant investigation, not staging. With the host's no-CJK assets the installer doctor recommends about 38.2 MiB including its 32 MiB reserve; the full assets need about 53.9 MiB. Size alone does not establish vendor purpose, quotas, boot-time availability or a safe removal policy.

Parent retest only: use the bounded `trial` action for `mtk9602-hisenseui` with both rebuilt candidates, a verified asset set and a fresh, absent leaf directly under trusted tmpfs. Use `--keep-trial-dir` to retain recovery evidence until the baseline is confirmed. Do not precreate the leaf or reuse a retained stage. Before starting, record the stock PID/UID, boot ID, original script SHA-256 and absence of an override. Stop on preparation refusal: no kill, remount, permission change or substitute partition. Require first frame, clean stop, same-boot stock return, zero overrides, original script hash and stage cleanup before calling this a clean-stop success. It is not a watchdog result; any separately authorized watchdog drill needs its own verified first frame and same postconditions. No post-repair hardware result is claimed here.

### Host repair: catalog publication, trial expiry and rollback evidence

The supervisor publishes the seed and subsequent catalogs by renaming a new inode from the protected state parent. Trial time is measured by the supervisor, not the remote shell. Losing the wrapper before takeover cancels setup; during takeover the local deadline still applies. On the reboot-only profile only explicit consent covers an intentional trial expiry, never ambiguous supervisor loss. Rollback can take longer than the trial itself.

A successful trial cleanup now needs both the supervisor's rollback receipt and matching post-restore stock, idle boot-state and unmounted status. A missing receipt, interrupted connection, or refused restore retains the trial directory. For a hook install, the verified original backup, hook identity and complete uninstall manifest must be synced before hook replacement. The default persistent paths remain refused.

### P1015 live results: bounded clean stop, watchdog and same-boot guard

The installer first refused `/dev` before creating any stage: mode `0775`, UID 999. Read-only fdinfo showed `/` and `/dev` share mount ID 17 (read-only squashfs, read-only superblock), while `/dev/shm` is a distinct sticky tmpfs mount (ID 20). Checking the opened ancestor's mount ID against the verified immutable root, not whitelisting `/dev` or UID 999, admitted the trial parent. The same preflight still refused `/var/local/alvidaa`. The 21 installer tests passed after this change.

Two separate retained RAM stages ran the supervisor `8add986df4d7dbfd7cf75698b3cdc6eee10c534abd4ebf4013ac37c6c63ee7b7` and UI `bad0a3290184a35bacfa4403f75d548e6d4a9a037d4eb501f154b9d14a4f13e4` on the same boot. The 30-second trial reached first frame, expired locally and returned stock (PID 9419; no supervisor or override; original script hash). Stock Home was visible by capture. After first frame in the second stage, the operator checked the supervisor executable and process start time, then sent SIGKILL. The independent watchdog recorded `supervisor-exited`, `recovered:true`; stock PID 9708 was running and the override was gone. A bounded second invocation in that stage exited 0 with `fallback-active-for-boot` without changing the stock PID. The original script hash still matched, and a fresh capture showed populated stock Home. No physical remote response was tested. Stages were retained by request for rollback evidence, not reused for a fresh takeover; automatic stage deletion was not exercised. No persistent install, boot hook or reboot.

### Owner decision: tolerate the vendor's writable data mount root

Refusing `/var/local` made a persistent install impossible on this firmware, and the existing launcher lane already keeps its files in `/var/local/alvidaa`. The owner chose to accept the vendor layout. The rule is not a path or model constant: a directory writable by other users is tolerated only when it is itself the root of a mounted filesystem (mountinfo root `/`, mount point equal to the path, matched by the opened inode's mount ID). Every entry below it must still be root-owned and not writable by others; links and missing names directly inside it are still refused, as is a bind of a subdirectory or a writable directory further down. The installer reports the tolerated directory as `pathWarnings` in its JSON result; the supervisor applies the same rule (`vendor_data_root`). Residual risk, accepted: a process that can write to `/var/local` can rename the root-owned `alvidaa` directory away. The checks then refuse rather than run a substitute, but the launcher would stop working until reinstalled.

### P1015 live result: disabled install, status, uninstall

Supervisor `4b7d77ab41ff26b08e21a0d87b4ed5ad17beaa36a3b2e7e64acdf828c8b67c8d` (the rule above), UI unchanged. No `--hook-script`: no boot file was patched, so hook patch and restore remain untested on hardware.

- `install --no-enable`: ok, `enabled:false`, warning for `/var/local`; 6,584 KiB on flash with no-CJK assets; root-owned tree, `state` owned by 311 mode 0700.
- `status`: `filesIntact:true`; supervisor `--status` rc 0 with stock running, no override, no supervisor.
- A 31-byte test preferences file owned by 311 was placed in `state`. `uninstall --keep-prefs`: ok; restore receipt `ok`, `overrideRemoved`, `sameBoot`, `lowerUnchanged`, stock PID 9708 unchanged. The preferences were saved byte-identical as root-owned 0600 through the supervisor's fd-based reader (no `ln -P`), then the test copy was removed.
- Afterwards: install directory absent; names, owners, modes, sizes and mtimes of every other entry in `/var/local/alvidaa` identical to the snapshot taken before; stock script hash unchanged; no override; same boot; no launcher process. The three retained RAM stages were then removed.

Not covered: an enabled install, the boot hook, a reboot or cold boot, and uninstall after the launcher has actually run from flash.

### Folder protection: immutable flag on the shared directory

Measured on a scratch directory in `/var/local`: `busybox chattr +i` made rename fail with EPERM even for root and blocked creating entries directly inside it; files inside its subdirectories stayed writable; `chattr -i` restored normal behaviour. SELinux is permissive on this TV.

The installer now sets the flag on the entry directly inside a tolerated writable mount root (here `/var/local/alvidaa`) after install, clears it before uninstall removes anything, and reports it as `folderProtection`. Without `lsattr`/`chattr` the protection is reported unavailable, not fatal. This supersedes the residual risk above: the directory can no longer be renamed away by another user.

**Side effect on other tooling.** `/var/local/alvidaa` is shared. While the flag is set, anything that creates, removes or renames an entry directly in it fails with EPERM, including as root: the web lane's `config.json` temp-and-rename, `stock-restart-check`, release staging. Run `chattr -i /var/local/alvidaa` before such an operation and `chattr +i` after, or uninstall the DirectFB launcher first.

### Boot hook on P1015: where it lives and what was relaxed

Root SSH is re-armed at each boot from one file, `/APPS/installer.ipk` (`314:314`, `0644`), which a vendor service running as UID 314 reinstalls with opkg; its postinst starts dropbear as root. The hook fragment is patched into that postinst after the anchor line, about 50 lines below the dropbear start. The package sits in `/APPS` (mode `0777`, not sticky) and belongs to the vendor's app user, so it has the weakness the folder protection closes for our own directory, and that user can already run code as root at boot. The installer's root-ownership check could never pass for it. Owner-approved relaxation, for the hook target only: it must be a plain single-link file, not a symlink, in a verified directory; the installer prints a warning. The package's original owner is recorded and kept on patch and restore, the file is synced and read back after each replacement, and uninstall verifies it before changing anything.

While the fragment is installed it sits between the anchor and the web lane's own block, so the web lane's bootstrap tooling refuses to modify or restore the package. Uninstall the DirectFB launcher before any web-lane bootstrap change.

### Live: hook patched, launcher disabled

`install --no-enable --ipk-path /APPS/installer.ipk` succeeded. Pulled back from the TV: the patched package is byte-identical to a host dry run of the same patch, and `backup/hook.orig` is byte-identical to the original (`ef4ad527…`). Only `./postinst` differs, by the six fragment lines; archive member order, `debian-binary`, `data.tar.gz`, the control file and the postinst mode are unchanged; no CR; `sh -n` passes on the host and with the TV's `/bin/sh`; removing the fragment on the host returns the original bytes. On the TV the package kept `314:314 0644`, one link; no staging directory was left in `/APPS`; `status` reported `filesIntact`, `hookIntact`, the immutable flag set, launcher not enabled; stock PID unchanged. After `sync` and 30 s the package hash was unchanged.

### Reboot over SSH powered the TV off (trap from finding 13, repeated)

`/sbin/reboot` does not exist here. A backgrounded `/bin/reboot` had no visible effect for 90 s. A later SSH command that included `/bin/reboot --help` was followed two seconds later by the TV leaving the network. Over the next ~15 minutes ports 8008 and 36669 stayed closed, the MAC did not appear at another address, and Wake-on-LAN did not bring it back. Finding 13 already records this: a kernel restart over SSH leaves this TV off until someone presses Power. It was not consulted before the attempt. **Whether root SSH comes back with the patched package is therefore still unverified**, and no reboot of this TV can be done unattended.

State left on the TV: hook patched, launcher installed but not enabled, immutable flag set on `/var/local/alvidaa`.

### Cold boot with the patched hook, launcher disabled: root SSH returned

The owner pressed Power. Read-only check at uptime 138 s: new boot ID `74c49498-4f60-41c4-a82f-2799d50060d5`; ports 8008 and 36669 open; root SSH working; the boot's `installer_log.txt` contains the fragment's `directfb native launcher` line once, so opkg accepted the patched package and the postinst ran through the fragment; no launcher process, no override mount, stock UI running; package still byte-identical to the verified patched one (`314:314 0644`); immutable flag still set. Stock Home on screen was not captured or confirmed by the owner in this check. The enabled boot path (`boot.sh` starting the supervisor) has still never run on hardware.

### First enabled boot: launcher starts by itself; app launch did not work

Dry run first, on the TV's shell with the session PATH and a stand-in supervisor in `/dev/shm`: `boot.sh` waited for the lower services, called the supervisor with the expected arguments (about 15 s, because `readlink` is missing and each process is inspected with `ls`), and stayed out when `runtime/fallback.json` existed. `wc` and `readlink` are not on that PATH; `dirname`, `sleep`, `ls`, `mkdir`, `chmod`, `mv` are.

`enable`, then the owner power-cycled the TV (boot ID `f03c0896-bc32-45ac-8575-6c0ca33784e1`). Owner: Lane 4 came up fairly promptly and navigation worked. Over SSH: `boot.sh` started 30 s after boot and the UI 53 s after boot; supervisor, watchdog and UID 311 UI running; override mounted; log shows `watchdog-armed` → `stock-owner-stopped` → `native-catalog` → `hotkey-config` (24065 bytes) → `ownership-granted` → `first-frame`; no fallback marker; root SSH up.

**Open defect:** the owner could not launch any app. The supervisor log has no line after `first-frame`: a refused launch is silent, so the cause is not known. `MemAvailable` was 715 MB, above the floor. The published catalogue lists 50 apps, six marked launchable (9Now, Netflix, Prime Video, YouTube, DAZN, Filmzie; not Plex), zero inputs, `snapshot:true`. Not yet established: whether this is specific to taking over 53 s into boot, or a regression since `9bda508`, the last build on which an app launch was observed on this TV. No app launch was tried in today's RAM trials of the newer builds.

### Cause: resident services report `background` after a fresh boot

The UI showed "This app cannot be launched right now". The broker now logs `native-launch-refused` with each gate and the last app statuses the UI reported. Reproduced in a laptop-started RAM trial on the same boot (so not specific to the boot start): every gate true except `idleAppsStopped`; `appStatuses` were `42=stopped, AirPlayBridge=background, AirPlayDaemon=stopped, browser=background`; source `dmp`, status `launcher/registered`. The idle rule accepted only `stopped`/`failed` on this profile. After a day of uptime these services had stopped, which is why earlier launches worked. rtype-cpu saw `browser:background` and `AirPlayBridge:paused` on the 100U7SAU; the allowance had been made for that profile only.

With `residentIdleStatus: ["browser:background", "AirPlayBridge:background"]` added to `mtk9602-hisenseui` (profile change, no rebuild), a RAM trial launched YouTube from the Apps grid by injected keys, confirmed by capture. An injected Home (code 102) did not return within 7 s and no `native-return` was logged; the trial then expired and stock was restored. **Return to the launcher on this build is unverified**; injected keys have differed from the physical remote before (finding 146).

### Stop of a boot-started launcher: watchdog did the restore

`disable` against the boot-started launcher raised "rollback not confirmed". The log shows `stop-file-detected` and no `supervisor-exit`; about 20 s later the watchdog had restored stock and written a fallback marker (`supervisor-exited`, `recovered:true`). `disable` writes the stop file and then runs `--restore` while the supervisor is acting on it; the interaction is not yet understood. Stock did come back and the override was removed. With the new boot rule, that marker keeps the launcher off at later boots until `enable --clear-fallback`.

### Uninstall after real use, then reinstall

`uninstall --keep-prefs` after the boot session: hook package restored byte-identical to the original with owner `314:314`, immutable flag cleared, the session's 449-byte preferences saved. Reinstalled enabled with the hook (supervisor with the refusal log, profile with the idle allowance): package again byte-identical to the verified patched one, preferences put back, flag set, `filesIntact`, `hookIntact`, no fallback marker. On the next observed boot (`33d0812d-ee86-4b40-b8f6-6b4914ec0d0e`), the owner still saw the refusal. Three route `3` attempts passed `idleAppsStopped` with both resident services in `background`. The only false logged check was `idleStatus`: the shared status was `QDA/paused`, not the `launcher/registered` seen in the successful RAM trial. No handoff occurred. Three earlier read-only model captures on P1015 also recorded `QDA/paused` with stock hisenseUI running. The regional application config lists `QdaLinuxApp` as a non-focusable background app, and stock Settings starts it as a background app. Neither fact makes `paused` alone proof of idle. The host-side broker change recognizes just `dmp` + `QDA/paused` during prepare on the MTK9602 profile, still requiring resident idle, registration, process identity, firmware, policy and the existing unchanged baseline before sending. Positive and negative host admission tests passed; ARM supervisor built. Attended 180-second RAM trial (supervisor `4cd04c4e2a9a`): the owner opened YouTube from the Apps grid and pressed physical Home once, returning to that grid. The receipt records `native-return`, then `trial-expired` and successful same-boot recovery (stock PID 22565, one stock process, override removed, lower unchanged, trial stage cleaned). This verifies the round trip for the candidate in RAM, not which status was present at this successful launch or whether it works from automatic startup. Installed build unchanged; automatic startup disabled.

### Verified from an automatic boot start

A supervisor-only updater was attempted and abandoned (P1015 has no `readlink` and no PID namespaces; a stale `supervisor.pid` left by the watchdog restore blocked it). Instead: `uninstall --keep-prefs` (hook package byte-identical to the original) and a fresh enabled install with supervisor `4cd04c4e2a9a` (package byte-identical to the verified patched one, `filesIntact`, `hookIntact`, no fallback marker, preferences put back). After an owner power cycle (boot `8feb5f8c-303c-42ab-a9e2-1ae0c4b0b079`) Lane 4 started on its own; the owner opened YouTube from the Apps grid and one physical Home press returned to Lane 4. The boot log has no refusal and records `native-return` for route `3` (`Youtube/paused`). The owner then reported that Plex also started and closed without trouble in the same session (owner observation; no log excerpt taken). Other apps and standby/warm reboot are still untested from a boot start. The updater code was removed from the tree unused.

### Standby, a launch that never confirmed, and no more parking on stock

Same day, boot `8feb5f8c`: after the YouTube and Plex round trips the owner put the TV in standby. On wake stock Home was up with a fallback marker `broker-failed`. The broker had not failed a rule: the UI ended its own session and the broker records that as failed. The broker now logs `session-ended` with the UI's reason and `broker-fail` with the source line.

Two different reasons were then seen:

- **Launch never confirmed (`service-timeout`).** In two RAM trials later in that boot (after the standby cycle) YouTube opened but the launcher never saw the activation it waits for; after its timeout it ended the session and stock was restored underneath YouTube, so Home had nothing to return to. Not reproduced after a fresh boot. On the next boot the wait log showed the status record still `QDA/paused` while the source was already `youtube`, and the launch then confirmed. Why confirmation stayed missing in the earlier boot is not established.
- **Standby (`display-cleanup-failed`).** On boot `0a7ca705` the standby press ended the session with this reason.

Owner decision: a failed launcher must not leave the TV on stock, because nobody installs Lane 4 next to another lane. Changes:

- After a failure the supervisor restores stock, then takes over again (`launcher-restart`). Stock is kept for the rest of the boot only after three restarts in a row that each lasted under a minute, or when the supervisor itself dies (watchdog).
- A recorded fallback marker no longer blocks a later start, in the supervisor or in the boot script.

Verified on the TV from a boot start (boot `0a7ca705`): YouTube and physical Home; standby then wake came back to Lane 4, the log showing `session-ended display-cleanup-failed`, `launcher-restart`, and a second first frame. The restart passes through stock Home; whether that was visible during standby is not known.

### Disable no longer races the supervisor

`disable` wrote the stop file and at once ran `--restore`, which kills a supervisor that is still alive. That supervisor was already restoring stock; killing it handed the job to the watchdog, which left a fallback marker and a stale `supervisor.pid`, and `--restore` then found the state lock busy. The installer now waits up to 45 s for the supervisor to finish (profiles that restore in place only). On the TV: `disable` returned success in 23 s, log `supervisor-exit` with `failure:false`, stock running, no override, no marker, no PID file. Re-enabled afterwards.

### Restart in place, and profile detection

- **Restart in place.** On in-place profiles a failed UI is now stopped and a new one started with stock still stopped (`launcher-restart`, `inPlace:true`), so the screen does not pass through stock Home. Three short-lived restarts in a row fall back to the stock restore path as before. Reboot-restore profiles (MTK9655) are excluded until tried on that hardware. This is also how standby is handled for now: the session still ends with `display-cleanup-failed`, and the launcher is restarted. Host lifecycle tests cover it; not yet exercised on the TV.
- **Launch that never confirmed.** Cause still not established; it has not recurred after a fresh boot. The activation wait is logged, and a timeout now ends in a restart instead of stock.
- **Profile detection.** `--model-profile` defaults to `auto`: on a live run the installer picks the one registry profile whose stock UI binary is on the TV and, where the profile pins firmware, whose pinned `secure_exec` matches. No match or several matches is a refusal. On this TV it reported `mtk9602-hisenseui`. The two SystemUI profiles (MTK9655, MTK9618) share a stock UI path and have no pins, so those TVs still need an explicit profile; nothing readable from the kernel on P1015 names the SoC.

Reinstalled with this build (uninstall restored the original hook package byte for byte; reinstall matched the verified patched package).

### Owner session on the restart build (boot `7eb9787e`)

Owner report, matched to the log (no timestamps in that build's log; added since):

- **Netflix, 9Now, YouTube:** launched and returned (`native-return`).
- **Prime Video failed, twice.** The launch opened Prime but never confirmed: the status record read `AMAZON/started` and then `amazon_ignition/started`. The broker learned the first id it saw and then refused the second (`activation app`), so the session ended with `service-timeout` after 15 s. Each time the UI was restarted in place (`launcher-restart`, `inPlace:true`, then `ownership-granted` and `first-frame` with no stock stop in between), which is why the owner landed on the dashboard instead of the Apps grid. This is the first hardware evidence that the in-place restart works. Likely also the earlier unexplained `service-timeout`, though that one was YouTube and is not proven the same.
- **After the second Prime failure, launches were refused.** Route `2`: the current source was still `amazon` (`sourceFree:false`), Prime having been left running under the restarted launcher. Route `1671`: `qualified:false`, sub-check not logged then (now logged as `qualify-refused`). Later launches worked again.
- **Inputs, Settings (Backlight) and hotkeys** worked as expected. An app button pressed while inside another app does nothing; the owner must return to the launcher first. Not implemented.
- **Standby:** Lane 4 was up on wake. The log shows the suspend status storm arriving while Netflix was the running app and a `native-return` (rule `state`) afterwards, with no `display-cleanup-failed` and no restart. Standby from the launcher's own screen was therefore not captured in this run; that cause is still open.

Fix: a native app may now own several status ids. Any id seen `started` while the current source and session are our own launch is accepted before activation; after activation only ids named after our source (`amazon_ignition` for source `amazon`). Host test covers the Prime sequence and that an unrelated `DMP/started` is still ignored. Not yet on the TV.

### Native status IDs are not launch identities (host candidate)

This supersedes the alias-learning fix above for the standalone C++ broker. The native route is identified by the **requested source and the session ID sent with the launch**, not the name of the last status reporter. Activation still requires post-baseline observations confirmed by a snapshot and the `started` lifecycle state; that state alone cannot identify an app or prove a visible first frame. Returning after an app closes requires a fresh left state (`paused`/`stopped`), a transition to a resting source outside the launch session, then the existing settle and idle checks. A physical input is not Home. Browser routes still check the app ID supplied in their launch request. Boot admission checks are unchanged.

Host regression: a matching session on HDMI and a previous session on the requested source both refuse activation. An opaque reporter name doesn't block the correct source/session. A pause alone or HDMI does not arm return; a subsequent home transition and confirming idle snapshot do. No new TV evidence or standby change.

### Live on P1015 (boot `848a3e2a`): Prime passes twice; standby root cause captured

Clean reinstall on `192.168.50.34`: `uninstall --keep-prefs` restored stock on the same boot (`stockPid: 9123`, `overrideRemoved: true`, hook restored to `ef4ad527…`); `install` staged supervisor `46878685…` with UI `bad0a329…`, matched the verified patched hook (`8c39d95f…`), locked `/var/local/alvidaa` (`+i`), and restored the 470-byte `alvidaa-prefs.json` byte-identical (`7ec0186f…`).

After an owner power cycle (boot `848a3e2a-047a-4aec-8c9d-0a10968f81d2`, `watchdog-armed` → `ownership-granted` → `first-frame`):

- **Prime Video (route `2`, twice): passed.** Both launches stayed open past 20 s without timing out and returned to the Apps grid on a single physical Home press (`native-return`, `statusAppId: "amazon_ignition"`, `appStatus: "stopped"`, `sourceName: "None"`, `rule: "launcher"`, `settleMs: 2228` and `1831`, `retries: 0`).
- **Standby from Lane 4: in-place restart worked (no stock flash), root cause of `display-cleanup-failed` captured.** About 10 s after the second Prime return, with no app open (`native: false`), Power triggered `app-notification` (×3) → `settings-forced-ownership-loss` → `renderer-returned result=422552489` → `session action=failure detail=display-cleanup-failed generation=3` → `shutdown-starting`. Neither `focus-lost` nor `release-request` appeared in `ui-trail`: one of the silent `stop_graphics()` APM callbacks in `native_replacement.cpp` (`onSTRSuspending`/`onSTRSuspend`/`onSuspend`/`notifyClientSuspend`) cleared `focused_` and set `paused_`, which `native_prepare_release` treats as forced ownership loss (`-1` → `DFB_FAILURE` → `clean = false` → `display-cleanup-failed`). The supervisor restarted the UI in place (`launcher-restart`, `inPlace: true`, `failedStarts: 1`, `ownership-granted` +167 ms, `first-frame` +2.87 s). Stock Home did not flash, and Lane 4 woke up working, but restarting the UI process reset the UI to the dashboard and lost the highlighted tile / grid position.
- **YouTube after wake (route `3`): passed.** Ignored a pre-switch `AirPlayDaemon/started` on `sourceName: "None"` (`activation stale source`), confirmed launch, and returned cleanly on physical Home (`native-return`, `statusAppId: "Youtube"`, `appStatus: "paused"`, `settleMs: 802`).

### In-process STR standby/resume (matching stock `hisenseUI`, boots `64a78c6f` and `992088b0`)

Disassembling stock `hisenseUI` (`LauncherApplication`, vtable at `.rodata` `0x69ea0`) and `systemserver` (`AppCurator*` + `ApplicationManager::STRSuspend`) on P1015 established why Lane 4 restarted on standby and how stock avoids it:

- Stock `hisenseUI` keeps DirectFB open across standby: `onSuspend`, `onSuspendEx`, and `notifyClientSuspend` are no-ops returning `0`; `onSTRSuspending`, `onSTRResuming`, and `onSTRResume` check `reason == 2` and return `0` without closing DirectFB; `onSTRSuspend` checks `reason == 2`, waits for JS suspend ack, and calls `AppManagerClient::notifyAppStatusInfo(appName, 8 /* APP_STATUS_FINISH_SUSPEND */)` before returning `0`.
- `systemserver`'s `AppCurator` state machine has two standby depths:
  - **Short standby (`WorkingState` → `IdleState` → `WorkingState`):** `onSuspendEarlyEvent` sends `onSTRSuspending(..., 2)`; waking before deep STR runs `IdleState::onResumeLateEvent`, which sends `onSTRResuming(..., 2)` and **never sends `onSTRSuspend` or `onSTRResume`**.
  - **Deep STR (`IdleState` → `SleepingState` → `IdleState` → `WorkingState`):** sends `onSTRSuspending(..., 2)` → `onSTRSuspend(..., 2)` → `onSTRResume(..., 2)` → `onSTRResuming(..., 2)`.

Fix in `backends/directfb-launcher/native_replacement.cpp`: track `str_suspended_` during STR (reason `2`) so `onSTRSuspending`/`onSTRSuspend` and in-STR `onLostFocus`/`onSuspend`/`onSuspendEx`/`notifyClientSuspend` keep DirectFB open (`onSTRSuspend` reports `APP_STATUS_FINISH_SUSPEND (8)` via optional `dlsym`), while `onReleaseResource` and `onDestroy*` still tear down graphics unconditionally. Both `onSTRResume` and `onSTRResuming` call `finish_str_resume()`, clearing `str_suspended_`, reacquiring `"launcher"` focus if `handleLostFocus` fired during STR, and flagging a wake redraw. Host regression (`test_native_replacement.py`) covers both deep STR and short standby (`onSTRSuspending` → `onSTRResuming` → immediate non-STR `onLostFocus` teardown).

Live verification on `192.168.50.34`:

- **Boot `64a78c6f-b698-45cb-a648-eb0ba4236887`** (`alvidaa-ui` `f9349bf1…`, before `onSTRResuming` cleared `str_suspended_`): standby from the Apps grid survived in-process (same `hisenseUI` PID `6668`, zero `launcher-restart`, zero `display-cleanup-failed`, grid position preserved); `/var/log/log.txt` revealed that the ~26 s standby only delivered `onSTRSuspending` (`71.71 s`) → `onSTRResuming` (`99.12 s`), motivating the `finish_str_resume()` fix in `onSTRResuming`.
- **Clean reinstall + boot `992088b0-e5cf-4ea7-af51-dc4ecb1ec5ab`** (`alvidaa-ui` `a227876f…`, `alvidaa-supervisor` `46878685…`, hook `8c39d95f…` `hookIntact: true`, `filesIntact: true`, `/var/local/alvidaa` `+i`, `alvidaa-prefs.json` restored byte-identical `efdebcf3…`):
  - **Standby from Apps grid: passed in-process.** Power-off triggered `onSTRSuspending` (`65.09 s`), wake triggered `onResumeLateEvent` (`74.73 s`) → `onSTRResuming` (`74.88 s`). `hisenseUI` stayed on the same PID (`6706`, `generation: 1`, zero `launcher-restart`, zero `display-cleanup-failed`), with no stock-home flash and the highlighted Apps grid tile preserved.
  - **Post-wake YouTube (route `3`): passed.** Launched cleanly after wake (`83.82 s`, ignoring pre-switch `AirPlayDaemon/started`), accepted remote navigation, and returned cleanly to Lane 4 on physical Home (`native-return`, `statusAppId: "Youtube"`, `appStatus: "paused"`, `sourceName: "None"`, `rule: "launcher"`, `settleMs: 814`, `retries: 0`).
  - *Scope note:* Deep multi-minute STR (`IdleState` → `SleepingState`, delivering `onSTRSuspend`/`onSTRResume`) is covered by stock `hisenseUI` parity + host tests and not yet observed on a long TV sleep.
