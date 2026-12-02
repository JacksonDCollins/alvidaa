---
name: Model compatibility / question
about: Ask about launcher or root compatibility on your Hisense VIDAA TV
title: "Compatibility: <Model> / <SoC> / <Firmware>"
---

## TV details

- **Retail model & region:** (e.g. `55U7KQ`, `EU_A / DEU`)
- **Firmware string:** (exact `Hisense_GetFirmWareVersion()` or TV About screen)
- **SoC / VIDAA OS:** (e.g. `MTK9618`, `VIDAA U09.60`)
- **Goal:** (e.g. Lane 1 external launcher, Lane 2 on-TV bridge, Lane 3 native Home, or read-only recon)

## Read-only fingerprint (recommended, zero writes)

Serve `launcher/` (`python3 -m http.server 8765`), open `http://<pc-ip>:8765/fingerprint-full.html` in the TV browser, and paste the sanitized summary below (redact any real MAC address or device serial):

```text
(paste sanitized fingerprint output here)
```

## What you already tried

<!-- e.g. TCP 36669 reachable, MQTT pairing result, existing model guide you compared against -->
