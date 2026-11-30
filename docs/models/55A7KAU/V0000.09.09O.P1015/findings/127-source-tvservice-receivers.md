# Concrete TV-service receivers; preliminary publication is not completion

A bounded offline trace located receivers for finding126's internal source events
inside saved tvmain, SHA256
`c96ad771d8127ef17caaf52d05a3c96e3775201a140119b99b7fc0d3af4a0668`.
Evidence/report: `/tmp/source-event-receiver-WXA5C0/report.md`.

ModelComponentTvService's constructor (`0x00de37e4`) registers event
`0x018000b9` at `0x00de8f3c` and `0x018000ba` at `0x00de8fbc` through application
vtable slot +0x34. Constructor/GOT evidence resolves their callbacks to
`handleSourceChangeNotify` (`0x00e2356c`) and `handleSourceUpdateNotify`
(`0x00e23740`). This identifies a concrete receiver, not merely a matching
symbol name. Runtime registration success/delivery and other subscribers remain
unproved.

The change handler resets local status/timeout state and forwards the event's
name/path/uuid/ancestor, boolean and ActionType to `tvserviceChange`
(`0x00e4d49c`). That helper contains state-dependent saving/processing paths and
a concrete NONE-name rejection returning -1. No universal acceptance predicate
was established by the bounded trace.

The update handler similarly resets state, then calls `tvserviceUpdate`
(`0x00e44dd0`). For non-TV inputs it constructs a 16-string vector with
slot0=extin, slot1=name, slot7=path and slot6=1, publishing requested/resulting
values at `0x00e44fcc/0x00e44fdc`. That preliminary publication is not proof that
the following change request has settled. Follow-up constructor evidence at
`0x00de5508–0x00de5538` binds this member (+0x2664) to
`kilby.sl2.vstr.tvservice.play.main`; SDK slot6 is PLAY_ACTIVE. Thus that named
field can be published before completion, not merely a similarly shaped vector.
The bounded follow-up verified both input hashes and 103 disassembly words;
report: `/tmp/source-update-property-I9LoZS/report.md`.

Name/path/uuid/ancestor are forwarded; these handlers do not establish a unique
immutable operation receipt or hardware-completion predicate. Early upstream
acknowledgement, mutable session labels and failure wakeups remain excluded as
success evidence. Full downstream state-machine/callback semantics remain open.

The worker compared 123,425 instruction/data words (including overlapping
excerpts) against ELF bytes and checked three GOT resolutions. This was host
static analysis only: no TV, network, vendor execution, credentials or source
UI enablement. Candidate006 remains undeployed and full replacement incomplete.
