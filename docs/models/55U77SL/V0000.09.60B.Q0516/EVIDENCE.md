# 55U77SL V0000.09.60B.Q0516 — evidence ledger

| Claim | Evidence | Source |
| --- | --- | --- |
| Fingerprint: model / SoC / firmware / region | `Hisense_GetModelName`=55U73SEVS_26, `Hisense_GetChipSetName`=MTK9618, `Hisense_GetFirmWareVersion`=V0000.09.60B.Q0516, `Hisense_GetRegion`=EU_B, `Hisense_GetCountryCode`=RUS | live, TV-browser `fingerprint-full` |
| operation-ui app.js identical to 65A85QEVS | md5 `45626039103fb60060618545dba6f0f5` (CHB, 323476 bytes, owner 305:909) | live |
| Fetcher write open | `fetchFile` wrote `sw2.js` + `installer.ipk` (uid 314, "download finished") | live |
| Superwatch 83/82 accepted | uninstall `90:0`, install `91:0` | live |
| postinst uid 0 | installer log `Uid: 0 0 0 0`, `CapEff: 0000003fffffffff` | live |
| Root SSH | `ssh -p 8008 root@…` → `uid=0(root)` | live |
| Boot persistence | `re_sshd` re-armed dropbear ~30 s after each of two cold boots | live |
| Native Home renders | verify frame 1920×1080 + HAL screenshot | live |
| Native Home survives reboot | `app.js` md5 unchanged after cold boot | live |
