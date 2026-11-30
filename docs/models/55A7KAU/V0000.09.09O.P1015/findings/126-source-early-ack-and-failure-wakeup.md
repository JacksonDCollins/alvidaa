# Actual source consumer acknowledges early; failure can wake resource wait

Two bounded offline traces followed finding125's actual command and resource
signal, without TV access or production-code changes.

## sourceSwitchForApp consumer

Saved tvmain SHA256 remains
`c96ad771d8127ef17caaf52d05a3c96e3775201a140119b99b7fc0d3af4a0668`.
The consumer calls `postResult` at `0x012633c4`, before `createPathForApp` at
`0x012633e4`. Arguments are `(input/appId, physicalPath, fourthString, ActionType)`;
session remains separately stored in mutable member +0x1208. The early result
therefore precedes even empty-name rejection and internal dispatch errors.

`createPathForApp` (`0x012572e4`) can publish `None` as current app source, calls
an unresolved video-service virtual slot, and then posts internal service events.
For HDMI/AVS it sends SourceUpdateNotifyEvent `0x018000ba`, ignoring that helper's
return. SourceChangeNotifyEvent `0x018000b9` follows, with name/path/uuid/ancestor
and ActionType fields. Its immediate post status propagates; it is not a receiver
execution or hardware-completion receipt. The fourth string is logged as uuid
here, but required UUID semantics are not established. These are the actual
SDK-true consumer semantics, not an assumed Extin-command equivalence.

Report/artifacts: `/tmp/apm-app-consumer-d23ZN9/report.md`. The worker verified
2,903 instruction/data words against saved ELF bytes. Receiver/queue semantics,
video-service virtual target and eventual completion remain unresolved.

## Resource signal can represent failure

Saved systemserver SHA256 remains
`605e93f1c83a1155c10528789f0586989b8162f25a8317a276bbd47965b1323b`.
The identified direct caller of `sendResourceSignal` is `0x002fa984` in
`handleApmEventMessage`. Indirect/external callers were not ruled out.

The producer checks the sourceManager/apm routing strings and parses sessionId,
sourceName, lastSwitchChannel and result. SessionId is not used in the signal
decision. An empty lock-source member permits signaling; otherwise a map lookup
and source-name equality gate it. This is optional name filtering, not binding
to a unique session, path or request.

Crucially, `result == "fail"` (`0x002fa54c–0x002fa554`) logs failure, modifies
lastSwitchChannel, and rejoins before that same filter and signal. Failed source
switches can therefore wake the waiter. `sendResourceSignal` itself carries no
identity/result and stores no completion predicate. `handleResourceResult(int)`
is not an alternative grant: it ignores its argument and returns zero without
signaling.

Report/artifacts: `/tmp/apm-signal-provenance-zREZij/report.md`. Together with
finding125's wait-result handling, this excludes a successful condition wait as
proof of successful acquisition. Event authenticity, map initialization,
concurrency, hardware ownership and safe source return remain unqualified.

Source authority stays disabled. No PIN, credential or vendor-runtime access was
used. Full replacement remains incomplete; these discoveries do not justify
weakening admission or recovery barriers.
