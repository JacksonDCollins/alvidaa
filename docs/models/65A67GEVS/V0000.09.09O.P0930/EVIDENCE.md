# 65A67GEVS / V0000.09.09O.P0930 — evidence ledger

Live-verified 2026-11-28 on the owner's unit. "Verified" = observed on this
device this session; mechanism claims that are shared with the pin's sibling
guides are marked as such. Payloads and unit identifiers are withheld.

| Claim | Evidence | Source |
| --- | --- | --- |
| Model `65A67GEVS_0002`, serial type `65A67GE`, SoC MTK9618 | `Hisense_GetModelName` / `Hisense_GetSerialType` / `Hisense_GetChipSetName` from a LAN page; `/APPS/ModelInfo.ini` (`Name = 65A67GE`) | [README](README.md) |
| Firmware `V0000.09.09O.P0930`, VIDAA `U09.09`, API `3.0.1`, Chromium 111 | `Hisense_GetFirmWareVersion`, `Hisense_GetOSVersion`, `Hisense_GetDeviceInfo`, `Hisense_GetApiVersion`, navigator UA | [README](README.md) |
| Region `EU_A`, country `DEU`, panel `3840*2160` | `Hisense_GetRegion`, `Hisense_GetCountryCode`, `Hisense_GetPanelResolution` | [README](README.md) |
| `transport_protocol=3290`, SSDP `region=0`, `modelName 65A67GE` | `:18400/MediaServer/rendererdevicedesc.xml` `#CAP#` modelDescription; `:3366/dd.xml` stub carries only friendlyName/manufacturer/modelName | [README](README.md) |
| Phoenix bus on `localhost:9009` with empty-identifier bypass | `POST /service/hiutils` `{getOSVersion,getDebugPort,deviceCode}` and `POST /service/system/pkgmgr` `{getInstalledPkgs}` all `ret:true` from a LAN page | [README](README.md) |
| `vowOS.service.syncExecute` present; `HiUtils_createRequest` present; `WebSDK_createFileRequest` absent | `typeof` probes on the page | [README](README.md) |
| File bridge `fileRead` + `../` traversal | read `/hidata/critical/config/critical.ini`, `/APPS/ModelInfo.ini`, `/APPS/websdk/Appinfo.json`, `/APPS/domain/domain_list.json` via mode 6 | [README](README.md) |
| Fetcher write as uid 314 | `basic/fetcher fetchFile` `ret:true "download finished"` into `tv.vidaa.jsservice.basic/CHA/functions/fetch/` | [README](README.md) |
| `serviceList.json` services = `ipchandler`, `tvinfo`, `hiutils`, `fetcher` (autoStart false) | file read of `.../CHA/services/serviceList.json` | [README](README.md) |
| Superwatch socket `root:superwatch` `0660`, gid 616; uid 314 in group 616 | probe `fs.statSync('/var/run/superwatch_socket')` → mode `660 uid 0 gid 616`; `process.getgroups()` includes 616; command 85 replied `901:604` | [README](README.md) |
| Command-55 unquoted injection executes as root | one benign `$(cat /proc/self/status > /tmp/...)` frame; proof file showed `Uid: 0	0	0	0` | [README](README.md) |
| Root proof non-persistent; Lane 3 persistent (reversible) | no dropbear / boot hook / `re_sshd`; staged FaaS module self-deleted; Lane 3 app.js + cache backed up under `/var/local/alvidaa/backup/` | [README](README.md) |
| Stock `operationui` bundle matches the `75U7KQ` profile | `md5sum` `CHB/apps/launcher/js/app.js` = `8131f9a4…`; `UhisApp:909`, `0640`, 293025 B (via on-demand root) | [README](README.md) |
| Lane 3 `free-my-tv-09o` installed | `switch-home-75u7kq.sh install`; new Home renders | [README](README.md) |
| Prime Video launches; shelf curation works | owner test after install | [README](README.md) |
| Survives a full power cycle | owner cold power-cycle; native Home returns | [README](README.md) |
| Volatile debloat applied | one-shot root run: 14 domain pins in `/tmp/hosts`; 11 ad/telemetry IPs + DoH `8.8.8.8/8.8.4.4:443` REJECTed in `OUTPUT`; cleared by reboot | [MODDING](MODDING.md) |
| Pairing (lane 1) | **untested** on this unit | — |
