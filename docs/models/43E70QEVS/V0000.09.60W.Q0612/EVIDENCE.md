# 43E70QEVS V0000.09.60W.Q0612 — evidence ledger

| Claim | Evidence | Source |
| --- | --- | --- |
| Identity & runtime (`43E70QEVS`, `43E7QE`, `V0000.09.60W.Q0612`, `MTK9603`, `U09.60`, `EM_C`/`IND`, API `3.0.1`, panel `3840*2160`, Odin/Chromium 111 `armv7l`) | `Hisense_GetDeviceInfo()`, `Hisense_GetFirmWareVersion()`, `Hisense_GetChipSetName()`, `navigator.userAgent` | `launcher/fingerprint-full.html` -> `/api/recon` (2026-12-09) |
| Phoenix reachability (`http://localhost:9009` `503 sdkVersion 1.5.0`, `wss://localhost:9888` `open`) | Passive HTTP/WS probes | `launcher/fingerprint-full.html` (2026-12-09) |
| MQTT pairing & Lane 1 launcher (`/api/open`, `GET /`, `/ws` `101`, `/icon/*`) | `pair.py` token auth + `vidaa_server.py` logs | Live TV session (2026-12-09) |
| Direct `HiUtils` `fileWrite` blocked | `+ INSTALL AS APP` returned `client request permission check error, please check appconfig` | Live TV session (2026-12-09) |
| `basic/fetcher` write + FaaS exec as `uid 314`; `/APPS/websdk/` state | `readdirSync("/APPS/websdk")` returned `hasgamehub.json` only (`Appinfo.json` absent -> `ENOENT` in `install-alvidaa-home.js`) | `basic/fetcher` read-only `/APPS` check (2026-12-09) |
| `Appinfo.json` Home tile (`09.60`+) | Created `/APPS/websdk/Appinfo.json` (`419` bytes) as `uid 314`, `chmod 664`; **Home** tile appeared and opened Alvidaa after cold reboot | Live TV session (2026-12-09) |
| SSDP / UPnP (`transport_protocol=3290`, `region=6`, `modelName=43E7QE`) | `:18400/MediaServer/rendererdevicedesc.xml` & `:3366/dd.xml` | `tools/ssdp-descriptor.sh` (2026-12-09) |
