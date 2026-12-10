# 43E70QEVS V0000.09.60W.Q0612 — modding notes

- **Lane 1 (external server):** Works out of the box via `server/vidaa_server.py` (`/api/open` + `/ws`).
- **App-tile install (`09.60`+):** Direct `+ INSTALL AS APP` fails with `503 appconfig`. On this unit, `/APPS/websdk/Appinfo.json` did not exist initially (`ENOENT` from `install-alvidaa-home.js`), while `/APPS/websdk/` existed (`uid 314`, `mode 775`). Creating `/APPS/websdk/Appinfo.json` via `basic/fetcher` as `uid 314` (`419` bytes) and setting mode `664` made the **Home** tile appear and work after a cold reboot.
- **Root:** Not attempted; shares the `V0000.09.60W.Q0612` (`MTK9603`) firmware string with [43Q60SEVS](../../43Q60SEVS/V0000.09.60W.Q0612/README.md).
