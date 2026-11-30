# Current native Shell: Plex owned round trip and clean termination

Trial `fmtv-20261117T044851Z` passed with ARM candidate
`648cc3dc4c7ea186682a064172affd6a1dbb89f28039c7fa4120cd36bac5fee7`
(2,388,564 bytes). The finite navigation-budget correction is described in
[118](118-plex-trial-navigation-budget.md).

The real 50-app catalog was traversed to Plex at index 34, without filtering,
reordering or preference writes. Private, explicitly labelled test inputs
completed step 73 and caused exactly one `native-model-submitted` receipt.
Generation 1 entered `wait-return` for app 42. After the existing observation
interval, the supervisor made one explicit owned exit request through the
existing service, not a fabricated vendor key/event.

A correlated generation-2 display followed. The native frame reported the
restored Apps view, index 34, selected app 42, revision 86, idle false and no
shortcut. This satisfied the independent lifecycle and restored-view checks.
The one-shot graceful finish then produced a second `graphics-released`,
`unregister-returned` result 0, `replacement-exit`, and actual process exit
`{code:0, signal:null}`. Forced exit 126 was not used or accepted.

The Python runner exited 0 with `plexCompleted:true` and no trial, upload or
capture errors. Stock recovery succeeded on the same boot with lower service
identities unchanged, override removed and stage removed. The recovered stock
GUI identity was PID 10373/start 32308035; revalidate before later actions.
Private evidence remains under
`server/keys/native-plex-profile/trials/fmtv-20261117T044851Z.jsonl`.

## Limits

This is current-build, supervised, private-input launch/owned-return evidence.
The mode deliberately neither requests nor accepts screenshots; it does not
qualify physical-remote input, Plex authentication/content, other apps, sources,
PIN authorization, numeric hardware settlement, or the full UI replacement.
No reboot, wake, persistent startup edit, settings mutation, or credential read
was used. Full replacement remains incomplete.
