# DirectFB static ABI comparison and Fusion attachment investigation

Continuation of the [compile-only ABI probe](24-directfb-abi-probe.md).
The initial graphics safety investigation is still in progress:
no graphics client has been initialized or executed.

## Installed library comparison

Used workstation-only Capstone 5.0.6 and pyelftools 0.32 in an isolated environment
under gitignored `firmware/55a7kau-09.09o/linux-gui-recon/`. No dependencies were
installed on the TV. All disassembly, copied binaries and raw metadata remain
private there.

Although the installed `/mslib` and `/vendor/lib/directfb` DirectFB libraries have
different whole-file sizes and different virtual symbol addresses, their inspected
code and read-only-data sections are **byte-identical**:

| Section | Bytes | SHA-256 (both copies) |
| --- | --- | --- |
| `.text` | 518,256 | `8fe8d6a1bc5e787f05f332b0ff07e31720289b77df2131d4958f46e570035f9b` |
| `.rodata` | 91,172 | `136303c39fa2746f95f4cc3901b123ccc2fb6cc91f550765543514afc19d2674` |

This narrows the apparent variant difference considerably. It does not prove
identical relocations, writable data or dynamic-loader behavior. Do not replace
one installed path with the other.

### Candidate interface offsets

Static PC-relative pointer assignments in the constructors occupy all 18 interface
slots measured by the first probe: three IDirectFB slots, two display-layer slots,
four window slots and nine surface slots. Examples:

| Candidate field | Byte offset |
| --- | --- |
| `IDirectFB.GetDisplayLayer` | 56 |
| `IDirectFBDisplayLayer.CreateWindow` | 132 |
| `IDirectFBWindow.GetSurface` | 40 |
| `IDirectFBWindow.SetOpacity` | 88 |
| `IDirectFBWindow.Destroy` | 36 |
| `IDirectFBSurface.Lock3` | 316 |
| `IDirectFBSurface.Lock4` | 320 |

The constructors preserve the input interface pointer in `r4`, and store the
resolved function pointers at those offsets. **Slot occupancy alone is not proof
of method identity or complete ABI compatibility.** Other argument structures,
calling semantics and implementation behavior still need checking.

There is stronger evidence for `Lock4`: the surface constructor's offset-320
pointer resolves to Thumb function `0x50ce5` in the `/mslib` image. That function
preserves its third argument in `sb`, reads its first word and compares it with
`0x20` at `0x50d88`, branching on mismatch. This matches the public vendor source's
`operation->size != sizeof(Lock4Parameter)` check and the candidate's **32-byte**
structure. The corresponding code exists in the vendor image at its relocated
address. This confirms that particular size contract, not the full interface.

## Installed Fusion library and force-slave

A read-only `/proc` mapping query confirmed that `hisenseUI`, `systemserver` and
`tvmain` use `/vendor/lib/directfb/libfusion-1.4.so.0.2.0`. Copied that 64,748-byte
file to the workstation and verified SHA-256:

```text
845f95e0c3d4e83160ddff39ec08b8b0423fda72cf8c383439d5cfb1171dc6b6
```

The important `force-slave` option belongs to **Fusion configuration**, not just
the DirectFB-specific option table. DirectFB's configuration parser forwards
unrecognized options to Fusion. Therefore, absence from the DirectFB option
branches is not evidence the option is unsupported.

Both source and installed Fusion binary contain the option. Static checks found:

- `fusion_config_set` writes a boolean at configuration offset `0x0f` for the
  force-slave/no-force-slave cases.
- `fusion_enter` tests that byte and follows the slave path when set.
- The slave path opens the existing world with flags `0xc02`
  (`O_RDWR | O_NONBLOCK | O_APPEND` on this ABI), distinct from the normal and
  master paths.
- The source rejects a negative/new world index for a slave, and rejects a
  returned master Fusion ID. Its usage text warns that a slave can **wait for the
  master** if absent. A bounded supervisor is still necessary.

Thus there is a credible existing slave-only mechanism; a custom role-interposing
shim is not currently justified. This does **not** establish that entering the
world and constructing DirectFB interfaces has no other shared-state effects.
The kernel driver's exact wait/failure behavior has not been validated here.

## Configuration precedence matters

The installed DirectFB binary contains `/config/directfbrc` and related per-app
path literals. The pinned source reads settings in this order:

1. Build-time system configuration (`/config/directfbrc` is the installed literal).
2. Optional `$CONFIG_PATH/directfbrc`.
3. `$HOME/.directfbrc`.
4. `/3rd/directfbrc`.
5. System and user per-application configuration.
6. `DFBARGS`.
7. `DIRECTFB_SESSION`.
8. Explicit `--dfb:` arguments.

An eventual controlled probe must check every option result and establish its
final session/role after configuration parsing. Merely supplying a different
configuration directory does not prevent the earlier system file from being read.
The inspected stock process environments had no `DFBARGS`, `CONFIG_PATH` or
`DIRECTFB_SESSION` entries; this does not exclude options set programmatically.

## Why force-slave is necessary but not sufficient

The public source shows `DirectFBCreate` calling core creation and interface
construction before its master-only layer-initialization block. In particular:

- `IDirectFB_Construct` requests the primary layer context with `activate=true`.
- `IDirectFBDisplayLayer_Construct` also requests that context and requests the
  primary region with `create=true`.
- `dfb_layer_get_primary_context` creates the shared primary context if missing.
  It activates it only when **no context is active** and activation was requested;
  it does not unconditionally switch away from an already active context.

Therefore, even a slave-only attach is not automatically a read-only operation.
`no-init-layer` is not a blanket protection against lazy context/region creation.
These source paths need checking against the installed implementation and current
layer state before any live initialization is permitted.

The default window-manager source checks opacity and `DWOP_GHOST` in focus
selection paths. However, `wm_add_window` explicitly calls `update_focus` and
`process_updates` after insertion. Avoiding an explicit `RequestFocus` call is
therefore not enough to prove focus remains unchanged. The installed WM module
has not yet been statically compared with that source.

The window interface destructor detaches its reaction and unreferences the core
window; the source describes destruction as eventual. Explicit `Destroy` calls
`CoreWindow_Destroy`, while WM removal withdraws focus/grabs and expects zero
opacity. These are reasons to test ordered cleanup and eventual disappearance,
not assume `Release` or killing a timed-out process immediately restores all
shared state.

## Read-only world metadata and limitations

`/proc/fusion/0` exists and provides `fusionees`, `refs`, `shmpools` and other
metadata files. Bounded reads found Fusion/DirectFB shared pools and layer-context
and region reference pools. This establishes an existing world, not safe window
ownership or the currently active context.

The inspected `fusionees` rows reported zero IDs and null names. Do not use those
rows to identify a master, and do not equate a shared-pool creator PID with current
display ownership. No definitive master identity was obtained in this pass.

## Next gate

1. Verify installed context/region attachment behavior and determine the active
   layer/context without creating one; do not use an unaudited `dfbdump` to do it.
2. Compare the installed default WM behavior for invisible window insertion,
   focus, removal and last-reference cleanup.
3. Establish bounded slave attachment and normal/crash cleanup expectations before
   a live trial. Do not rely on `timeout` alone to restore shared display state.
4. Only then build/run a small owned-window client. Further rendering experiments remain
   behind that gate.

The only TV operations were metadata/file reads and the Fusion library copy.
No graphics device open, ioctl, library initialization, input consumption,
service stop, startup edit or reboot was performed. Home's SHA-256 still matched
the recorded deployment at the read-only collection. The proc reads do not
constitute visual UI or recovery acceptance.
