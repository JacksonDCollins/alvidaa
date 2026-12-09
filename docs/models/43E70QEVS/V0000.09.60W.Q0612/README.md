# 43E70QEVS (retail `43Q6Q`) — V0000.09.60W.Q0612

- **Model:** `43E70QEVS` (retail `43Q6Q`, serial type `43E7QE`)
- **Firmware:** `V0000.09.60W.Q0612`
- **SoC:** MediaTek `MTK9603` (`armv7l`, 4 cores)
- **Region / Country:** `EM_C` / `IND`
- **VIDAA OS:** `U09.60` (API `3.0.1`)
- **Browser:** `Chromium 111.5563.5.1 "Odin"` (`armv7l`, UA `VIDAA/9.0`)
- **Reported by:** `gh:SayanthD`

## Status summary

- **Pairing & Lane 1 launcher:** **verified** (`pair.py` with TV Wi-Fi MAC, `vidaa_server.py` `/api/open`, `/ws`, icons, and backgrounds).
- **Direct browser `fileWrite` (`+ INSTALL AS APP`):** **blocked** (`503 client request permission check error, please check appconfig`).
- **Phoenix / Fetcher surface:** `http://localhost:9009` returns `503` (`sdkVersion: 1.5.0`), `wss://localhost:9888` is open, and `basic/fetcher` (`fetchFile`) + `POST /function/basic/fetch/<name>` executes as `uid 314` (same primitive as [43Q60SEVS / V0000.09.60W.Q0612](../../43Q60SEVS/V0000.09.60W.Q0612/README.md)).
- **Root:** **untested** (not attempted on this unit).
