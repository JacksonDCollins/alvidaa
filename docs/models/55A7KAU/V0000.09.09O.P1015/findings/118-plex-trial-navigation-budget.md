# Current native Plex trial: navigation exceeded the initial budget

Trial `fmtv-20261117T043628Z` used ARM candidate
`648cc3dc4c7ea186682a064172affd6a1dbb89f28039c7fa4120cd36bac5fee7`
(2,388,564 bytes). Canonical tests passed: 31 native Python, 27 trial Python,
and 30 Plex/navigation JavaScript tests. Active diagnostics on five integration
files were clean, and configured ARM compilation succeeded.

The initial 90-second trial expired during real catalog traversal: 66 input
steps, last displayed Apps index 31 (app 162), generation 1. Median reported
render duration was 691.909 ms. There were **zero native-model-submitted
receipts**: this attempt did not launch Plex or establish any app return.

Recovery succeeded on the same boot; lower service identities were unchanged,
stock GUI was explicitly restored, and both override and stage were removed.
Recovered GUI identity was PID 9223/start 32228598; this is historical evidence,
not authority for later actions. Private evidence is in
`server/keys/native-plex-profile/trials/fmtv-20261117T043628Z.jsonl`.

The helper and outer supervisor now share one finite 300-second deadline to
accommodate real frame costs plus the existing 32-second app interval. Startup
remains bounded at 15 seconds, each input receipt/redraw at 3 seconds, and final
shutdown at 6 seconds. The 128-item/259-step limit, exact app-42 selection,
per-step fresh redraw, ownership/resource admission, genuine return, exit-zero
requirement, and recovery checks are unchanged. All 30 Plex/navigation tests
passed after the deadline correction. This correction is not target success.
