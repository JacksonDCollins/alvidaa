# Main-volume notifications can precede sound submission

A bounded static trace of the saved `tvmain` establishes a stronger limitation
than missing RPC acknowledgement documentation. No vendor binary was executed,
no TV setting was changed, and production qualification remains off.

## Exact binding

The literal `kilby.sl2.i32.sound.main.volume` at `0x024e7b0c` is used to construct
`ModelComponentSound`'s `NumericIntegerValue` at member +0x1b4 (`0x01076fa0`).
That same member is registered against `onSetValueMainVolume` at `0x0107f65c`;
the handler pointer resolves through GOT `0x0297be10` to `0x01054d78`.
This is string/object/handler dataflow evidence, not a method-name inference.

## Model commit before sound request

The handler creates a `ValueWatch`, clips the requested value, calls
`setResultingValue` at `0x01054e28`, and releases the watch at `0x01054e84`.
Only afterwards does it select and call the speaker/Bluetooth/headphone route.

Final watch release reaches numeric commit and can invoke `emitObserverEvents`
synchronously (`0x01290f18`). Thus a numeric observer can receive the new model
value before a sound request is even submitted. The client cache itself is not
optimistically updated by its setter, but this server-side model value still
cannot be treated as hardware readback or request completion.

For speakers, `setValueSpeakerVolume` (`0x01052db4`) compares cached values and can
skip downstream submission on equality. Otherwise it updates the speaker model,
calls `sendVolumeParams(1)` (`0x01052e98`), then immediately calls
`updateMainVolume`. That recomputation reads cached per-output model values; it
is not hardware feedback.

## Downstream indication does not close the gap

The sound interface is `kilby.lm.interfaces.sound`. Its concrete
`SoundServiceListener::cmdVolumeSet` (`0x0192a548`) copies parameters and submits
message6913 through `MHS_Send` (`0x0192a5ec`). It returns zero even after its
failed-send cleanup path and does not retain the original numeric setter ID.

The sound task calls `handleSetVolumeReq` (`0x01563a98`) and then
`handleSetVolumeInd` (`0x01563ac8`) without testing the former's return. That
indication is not demonstrated hardware acknowledgement. At the model boundary,
`onVolumeInfoNotify` posts an event whose registered `handleVolumeInfoNotify`
(`0x010121a8`) is a no-op. It does not update main volume or resolve a setter.

The speaker request reaches a factory from `lo::port::Pier::getFactory()` and
calls an unresolved concrete port setter. The next specific dependency is
`libloport.so`; its return and any exposed readback/completion contract remain
unestablished. Even a synchronous internal setter would not by itself make the
existing public numeric notification a usable completion barrier.

## Qualification consequence

Do not enable `legacyScalarObservedWrites` from a desired-value notification or
restoration equality. Such observations can precede downstream submission, and
cached equality can prevent a retry from reaching hardware. The existing
ordered-fake tests validate the adapter's assumptions only; this firmware trace
does not satisfy those assumptions. A usable completion/recovery contract remains
required before a mutation trial can qualify safe settlement.
