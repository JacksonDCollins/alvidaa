## Summary

<!-- What does this PR add or fix? -->

## Type of change

- [ ] Tested-model report (`docs/models/<Model>/<FW>/` + `inventory.json` / `exploits.json`)
- [ ] Product / launcher / server / bridge / DirectFB change
- [ ] Docs or tooling fix

## Quick checklist

- [ ] `./scripts/check.sh` passes cleanly locally.
- [ ] No private keys, tokens, real MAC addresses, device serials, or vendor binaries are included.
- [ ] **If this is a model report:** docs + JSON only (no exploit harnesses, `postinst*`, `rshell*`, `make_installer*`, or scratch probes — see [docs/DISCLOSURE.md](https://github.com/carteakey/alvidaa/blob/main/docs/DISCLOSURE.md) and [SECURITY.md](https://github.com/carteakey/alvidaa/blob/main/SECURITY.md)), indexed in `docs/models/README.md`, teardown documented, and tables regenerated via `python3 scripts/gen-inventory.py && python3 scripts/gen-exploits.py` (or scaffolded with `scripts/report.py`).
- [ ] **If this changes code:** relevant unit tests pass, any TV state change has a teardown path, and any claim not yet observed on TV hardware is labelled as unverified.
