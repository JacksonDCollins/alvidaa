# Evidence for 65U6KE / V0000.09.62C.Q0924

These observations come from one owner-tested unit.

| Observation | Status | Evidence |
| --- | --- | --- |
| Model, firmware, VIDAA version, and SoC | Community reported | Settings, browser firmware and chipset APIs, and model metadata agreed. |
| Transport protocol 3290 and kernel 5.4.302 | Community reported | SSDP descriptor and SERVER header. |
| AArch64 kernel with 32-bit ARM userland | Community reported | Browser reported AArch64. An ARM32 executable ran and an AArch64 executable returned ENOEXEC. |
| MDX advertised the old wired address after switching to Wi-Fi | Community reported | The DLNA descriptor advertised the Wi-Fi address and the owner could reach the TV there. |
| App-context reads and writes crossed expected file boundaries | Community reported | The owner read a file outside the expected directory and confirmed a marker write and readback. |
| Root access | Community reported | The session reported UID 0 and effective capabilities of `0000003fffffffff`. |
| Root access returned after a cold boot | Community reported | After about 60 seconds without mains power, the listener returned without operator action. Uptime was about 97 seconds at the check. |
| Local storage constraints | Community reported | Mount output showed a read-only root filesystem and `noexec` on `/var/local`. |
| IPv4 OTA hostname matching | Community reported | A test packet matched the rule, a control connection passed, and counters later increased without operator traffic. |
| Pairing, launcher self-install, native Home, and IPv6 OTA coverage | Untested | No result for this unit. |
