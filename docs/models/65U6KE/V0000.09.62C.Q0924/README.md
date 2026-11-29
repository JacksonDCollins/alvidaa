# 65U6KE / V0000.09.62C.Q0924

@phaltmea reported root access on one EU_A/DEU unit on 2026-11-29.
A root session was available after a cold boot without operator action.
Pairing, launcher self-install, and native Home remain untested on this unit.

| Field | Owner observation |
| --- | --- |
| Model | 65U6KE |
| Firmware | V0000.09.62C.Q0924 |
| VIDAA | U09.62 |
| SoC | MediaTek MTK9618 |
| Runtime | Linux 5.4.302, AArch64 kernel, 32-bit ARM userland |
| Browser | Chromium 111 / WebExplorer 3.0.0 |
| SSDP transport protocol | 3290 |

The firmware shares the privilege-boundary weakness previously reported
on other models with this build. An app-context write reached a package
installation path that ran with elevated privileges. See the
[evidence table](EVIDENCE.md) for the owner's observations.

## What this guide includes and leaves out

| Included | Left out |
| --- | --- |
| Device fingerprint, observed privileges, and cold-boot result | Installer inputs, payloads, and persistence setup |
| Network test results and their limits | Device identifiers and key material |
| Rollback based on the owner's pre-change backup | Vendor binaries |

## Teardown

The owner saved a pristine copy of the vendor autostart configuration before
editing it. Restore that backup, remove the added service and its associated
files, and reboot. Confirm that the added listener and firewall rules are
absent afterwards. Package-manager state may require a separate uninstall.
The owner recorded the backup. A complete teardown run was untested.

For immediate firewall cleanup, detach the OUTPUT jumps for the custom
`ALV_OTA` and `ALV_BLOCK` chains, flush each chain, then delete it.
Remove the boot-time changes before rebooting to keep the rules from returning.

See [runtime notes](MODDING.md) and [network findings](findings/01-sni-ota-freeze.md).
