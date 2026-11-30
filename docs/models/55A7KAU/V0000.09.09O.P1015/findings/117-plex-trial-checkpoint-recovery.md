# Plex-only trial: recovered checkpoint is not target-qualified

The implementation worker reached its30-minute deadline. Its isolated source
snapshot was retained at `/tmp/alvidaa-plex-current-8cj493p1`; no Plex-trial changes
were imported or deployed. Parent recovery executed the retained tests after the
last edits:30 native Python tests,27 trial/CLI Python tests, and6 Plex JavaScript
tests passed. These are host fixtures, not a successful device round trip.

Independent read-only review is examining the recovered implementation. Parent
inspection identified two concrete integration concerns for reproduction:

1. The takeover receipt callback contains an unconditional
   `Plex lifecycle incomplete` throw whenever the trial is not yet complete,
   before dispatching receipts to the Plex controller. In an asynchronous
   EventEmitter callback this can abort the supervisor rather than progress the
   lifecycle, despite helper tests passing.
2. The supervisor requests SIGTERM after an owned return but requires child
   exit0. Existing native teardown deliberately reports forced ownership loss
   and can exit126 on that signal, as established by the prior navigation trial.
   The new mode must either establish a genuine clean termination path or keep
   verified owned return separate from explicitly forced termination/recovery.
   Arbitrary exit126 or stock recovery must never substitute for owned return.

No target trial will run with these unresolved concerns. The fix needs executable
coverage of the actual receipt dispatcher and teardown acceptance, not only the
standalone state-machine helper. Existing PIN/settings restrictions, launch
profile checks, memory floors, and restoration safeguards remain unchanged.
