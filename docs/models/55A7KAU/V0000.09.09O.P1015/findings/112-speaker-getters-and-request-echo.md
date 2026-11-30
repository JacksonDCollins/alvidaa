# Concrete speaker wrappers do not supply fresh readback

Read-only static inspection of `liblodock.so` resolves the factory and speaker
wrapper calls. No vendor execution or TV mutation occurred. The artifact is
4,093,716 bytes, SHA256
`a19d07188500871770bcecfa1e2ffe18077d32089be35a8d53be2ccbd8e4fcf1`.

## Factory and alternatives

`createPortFactory` (`0x46968510`) constructs `lo::dock::PortFactory`.
Factory slot +0x2c resolves to `getSound` (`0x46968598`); selector0 is the speaker.
It obtains driver class13 via `getLoHalCore`/`HalCore::getDriver`, casts to Audio,
and installs either `HalSpeakerMain` or fallback `BspSpeakerMain`. The live
selection has not been established.

- HAL setter: `HalSpeakerMain::setVolume`, `0x46a499a8`.
  Its `main_setVolume` (`0x46a52338`) calls individual `HalPath::setVolume`
  operations. Lower path errors can be logged and skipped while the logical value
  is stored and the wrapper returns zero. Other failure branches return errors,
  so this is not an assertion that every invocation succeeds.
- HAL getter: inherited `Speaker::getVolume` (`0x469dabf0`) does not write its
  output reference and returns5. It is not hardware readback.
- BSP setter: `BspSpeaker::main_setVolume` (`0x46983e14`) calls imported
  `HUI_AOutSetVolume`, then caches the clamped logical value on lower success.
- BSP getter: `BspSpeaker::getVolume` (`0x46982b7c`) reads that cached member +0x4c,
  not a physical volume register.

The concrete HAL Audio-driver slot +0x58 and BSP `HUI_AOutSetVolume` implementation
remain outside this trace. Their return/late-effect semantics are unestablished.
Inspecting them would still not automatically create an exposed completion API.

## VolumeInfo is request-derived

The sound-task dispatcher reloads the original request after `handleSetVolumeReq`
and copies its fields into `handleSetVolumeInd` (`0x01563a9c–0x01563ac8`). The
speaker value comes from request word +4. `handleSetVolumeInd` (`0x0166def0`)
forwards those fields without querying either concrete getter or hardware.

Thus VolumeInfo on this path is a request echo after handler execution, not
independent evidence of what hardware applied. This compounds the previously
established discarded request identity, swallowed lower failures, and no-op
model VolumeInfo handler.

## Decision

The numeric/model/sound interfaces inspected so far do not provide a usable
public apply/restore completion boundary. No production qualification follows
from cached equality, numeric notifications, wrapper success, or VolumeInfo.
New write qualification remains off. Further low-level tracing is paused while
independent native-UI acceptance work proceeds; no user safeguards are relaxed.
PIN authorization remains a separate unresolved requirement. Full settings
replacement is not complete.
