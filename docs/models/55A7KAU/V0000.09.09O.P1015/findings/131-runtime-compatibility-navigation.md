# Runtime compatibility fix: canonical build and bounded navigation

Independent narrow review cleared the pathname snapshot-binding blocker from
finding130. Reviewed implementation imported with baseline verification and
backups under `/tmp/runtime-compat-import-zsjreuyr`. Existing base build outputs
were also backed up before rebuilding. No system library was replaced.

Canonical validation: 28 host ABI/termination tests pass. Both ARM build paths
issued fresh manifests recording the repaired checker's hash and the pinned
TV runtime. Native candidate010 SHA256:
`4fbb0d2603fc2415886668733fee64b644e8e06bf540763f9707d20b3ff9c344`.
Base binary SHA256:
`806d712905c7a6253c4024587244b8c4c72edb6f190351bc998030d109ef4139`.
Six scoped active LSP probes reported no errors, with intentional dispositions
still present; this is not a whole-workspace clean result. Task149 remains open.

## TV navigation acceptance

Trial `fmtv-20261117T105638Z` ran the existing navigation-only mode. First frame,
correlated dock and Apps captures, and navigation completion verified; no trial,
upload or capture errors. Apps image inspection shows native tiles, cached icons
and letter fallbacks. No app launch, source switch or settings mutation requested.

Recovery verified same boot `543b59ed-f384-44d1-90cb-b1d397d5d9e3`, stock GUI
PID13594/start34501899, unchanged lower services, removed override and stage.
Unregister returned0; renderer process returned126. **Do not call this a clean
owned return or exit0.** It qualifies the runtime startup fix and bounded native
navigation, not physical-remote operation, app lifecycle or ARM exception fault
injection. Host exception semantic tests and static ARM EHABI inspection remain
distinct evidence.

Private receipts/images remain in server/keys. Public log:
`/tmp/native-current-navigation-010.log`. Full replacement is still incomplete;
source/PIN/hardware-setting authority and broader acceptance remain unresolved.
