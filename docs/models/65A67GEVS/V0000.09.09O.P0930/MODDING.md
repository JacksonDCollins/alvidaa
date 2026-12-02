# 65A67GEVS / V0000.09.09O.P0930 — modding notes

Launcher and debloat notes for this model + firmware. The command-55 root proof
was non-persistent (see [README](README.md)); **Lane 3 native Home is installed**
(persistent `app.js` swap, stock bundle + JS cache backed up for rollback). No
root boot persistence (`dropbear`/`re_sshd`/hook) was installed.

## Launcher lanes

| Lane | Requirement | Status on this unit |
| --- | --- | --- |
| 1 — external bridge | pairing (`transport_protocol=3290`, modern profile, 2024 app cert) + a reachable server | **not exercised.** MQTT `:36669` is open and SSDP reports `3290`, so the modern pairing profile is the expected one. |
| 2 — on-TV bridge | root + a deployed Go bridge on loopback | **not available** (no persistence installed). |
| 3 — native Home | root + a model-pinned stock bundle hash | **installed and verified.** The live `CHB/apps/launcher/js/app.js` is byte-identical to the `75U7KQ` profile (md5 `8131f9a4…`), so `free-my-tv-09o` was applied with `switch-home-75u7kq.sh install`; renders, Prime Video launches, shelf curation works, survives a full power cycle. Stock `app.js` + JS cache backed up under `/var/local/alvidaa/backup/`. |

**Curating the Home:** the native Home shows the full `getCurrentShowApps` list;
use **Preferences → Manage shelf** (**OK** toggles) to choose the Home row and
**Reorder shelf** to arrange it. The choice persists across reboots.

The file bridge is open (`fileRead`/`fetchFile` as uid 314), so the
external-server install workflow ([ALVIDAA-HOME-INSTALL.md](../../../launcher/ALVIDAA-HOME-INSTALL.md))
is the expected no-root path; a direct browser self-install may be gated
(`503 appconfig`) on U09 builds and was not tested here.

## Debloat

Two independent options:

1. **DNS / router sinkhole (persistent, no root).** Apply the EU variants of
   [`firmware/adguard-blocklist.txt`](../../../../firmware/adguard-blocklist.txt)
   per-client in AdGuard Home / Pi-hole, and block the TV's DoH bootstrap
   (`dns.google`, `8.8.8.8/8.8.4.4:443`) at the router so lookups fall back to
   the LAN resolver. See [`firmware/ADGUARD_APPLY.md`](../../../../firmware/ADGUARD_APPLY.md).
2. **On-demand kernel block (volatile, via command 55).** The pattern used in
   this session: pin 14 EU ad/telemetry domains to `0.0.0.0` in `/tmp/hosts`,
   `iptables -I OUTPUT ... -j REJECT` the non-critical ad/telemetry IPs, and
   REJECT the DoH IPs. Exclude IPs shared with auth/geo/time/img. Everything is
   volatile — a reboot restores stock. This is a stop-gap, not a durable block;
   the resolver layer above is the durable one.

OTA was **not** frozen here. If you want to freeze it, block
`ota-tv.vidaahub.com` and the upgrade CDN at DNS/router (the in-kernel freeze is
root-side and would need persistence).

## Safety

- Verified boot and read-only partitions were never touched; every write was in
  writable space (`/tmp`, `/APPS`, `iptables`).
- The vendor defect (unquoted superwatch command composition, group-616 socket)
  remains after cleanup; an OTA that redeploys `/opt` + `/APPS` would not
  change it.
- Persistent root (dropbear / `re_sshd`) is withheld in this repo per
  [DISCLOSURE.md](../../../DISCLOSURE.md); it is not part of this guide.
