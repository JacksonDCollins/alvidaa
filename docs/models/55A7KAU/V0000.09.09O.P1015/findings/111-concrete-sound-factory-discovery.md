# Resolving the concrete sound port factory

`libloport.so` (506,340 bytes; SHA256
`e9d1e094001675586730b1d37d8b6cd43ddfc0d35a14d22d9cec19fa543fbebb`)
contains the factory holder and abstract interfaces, not the speaker implementation.
`Pier::getFactory` at `0x43aafd40` returns the installed shared pointer;
`setFactory` at `0x43aafb9c` installs it. Factory virtual slot +0x2c resolves to
`__cxa_pure_virtual` in the base vtable.

`tvmain`'s `FrameApp::performSetupDone` calls imported `createPortFactory` at
`0x008fefc4`, then installs the returned object. The concrete exporter must be
resolved before interpreting the speaker setter at the returned object's
virtual slot +0x10.

## Exact exporter found

Parent inspected exports only in named same-image dependencies. `liblohal.so`,
`liblohal-component.so`, and `libhalsystem.so` did not export `createPortFactory`.
A narrow exact-symbol search through `tvmain`'s direct dependencies found the
export in the sixth inspected DSO:

- **`liblodock.so`**, 4,093,716 bytes
- SHA256 **`a19d07188500871770bcecfa1e2ffe18077d32089be35a8d53be2ccbd8e4fcf1`**
- `createPortFactory`: **`0x46968510`**, size **0x88**

Only the matching dependency was retained from that search; nonmatching temporary
files were removed. Extraction used read-only `debugfs` against the saved image,
whose SHA256 was checked unchanged before and after. No mount, vendor execution,
TV access, or settings mutation occurred. Host memory/disk floors were checked.

## Separate sound RPC does not yet provide completion

The saved `tvmain` implements a separate `sound` service. Its volume command
wrapper (`0x01fac7c4`) dispatches with `frame::MsgIds::none`, rather than retaining
a unique incoming setter identity. Outgoing `onVolumeInfoNotify` (`0x01faf28c`)
serializes a cross-process notification, but live reachability, fresh hardware
readback, error propagation, and request correlation have not been established.
No independent volume-read command was found among the examined volume entries.

This is not permission to bypass the existing model service or initialize another
hardware owner. The next static trace is limited to the concrete factory and its
speaker setter/readback semantics. Production qualification remains off; an
internal synchronous return alone would not repair the public numeric completion
contract documented in findings109 and110.
