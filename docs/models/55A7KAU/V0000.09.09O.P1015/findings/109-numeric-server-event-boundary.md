# Numeric RPC server: event posting is not settlement

Read-only static analysis of the saved, same-image `libapp-biz-stub.so`
(SHA256 `f8dbf0da787163ba581559474ed93c0b9795c84cc2271907c9456047921e7ac1`)
located the numeric server missing from the original seven-artifact investigation.
No TV settings were changed and no qualification flags were enabled.

## Exact dispatch

`ServerBroker::registerMessageHandlers` at `0x48f832a0` registers command1004,
subtype0, at `0x48f83494`. Relocations identify the integer serializer and
`numericIntSet` wrapper (`0x48f8cffc`), which calls `numericIntSetCb`
(`0x48f8cc30`). The latter resolves the property access, reads payload integer
at +8, and invokes virtual `setValue(int)` at vtable offset +0x0c.

On success it unlocks and returns zero without sending success, cache, or
notification messages. A nonzero lookup/setter status instead invokes
`sendErrorReplyNoLock` at `0x48f8ce20`. Error2001 carries the property name and
`[1004,status]`; 1004 is a command number, not a unique request identifier.
The inspected client does not expose that integer vector as scalar completion.

In `tvmain`, generic `NumericIntegerValue::ValueAccessNumericIntegerImpl::setValue`
at `0x012a5924` constructs `ModelAPIModifyNumericValueEvent`, calls application
`postEvent` at `0x012a59c0`, and maps nonnegative posting status to zero. It does
not wait for the property-specific event handler or hardware. The exact live
property binding and downstream completion still require investigation.

## Observer messages are not a completion sequence

`ObserverNumericIntegerImpl::cacheNotification` (`0x48fb11ac`) sends cache2015
when initialized, or records the requesting endpoint otherwise. A connection
request can therefore cause cache2015 independently of any setter.

`notifyNewValue` (`0x48fb6c50`) sends cache2015 to pending endpoints for its first
initialization, or notification3001 when already initialized. These are alternate
branches, not a guaranteed 2015-then-3001 pair for each setter. Initialization is
marked before the cache-send attempt. Sending is not receiver acknowledgement.

The generic model commit path (`0x012a5dac`) can suppress notification when the
resulting value equals the current value (`0x012a5ec0–0x012a5ed0`). Consequently
there is no guaranteed one-notification-per-setter relationship either.

## Consequence and next bounded step

Neither successful submission, cache equality, nor receipt of a numeric observer
value establishes request-correlated completion or absence of later effects.
Production mutation and restoration qualification remain off.

The next trace is the fixed `kilby.sl2.i32.sound.main.volume` binding and
`ModelComponentSound::onSetValueMainVolume` (`0x01054d78`), including its downstream
sound request/response and model commit ordering. It must establish the actual
property binding, not infer it solely from a matching method name. This does not
expand authorization to PIN data, hardware execution, or unqualified writes.
