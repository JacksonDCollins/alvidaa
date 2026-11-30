# Native application manager and launcher keepalive: live read-only inspection

## Scope

After the owner reported a TV restart, SSH at the existing address authenticated
with the pinned host key. This investigation read process mappings, sockets,
configuration, mount information and native binaries. It did not stop services,
invoke app-control RPC, change mounts/configuration, enable debugging or alter
boot behaviour. Native binaries were copied to private host storage for static
symbol/string inspection, not executed on the host or redistributed.

This advances the [GUI-independent investigation](70-directfb-without-hisenseui.md).
It does not demonstrate a working replacement with `hisenseUI` absent.

## Two different application-management layers

The fresh snapshot has separate processes for `systemserver`, `tvmain`,
`hisenseUI` and `/basic/app_man`. Recorded PIDs are evidence only, not permission
to signal those processes later.

- `/basic/app_man` runs with `-c /basic/am_config -input_fifo`. Its configuration
  declares `support_type=ddi`, `input_event_source=inject` and `top_layer_id=1`.
  It maps the vendor DirectFB default window manager. Its strings describe the
  lower-level graphics/application manager and an `apm_bond` integration.
- `/usr/local/bin/systemserver` exports the higher-level
  `hs::appmanager::ApplicationManager`, `ApplicationProxy`, `AppConfigManager`,
  focus and lifecycle classes. Its strings contain the APM service source paths
  and the launcher configuration path described below.
- `/usr/local/bin/apmbond` also exists. It was not executed. Do not confuse the
  lower-level `/basic/app_man` with the APM service inside `systemserver`, or
  restart either as a shortcut to changing the Home UI.

## Actual launcher configuration and storage protection

The live file is:

```text
/usr/local/etc/apm/application-config-eu-au.ini
```

Its launcher section contains:

```ini
[launcher]
uiname = launcher
path = /opt/hisenseUI/startgui.sh
receive_focus = true
key_priority = 25000
vendor_name = hisenseUI
process_name = hisenseUI
start_type = 0
isKeepAlive = true
app_type = virtualapp
restore_time_when_crash = 10
```

The live mount table identifies `/usr/local` as `/dev/dm-5`, ext4, **read-only**.
`/opt` is also read-only, and the root filesystem is read-only squashfs. Direct
editing/remounting of these firmware partitions is not the proposed solution.

`systemserver` exports configuration parsing and application lifecycle methods,
and contains strings for `isKeepAlive`, `restore_time_when_crash` and adding an
application to a keepalive list. There is also a GUI-specific crash message
about forcing `DC_ON` next time. These establish policy machinery, not the exact
restart timing, special-case semantics or a supported live-reload operation.
The inspected client exports do not identify a configuration reload method;
absence of a named export is not proof that no alternative exists.

A writable replacement configuration or RAM-backed bind overlay is only a
**candidate mechanism**. It has not been tested, and changing what a file path
resolves to does not prove a running manager rereads it. Do not restart the
system-wide application manager just to test this assumption.

## Native client library: concrete GUI-independent boundary

The GUI maps `/usr/local/lib/libapp-manager-client.so`; native system services
also map application-manager RPC libraries. The client exports real methods:

- `AppManagerClient::getInstance()`
- `registerApp(name, boost::shared_ptr<AppInterface>&)` and `registerAppWithProxy`
- `unRegisterApp(name)`
- `startApp(name, parameters)` and `stopApp(name, parameters)`
- `suspendApp(name, parameters)` and `resumeApp(name, parameters)`
- `requestFocus(name)` and `releaseFocus(name)`
- `getAppStatus(...)`
- `keyboardEventProc(DFBInputEvent*)`, `sendDfbKey(...)` and `keyEventResp(...)`

It also exports callbacks for native app key events, focus gain/loss,
running/resume/suspend/destroy, resource readiness/release and standby transitions.
The proxy/stub libraries contain corresponding RPC message descriptions.
This is a concrete native registration/lifecycle/input interface outside the
JavaScript SDK, not just a possible socket guessed from its name.

However, these are C++ APIs involving `std::__cxx11::string`, Boost shared pointers,
an application callback interface and the native frame/RPC framework. Symbol
names do not establish the full interface layout, initialization order, required
registration identity, transport setup, resource ownership or request semantics.
No ABI was guessed and no native singleton, registration or lifecycle call was
invoked during this inspection.

`libmodel-rpc-client.so` separately exposes model action-invocation machinery,
consistent with the previously traced `kilby.sl2.action.source.switch` boundary.
Which layer should own launch admission/resource switching still needs tracing;
calling a low-level start method is not automatically equivalent to a complete
native launch. Preserve required app validation and restrictions.

## Implication for replacing the GUI

Using the native manager to supervise the replacement is plausible, but the
correct next step is **not** changing only `path` or `process_name`:

1. Recover and validate the minimal client/callback ABI and initialization.
2. Establish a harmless read-only native state query before registration.
3. Determine how a replacement launcher registers, receives keys and acknowledges
   focus/lifecycle events without `hisenseUI`.
4. Establish a reversible configuration/reload or registration override, with
   the original GUI fallback and a bounded recovery plan. Keep firmware
   partitions read-only and retain independent native system services.
5. Only then test keepalive with a prepared supervised replacement. The current
   frontend exits on focus loss and is not ready to become an always-on launcher.

The global DirectFB event buffer identified in finding 70 remains an independent
input candidate. Native APM key callbacks are an additional interface to examine.
Neither has yet been validated during a GUI-absent app session. Volume, power,
standby, graphics-master survival and actual app foreground/background behaviour
remain explicit acceptance checks.

## Private evidence and checks

`firmware/55a7kau-09.09o/directfb-launcher/independence-audit-002/` contains the
read-only inventories, original configuration text, copied native libraries,
symbol/string reports and SHA-256 manifests. Private vendor binaries remain
outside Git. The targeted initial copy was eight files / 7,089,540 bytes;
`systemserver` and two key-map files were copied separately.

A final read-only process check still found the same four recorded service PIDs
and executable paths. This is not a full no-side-effects proof or a substitute
for process-start-time guards in a later mutation. No runtime implementation
change or GUI-absent trial was performed in this investigation.
