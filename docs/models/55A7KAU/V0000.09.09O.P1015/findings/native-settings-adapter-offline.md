# Native settings adapter: offline ABI and teardown traps

Offline-only implementation in an isolated snapshot; no TV/LAN/keys access,
vendor executable/library execution, deployment or startup changes.

- Saved `libmodel-rpc-client.so` exports confirm C++11 numeric value/min/max and
  `setValue(int)`, string `setValue(const std::string&)`, string-vector size/read,
  and positional `Argument` action invoke. These are transport evidence, not
  mutation permission or success semantics.
- Parent-supplied static disassembly shows numeric getter reads the cached value
  at access offset `0x54` with initialized state at `0x40`. Equality after setter
  return, even through a newly connected access, is **not established backend
  settlement**. Shared-root access reuse and optimistic cache behavior must be
  qualified. New asynchronous writes remain disabled.
- Parent-supplied static numeric observer dispatch (`4198f7f8`, slot `0x0c`, r1
  from `0x54`) supports a candidate `changed(int)` signature but is not a target
  callback qualification. No numeric observer is installed by this adapter.
- Existing `window.c` destroys renderer resources before `launcher_run_owned_ui`
  returns. Checking settings suspension only afterward cannot protect ownership.
  The new optional presentation pre-teardown barrier retains all resources and
  polls on refusal; forced loss releases owned graphics without a clean handoff
  receipt. Host tests exercise the real window cleanup path.
- An old pre-apply numeric sample cannot acknowledge cancellation: the executor
  waits for qualified apply observation, sends one restore, and separately waits
  for restored observation. Unqualified/missing observations quarantine rather
  than inferring success from timeout, unchanged cache or setter return.
- Shared-root worker access/lifetime is not qualified by internal getter mutexes.
  All original service RPC calls and new transport calls now share one serialized
  gate, separate from observer queue locks. Threaded production integration
  remains OFF pending parent qualification; original nine controls are retained.

See [adapter implementation, exact ABI and parent-only probe plan](../../../../../backends/directfb-launcher/native-settings-adapter.md)
for implemented factual reads, deliberately disabled workflows, secret boundaries,
qualification facts, host tests and teardown. No target success is asserted.
