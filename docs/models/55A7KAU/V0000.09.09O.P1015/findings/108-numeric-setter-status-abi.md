# Numeric setter ABI: send status is not completion

## Static client evidence

The saved `AccessNumericIntegerImpl::setValue(int)` implementation at
`0x4198df6c` deliberately returns a signed integer: it preserves the
`ClientBroker::sendCmd` result and moves it into r0 at `0x4198e144`. The
rejected-state path returns -11. Its callable ABI is `int (*)(void*, int)`, not
`void (*)(void*, int)`; the mangled name does not encode that distinction.

The method does not optimistically store the numeric cache or invoke observers.
It constructs command type **1004**, subtype **0**, carrying the property name
and integer. The subtype is fixed, not a per-request identifier. A further zero
word has unestablished semantics and is not treated as a correlation token.

`ClientBroker::sendCmd` calls `frameLmqIOServiceSendStructure`; a nonnegative
lower-level result maps to 0, a negative result to -22. There is no reply wait or
completion registration in this inspected path. **Zero means send-call success,
not backend acceptance, application, or settlement.**

Incoming numeric cache2015 and notification3001 update the client value and invoke
the observer sweep. The public `changed(int)` callback carries only a value.
It does not identify a setter, distinguish cache from notification origin, or prove
that a message was generated after a particular setter was processed. The generic
error2001 callback does not expose scalar completion to this application either.

## Canonical correction

Both `NativeSettingsRpc::Abi::setInteger` and the legacy
`NativeModelService::adjust_setting` binding now use the signed integer ABI.
Nonzero send results no longer report successful submission. Zero remains a
submission indication only, not a success/restore completion receipt.

An admitted failure remains uncertain in the asynchronous adapter: it does not
acknowledge clean release or invent settled rejection. The correction does not
enable qualification flags, persistent workflows, or a new production worker.
String-setter return semantics were not established by this numeric trace and
were not guessed or changed.

Host regressions cover -11/-22 rejection, zero without optimistic cache change,
legacy connection cleanup, and admitted failure retaining the ownership barrier.
Explicit discovery of all canonical `test_native_*.py` modules passed **16 tests**,
including raster with real packaged assets. A separate linked ARM build also
passed: `native-numeric-status-candidate-002/native-replacement-fmtv`,
2,370,656 bytes, SHA256
`c1b69aff0b976305835677faa907a6b05f561025e3f750a0004b2a98c69895df`.
This candidate has not been deployed; the previous render-trial binary remains
preserved. No on-TV setter was called.

## Remaining server-side evidence

A bounded investigation is locating command1004 dispatch and ordering relative to
backend notifications. Relevant already-saved artifacts include `libframe.so`,
`libframe-component.so`, `libmodel-api.so`, model-access/client libraries,
`systemserver`, and `tvmain`. Read-only process mapping metadata confirms the core
processes load the frame/model client modules; filenames alone do not identify
the server implementation. The small saved model API library was not in the
current query manifest, so it is not silently treated as a pinned target fact.

The seven-artifact search did not locate the server, but identified the actual
client service literal `MODELRPC_SERVICE_NAME` and prioritized `tvmain`'s
`DT_NEEDED` dependency `libapp-biz-stub.so`. Parent extracted that specific library
read-only from the verified saved image: 375,612 bytes, SHA256
`f8dbf0da787163ba581559474ed93c0b9795c84cc2271907c9456047921e7ac1`.
It contains the service literal and `lomodelrpc::ServerBroker` exports. Detailed
numeric dispatch/notification analysis is now scoped to this newly found artifact;
the prior negative search is not being repeated.

Extraction trap: linking the temporary output from `/tmp` into the firmware
artifact directory failed with `EXDEV`. A temporary directory on the destination
filesystem allowed atomic no-overwrite publication. The source image hash was
verified unchanged before/after extraction; no mount or TV modification occurred.

Until server ordering and termination semantics are established, cached equality
or an uncorrelated notification must not qualify scalar apply/restore completion.
PIN restrictions and all resource/recovery safeguards remain unchanged.
