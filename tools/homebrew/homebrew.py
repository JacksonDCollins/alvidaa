#!/usr/bin/env python3
"""VIDAA Homebrew Channel — hash-verified, reversible app/tile/daemon installer.

Strictly enforces tools/launcher-host/never-touch.json on every target path,
takes once-only pristine backups of Appinfo.json before editing, verifies
SHA-256 digests on every binary/daemon artifact, and leaves a clean teardown
script + receipt for every install.

Default mode is dry-run (`plan` or `install` without `--execute`): zero writes.
"""

from __future__ import annotations

import argparse
import fnmatch
import hashlib
import json
import os
import posixpath
import re
import shlex
import shutil
import subprocess
import sys
from datetime import datetime, timezone
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
CATALOG_PATH = HERE / "catalog.json"
NEVER_TOUCH_PATH = REPO_ROOT / "tools" / "launcher-host" / "never-touch.json"

VALID_CATEGORIES = {"utility", "media", "gaming", "ambilight", "daemon"}
VALID_KINDS = {"tile", "binary", "daemon"}
VALID_EVIDENCE = {"verified", "community-reported", "experimental", "hypothesis", "untested"}
VALID_ARCH = {"any", "armv7", "aarch64"}
ID_RE = re.compile(r"^[a-z0-9][a-z0-9-]{1,47}$")
SHA256_RE = re.compile(r"^[0-9a-f]{64}$")
SAFE_FILENAME_RE = re.compile(r"^[A-Za-z0-9._-]+$")
URL_RE = re.compile(r"^https?://[^\s/$.?#].[^\s]*$")


class SafetyRefusal(RuntimeError):
    """Raised when a path violates never-touch.json or another hard invariant."""


def norm_tv_path(raw_path: str) -> str:
    if not isinstance(raw_path, str) or not raw_path.startswith("/"):
        raise SafetyRefusal(f"TV path must be absolute: {raw_path!r}")
    if "\x00" in raw_path or "\n" in raw_path or "\r" in raw_path:
        raise SafetyRefusal(f"TV path contains control characters: {raw_path!r}")
    return posixpath.normpath(raw_path)


class NeverTouchGuard:
    """Python counterpart to tools/launcher-host/never-touch.cjs."""

    def __init__(self, policy_path: Path = NEVER_TOUCH_PATH):
        data = json.loads(policy_path.read_text(encoding="utf-8"))
        self.rules = data.get("rules", [])
        self._self_test(data.get("selfTest", {}))

    def _matches(self, rule: dict, path: str) -> bool:
        rtype = rule["type"]
        pattern = rule["match"]
        if rtype == "exact":
            return path == pattern
        if rtype == "prefix":
            return path == pattern or path.startswith(pattern.rstrip("/") + "/")
        if rtype == "glob":
            return fnmatch.fnmatch(path, pattern)
        raise SafetyRefusal(f"Unknown never-touch rule type: {rtype!r}")

    def check(self, raw_path: str):
        path = norm_tv_path(raw_path)
        for rule in self.rules:
            if self._matches(rule, path):
                return rule
        return None

    def assert_allowed(self, raw_path: str) -> str:
        path = norm_tv_path(raw_path)
        hit = self.check(path)
        if hit is not None:
            raise SafetyRefusal(
                f"Refusing path {path!r}: matched never-touch rule "
                f"{hit['id']!r} ({hit['reason']})"
            )
        return path

    def _self_test(self, self_test: dict):
        refused = self_test.get("refused", {})
        allowed = self_test.get("allowed", [])
        rule_ids = {r["id"] for r in self.rules}
        for rid, paths in refused.items():
            if rid not in rule_ids:
                raise SafetyRefusal(f"never-touch selfTest references unknown rule {rid!r}")
            for p in paths:
                hit = self.check(p)
                if hit is None or hit["id"] != rid:
                    raise SafetyRefusal(
                        f"never-touch selfTest failed: {p!r} expected {rid!r}, got {hit}"
                    )
        for p in allowed:
            hit = self.check(p)
            if hit is not None:
                raise SafetyRefusal(
                    f"never-touch selfTest failed: allowed path {p!r} matched {hit['id']!r}"
                )


def load_catalog(catalog_path: Path = CATALOG_PATH) -> dict:
    return json.loads(catalog_path.read_text(encoding="utf-8"))


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def validate_catalog(catalog: dict, guard: NeverTouchGuard) -> list[str]:
    errors: list[str] = []
    if catalog.get("schema") != 1:
        errors.append(f"Unsupported catalog schema: {catalog.get('schema')!r}")

    for key in ("default_base_dir", "selinux_base_dir", "appinfo_path"):
        val = catalog.get(key)
        try:
            guard.assert_allowed(val)
        except SafetyRefusal as exc:
            errors.append(f"{key}: {exc}")

    packages = catalog.get("packages")
    if not isinstance(packages, list) or not packages:
        errors.append("packages must be a non-empty list")
        return errors

    seen: set[str] = set()
    for pkg in packages:
        pid = pkg.get("id", "")
        if not isinstance(pid, str) or not ID_RE.match(pid):
            errors.append(f"Invalid package id: {pid!r}")
            continue
        if pid in seen:
            errors.append(f"Duplicate package id: {pid!r}")
        seen.add(pid)

        for field in ("name", "summary", "version", "teardown"):
            if not isinstance(pkg.get(field), str) or not pkg[field].strip():
                errors.append(f"{pid}: missing non-empty {field}")

        if pkg.get("category") not in VALID_CATEGORIES:
            errors.append(f"{pid}: invalid category {pkg.get('category')!r}")
        if pkg.get("kind") not in VALID_KINDS:
            errors.append(f"{pid}: invalid kind {pkg.get('kind')!r}")
        if pkg.get("evidence") not in VALID_EVIDENCE:
            errors.append(f"{pid}: invalid evidence {pkg.get('evidence')!r}")
        if pkg.get("arch") not in VALID_ARCH:
            errors.append(f"{pid}: invalid arch {pkg.get('arch')!r}")

        if pkg.get("kind") == "tile":
            url = pkg.get("default_url", "")
            if not isinstance(url, str) or not URL_RE.match(url):
                errors.append(f"{pid}: invalid default_url {url!r}")
        else:
            bname = pkg.get("binary_name", "")
            if not isinstance(bname, str) or not SAFE_FILENAME_RE.match(bname):
                errors.append(f"{pid}: invalid binary_name {bname!r}")

        for base_key in ("default_base_dir", "selinux_base_dir"):
            base = catalog.get(base_key, "")
            if isinstance(base, str) and base.startswith("/"):
                try:
                    guard.assert_allowed(posixpath.join(base, pid))
                    guard.assert_allowed(posixpath.join(base, "receipts", f"{pid}.json"))
                except SafetyRefusal as exc:
                    errors.append(f"{pid} ({base_key}): {exc}")

    return errors


def find_package(catalog: dict, pkg_id: str) -> dict:
    for pkg in catalog.get("packages", []):
        if pkg.get("id") == pkg_id:
            return pkg
    raise KeyError(f"Unknown homebrew package: {pkg_id!r}")


def resolve_base_dir(catalog: dict, selinux: bool, guard: NeverTouchGuard) -> str:
    base = catalog["selinux_base_dir"] if selinux else catalog["default_base_dir"]
    return guard.assert_allowed(base)


def build_tile_entry(pkg: dict, tile_url: str, icon_url: str) -> dict:
    if not URL_RE.match(tile_url):
        raise ValueError(f"Invalid tile URL: {tile_url!r}")
    if not URL_RE.match(icon_url):
        raise ValueError(f"Invalid icon URL: {icon_url!r}")
    return {
        "Id": pkg["id"],
        "AppName": pkg["name"],
        "Title": pkg["name"],
        "URL": tile_url,
        "StartCommand": tile_url,
        "IconURL": icon_url,
        "Icon_96": icon_url,
        "Image": icon_url,
        "Thumb": icon_url,
        "Type": "Browser",
        "InstallTime": datetime.now(timezone.utc).strftime("%Y-%m-%d"),
        "RunTimes": 0,
        "StoreType": "99",
        "PreInstall": False,
        "ManagedBy": "alvidaa-homebrew",
    }


def derive_icon_url(pkg: dict, tile_url: str) -> str:
    icon_path = pkg.get("icon_path") or "/icon.png"
    if icon_path.startswith(("http://", "https://")):
        return icon_path
    parts = tile_url.split("/", 3)
    origin = f"{parts[0]}//{parts[2]}"
    return origin + (icon_path if icon_path.startswith("/") else "/" + icon_path)


def render_teardown_script(pkg: dict, install_dir: str, receipt_path: str) -> str:
    lines = [
        "#!/bin/sh",
        f"# Reversible teardown for {pkg['id']} (alvidaa homebrew)",
        "set -eu",
    ]
    if pkg["kind"] in ("binary", "daemon"):
        bname = pkg["binary_name"]
        pidfile = posixpath.join(install_dir, f"{bname}.pid")
        lines.append(f'if [ -f {shlex.quote(pidfile)} ]; then')
        lines.append(f'  kill "$(cat {shlex.quote(pidfile)})" 2>/dev/null || true')
        lines.append("fi")
        lines.append(f"rm -rf {shlex.quote(install_dir)}")
    lines.append(f"rm -f {shlex.quote(receipt_path)}")
    return "\n".join(lines) + "\n"


class LocalTarget:
    """Offline/fake-TV filesystem target mapped under a host root directory."""

    def __init__(self, root: Path, guard: NeverTouchGuard):
        self.root = root.resolve()
        self.guard = guard

    def _map(self, tv_path: str) -> Path:
        clean = self.guard.assert_allowed(tv_path)
        rel = clean.lstrip("/")
        mapped = (self.root / rel).resolve()
        if mapped != self.root and self.root not in mapped.parents:
            raise SafetyRefusal(f"Mapped path escaped local root: {tv_path!r}")
        return mapped

    def exists(self, tv_path: str) -> bool:
        return self._map(tv_path).exists()

    def read_text(self, tv_path: str) -> str:
        return self._map(tv_path).read_text(encoding="utf-8")

    def write_text(self, tv_path: str, content: str, mode: int = 0o644):
        dst = self._map(tv_path)
        dst.parent.mkdir(parents=True, exist_ok=True)
        tmp = dst.with_name(f".{dst.name}.tmp.{os.getpid()}")
        tmp.write_text(content, encoding="utf-8")
        os.chmod(tmp, mode)
        tmp.replace(dst)

    def copy_file(self, local_src: Path, tv_dst: str, mode: int = 0o755):
        dst = self._map(tv_dst)
        dst.parent.mkdir(parents=True, exist_ok=True)
        tmp = dst.with_name(f".{dst.name}.tmp.{os.getpid()}")
        shutil.copyfile(local_src, tmp)
        os.chmod(tmp, mode)
        tmp.replace(dst)

    def sha256(self, tv_path: str) -> str:
        return sha256_file(self._map(tv_path))

    def list_dir(self, tv_dir: str) -> list[str]:
        mapped = self._map(tv_dir)
        if not mapped.is_dir():
            return []
        return sorted(p.name for p in mapped.iterdir())

    def remove_file(self, tv_path: str):
        mapped = self._map(tv_path)
        if mapped.exists():
            mapped.unlink()

    def remove_tree(self, tv_dir: str):
        mapped = self._map(tv_dir)
        if mapped.exists():
            shutil.rmtree(mapped)


class SshTarget:
    """Root-SSH target for a live TV (Dropbear PATH-safe, zero shell interpolation)."""

    def __init__(self, host: str, port: int, key: Path, guard: NeverTouchGuard):
        self.host = host
        self.port = port
        self.key = key
        self.guard = guard

    def _ssh_cmd(self, remote_cmd: str) -> list[str]:
        return [
            "ssh",
            "-p",
            str(self.port),
            "-i",
            str(self.key),
            "-o",
            "BatchMode=yes",
            "-o",
            "StrictHostKeyChecking=no",
            "-o",
            "UserKnownHostsFile=/dev/null",
            f"root@{self.host}",
            "PATH=/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin; export PATH; " + remote_cmd,
        ]

    def _run(self, remote_cmd: str, stdin_bytes: bytes | None = None) -> subprocess.CompletedProcess:
        res = subprocess.run(
            self._ssh_cmd(remote_cmd),
            input=stdin_bytes,
            capture_output=True,
            timeout=30,
        )
        return res

    def exists(self, tv_path: str) -> bool:
        p = self.guard.assert_allowed(tv_path)
        res = self._run(f"test -e {shlex.quote(p)}")
        return res.returncode == 0

    def read_text(self, tv_path: str) -> str:
        p = self.guard.assert_allowed(tv_path)
        res = self._run(f"cat {shlex.quote(p)}")
        if res.returncode != 0:
            raise FileNotFoundError(f"Remote read failed for {p}: {res.stderr.decode(errors='replace')}")
        return res.stdout.decode("utf-8")

    def write_text(self, tv_path: str, content: str, mode: int = 0o644):
        p = self.guard.assert_allowed(tv_path)
        parent = posixpath.dirname(p)
        tmp = f"{p}.alvidaa.tmp"
        octal = f"{mode:04o}"
        cmd = (
            f"mkdir -p {shlex.quote(parent)} && "
            f"cat > {shlex.quote(tmp)} && "
            f"chmod {octal} {shlex.quote(tmp)} && "
            f"mv {shlex.quote(tmp)} {shlex.quote(p)}"
        )
        res = self._run(cmd, stdin_bytes=content.encode("utf-8"))
        if res.returncode != 0:
            raise RuntimeError(f"Remote write failed for {p}: {res.stderr.decode(errors='replace')}")

    def copy_file(self, local_src: Path, tv_dst: str, mode: int = 0o755):
        p = self.guard.assert_allowed(tv_dst)
        parent = posixpath.dirname(p)
        tmp = f"{p}.alvidaa.tmp"
        octal = f"{mode:04o}"
        cmd = (
            f"mkdir -p {shlex.quote(parent)} && "
            f"cat > {shlex.quote(tmp)} && "
            f"chmod {octal} {shlex.quote(tmp)} && "
            f"mv {shlex.quote(tmp)} {shlex.quote(p)}"
        )
        res = self._run(cmd, stdin_bytes=local_src.read_bytes())
        if res.returncode != 0:
            raise RuntimeError(f"Remote copy failed for {p}: {res.stderr.decode(errors='replace')}")

    def sha256(self, tv_path: str) -> str:
        p = self.guard.assert_allowed(tv_path)
        # Dropbear/BusyBox TVs often lack sha256sum; stream back and hash host-side.
        res = self._run(f"cat {shlex.quote(p)}")
        if res.returncode != 0:
            raise FileNotFoundError(f"Remote hash read failed for {p}")
        return hashlib.sha256(res.stdout).hexdigest()

    def list_dir(self, tv_dir: str) -> list[str]:
        p = self.guard.assert_allowed(tv_dir)
        res = self._run(f"ls -1 {shlex.quote(p)} 2>/dev/null || true")
        return sorted(line.strip() for line in res.stdout.decode("utf-8", errors="replace").splitlines() if line.strip())

    def remove_file(self, tv_path: str):
        p = self.guard.assert_allowed(tv_path)
        self._run(f"rm -f {shlex.quote(p)}")

    def remove_tree(self, tv_dir: str):
        p = self.guard.assert_allowed(tv_dir)
        if p in ("/", "/APPS", "/var", "/var/local"):
            raise SafetyRefusal(f"Refusing broad recursive delete of {p!r}")
        self._run(f"rm -rf {shlex.quote(p)}")


def make_plan(
    catalog: dict,
    pkg: dict,
    guard: NeverTouchGuard,
    selinux: bool = False,
    url: str | None = None,
    artifact: Path | None = None,
    expected_sha256: str | None = None,
) -> dict:
    base_dir = resolve_base_dir(catalog, selinux, guard)
    receipt_path = guard.assert_allowed(posixpath.join(base_dir, "receipts", f"{pkg['id']}.json"))
    plan = {
        "id": pkg["id"],
        "name": pkg["name"],
        "kind": pkg["kind"],
        "evidence": pkg["evidence"],
        "arch": pkg["arch"],
        "version": pkg["version"],
        "base_dir": base_dir,
        "receipt_path": receipt_path,
        "never_touch_checked": True,
        "teardown": pkg["teardown"],
    }

    if pkg["kind"] == "tile":
        appinfo = guard.assert_allowed(catalog["appinfo_path"])
        backup = guard.assert_allowed(appinfo + ".alvidaa-homebrew.pristine.bak")
        tile_url = url or pkg["default_url"]
        if not URL_RE.match(tile_url):
            raise ValueError(f"Invalid tile URL: {tile_url!r}")
        icon_url = derive_icon_url(pkg, tile_url)
        plan.update(
            {
                "appinfo_path": appinfo,
                "backup_path": backup,
                "tile_url": tile_url,
                "icon_url": icon_url,
            }
        )
    else:
        install_dir = guard.assert_allowed(posixpath.join(base_dir, pkg["id"]))
        binary_dst = guard.assert_allowed(posixpath.join(install_dir, pkg["binary_name"]))
        teardown_script = guard.assert_allowed(posixpath.join(install_dir, "teardown.sh"))
        plan.update(
            {
                "install_dir": install_dir,
                "binary_path": binary_dst,
                "teardown_script": teardown_script,
                "artifact": str(artifact) if artifact else None,
                "expected_sha256": expected_sha256.lower() if expected_sha256 else None,
            }
        )
    return plan


def install_package(
    target,
    catalog: dict,
    pkg: dict,
    guard: NeverTouchGuard,
    selinux: bool = False,
    url: str | None = None,
    artifact: Path | None = None,
    expected_sha256: str | None = None,
) -> dict:
    plan = make_plan(
        catalog,
        pkg,
        guard,
        selinux=selinux,
        url=url,
        artifact=artifact,
        expected_sha256=expected_sha256,
    )

    now = datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")

    if pkg["kind"] == "tile":
        appinfo_path = plan["appinfo_path"]
        backup_path = plan["backup_path"]
        if target.exists(appinfo_path):
            original_raw = target.read_text(appinfo_path)
            registry = json.loads(original_raw)
        else:
            original_raw = json.dumps({"AppInfo": []})
            registry = {"AppInfo": []}

        if not isinstance(registry, dict) or not isinstance(registry.get("AppInfo"), list):
            raise RuntimeError(f"{appinfo_path} does not contain an AppInfo array")

        # Once-only pristine backup — never overwritten.
        if not target.exists(backup_path):
            target.write_text(backup_path, original_raw, mode=0o600)

        entry = build_tile_entry(pkg, plan["tile_url"], plan["icon_url"])
        kept = [a for a in registry["AppInfo"] if not (isinstance(a, dict) and a.get("Id") == pkg["id"])]
        updated = dict(registry)
        updated["AppInfo"] = kept + [entry]
        target.write_text(appinfo_path, json.dumps(updated, indent=2) + "\n", mode=0o644)

        # Verify readback preserves every other entry.
        readback = json.loads(target.read_text(appinfo_path))
        matched = [a for a in readback.get("AppInfo", []) if isinstance(a, dict) and a.get("Id") == pkg["id"]]
        others = [a for a in readback.get("AppInfo", []) if not (isinstance(a, dict) and a.get("Id") == pkg["id"])]
        if len(matched) != 1 or others != kept:
            target.write_text(appinfo_path, original_raw, mode=0o644)
            raise RuntimeError("Appinfo.json readback mismatch; restored previous contents")

        receipt = {
            "schema": 1,
            "id": pkg["id"],
            "name": pkg["name"],
            "kind": "tile",
            "version": pkg["version"],
            "installed_at": now,
            "appinfo_path": appinfo_path,
            "backup_path": backup_path,
            "tile_url": plan["tile_url"],
            "icon_url": plan["icon_url"],
        }
        target.write_text(plan["receipt_path"], json.dumps(receipt, indent=2) + "\n", mode=0o644)
        return {"ok": True, "installed": pkg["id"], "receipt": receipt}

    # Binary / daemon install requires explicit local artifact + SHA-256 verification.
    if artifact is None or not artifact.is_file():
        raise ValueError(
            f"Package {pkg['id']!r} ({pkg['kind']}) requires --artifact <path-to-built-binary>"
        )
    if not expected_sha256 or not SHA256_RE.match(expected_sha256.lower()):
        raise ValueError(
            f"Package {pkg['id']!r} requires --sha256 <64-hex-digest> to pin the artifact before upload"
        )
    actual_sha256 = sha256_file(artifact)
    if actual_sha256 != expected_sha256.lower():
        raise SafetyRefusal(
            f"SHA-256 mismatch for {artifact}: expected {expected_sha256.lower()}, got {actual_sha256}"
        )

    target.copy_file(artifact, plan["binary_path"], mode=0o755)
    remote_sha = target.sha256(plan["binary_path"])
    if remote_sha != actual_sha256:
        target.remove_tree(plan["install_dir"])
        raise RuntimeError(
            f"Post-copy SHA-256 mismatch on target: expected {actual_sha256}, got {remote_sha}"
        )

    teardown_body = render_teardown_script(pkg, plan["install_dir"], plan["receipt_path"])
    target.write_text(plan["teardown_script"], teardown_body, mode=0o755)

    receipt = {
        "schema": 1,
        "id": pkg["id"],
        "name": pkg["name"],
        "kind": pkg["kind"],
        "arch": pkg["arch"],
        "version": pkg["version"],
        "installed_at": now,
        "install_dir": plan["install_dir"],
        "binary_path": plan["binary_path"],
        "sha256": actual_sha256,
        "teardown_script": plan["teardown_script"],
    }
    target.write_text(plan["receipt_path"], json.dumps(receipt, indent=2) + "\n", mode=0o644)
    return {"ok": True, "installed": pkg["id"], "receipt": receipt}


def uninstall_package(
    target,
    catalog: dict,
    pkg_id: str,
    guard: NeverTouchGuard,
    selinux: bool = False,
) -> dict:
    base_dir = resolve_base_dir(catalog, selinux, guard)
    receipt_path = guard.assert_allowed(posixpath.join(base_dir, "receipts", f"{pkg_id}.json"))
    if not target.exists(receipt_path):
        return {"ok": False, "error": f"{pkg_id!r} is not installed (no receipt at {receipt_path})"}

    receipt = json.loads(target.read_text(receipt_path))
    if receipt.get("kind") == "tile":
        appinfo_path = guard.assert_allowed(receipt["appinfo_path"])
        if target.exists(appinfo_path):
            original_raw = target.read_text(appinfo_path)
            registry = json.loads(original_raw)
            kept = [a for a in registry.get("AppInfo", []) if not (isinstance(a, dict) and a.get("Id") == pkg_id)]
            updated = dict(registry)
            updated["AppInfo"] = kept
            target.write_text(appinfo_path, json.dumps(updated, indent=2) + "\n", mode=0o644)
            readback = json.loads(target.read_text(appinfo_path))
            still_there = [a for a in readback.get("AppInfo", []) if isinstance(a, dict) and a.get("Id") == pkg_id]
            if still_there:
                raise RuntimeError(f"Tile {pkg_id!r} still present after uninstall")
    else:
        install_dir = guard.assert_allowed(receipt["install_dir"])
        target.remove_tree(install_dir)

    target.remove_file(receipt_path)
    return {"ok": True, "uninstalled": pkg_id}


def check_status(target, catalog: dict, guard: NeverTouchGuard, selinux: bool = False) -> dict:
    base_dir = resolve_base_dir(catalog, selinux, guard)
    receipts_dir = guard.assert_allowed(posixpath.join(base_dir, "receipts"))
    installed = []

    appinfo_entries = None
    appinfo_path = guard.assert_allowed(catalog["appinfo_path"])
    if target.exists(appinfo_path):
        try:
            data = json.loads(target.read_text(appinfo_path))
            appinfo_entries = {
                a.get("Id"): a for a in data.get("AppInfo", []) if isinstance(a, dict) and a.get("Id")
            }
        except (ValueError, OSError):
            appinfo_entries = None

    for name in target.list_dir(receipts_dir):
        if not name.endswith(".json"):
            continue
        rpath = posixpath.join(receipts_dir, name)
        receipt = json.loads(target.read_text(rpath))
        drift = []
        if receipt.get("kind") == "tile":
            entry = (appinfo_entries or {}).get(receipt["id"])
            if entry is None:
                drift.append("missing from Appinfo.json")
            elif entry.get("URL") != receipt.get("tile_url"):
                drift.append("tile URL changed in Appinfo.json")
        else:
            bpath = receipt.get("binary_path", "")
            if not bpath or not target.exists(bpath):
                drift.append("binary missing")
            elif target.sha256(bpath) != receipt.get("sha256"):
                drift.append("binary sha256 mismatch")
        installed.append(
            {
                "id": receipt["id"],
                "name": receipt.get("name", receipt["id"]),
                "kind": receipt.get("kind"),
                "version": receipt.get("version"),
                "installed_at": receipt.get("installed_at"),
                "intact": len(drift) == 0,
                "drift": drift,
            }
        )

    return {
        "ok": True,
        "base_dir": base_dir,
        "installed": installed,
    }


def make_target(args, guard: NeverTouchGuard):
    if args.local_root:
        return LocalTarget(Path(args.local_root), guard)
    if not args.host or not args.key:
        raise ValueError("Provide either --local-root <dir> (offline) or --host <ip> --key <key> (TV SSH)")
    return SshTarget(args.host, args.port, Path(args.key), guard)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="VIDAA Homebrew Channel CLI")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_list = sub.add_parser("list", help="List packages in the Homebrew catalog")
    p_list.add_argument("--category", choices=sorted(VALID_CATEGORIES))
    p_list.add_argument("--kind", choices=sorted(VALID_KINDS))
    p_list.add_argument("--json", action="store_true")

    p_info = sub.add_parser("info", help="Show full details for one package")
    p_info.add_argument("id")
    p_info.add_argument("--json", action="store_true")

    sub.add_parser("validate", help="Validate catalog.json and never-touch.json compliance")

    p_plan = sub.add_parser("plan", help="Dry-run install plan (zero writes)")
    p_plan.add_argument("id")
    p_plan.add_argument("--url")
    p_plan.add_argument("--artifact")
    p_plan.add_argument("--sha256")
    p_plan.add_argument("--selinux", action="store_true")
    p_plan.add_argument("--json", action="store_true")

    p_inst = sub.add_parser("install", help="Install a Homebrew tile, binary, or daemon")
    p_inst.add_argument("id")
    p_inst.add_argument("--url")
    p_inst.add_argument("--artifact")
    p_inst.add_argument("--sha256")
    p_inst.add_argument("--selinux", action="store_true")
    p_inst.add_argument("--execute", action="store_true", help="Actually write changes (default is dry-run)")
    p_inst.add_argument("--local-root", help="Stage into a local directory instead of SSH")
    p_inst.add_argument("--host", help="TV IP address for root SSH")
    p_inst.add_argument("--port", type=int, default=2222)
    p_inst.add_argument("--key", help="SSH private key path")

    p_stat = sub.add_parser("status", help="Inspect installed Homebrew packages and drift")
    p_stat.add_argument("--selinux", action="store_true")
    p_stat.add_argument("--local-root")
    p_stat.add_argument("--host")
    p_stat.add_argument("--port", type=int, default=2222)
    p_stat.add_argument("--key")
    p_stat.add_argument("--json", action="store_true")

    p_un = sub.add_parser("uninstall", help="Reversibly remove an installed Homebrew package")
    p_un.add_argument("id")
    p_un.add_argument("--selinux", action="store_true")
    p_un.add_argument("--execute", action="store_true")
    p_un.add_argument("--local-root")
    p_un.add_argument("--host")
    p_un.add_argument("--port", type=int, default=2222)
    p_un.add_argument("--key")

    args = parser.parse_args(argv)
    guard = NeverTouchGuard()
    catalog = load_catalog()

    if args.cmd == "validate":
        errors = validate_catalog(catalog, guard)
        if errors:
            for err in errors:
                print(f"FAIL {err}", file=sys.stderr)
            return 1
        print(f"OK — {len(catalog['packages'])} packages validated against schema and never-touch.json")
        return 0

    if args.cmd == "list":
        pkgs = catalog["packages"]
        if args.category:
            pkgs = [p for p in pkgs if p["category"] == args.category]
        if args.kind:
            pkgs = [p for p in pkgs if p["kind"] == args.kind]
        if args.json:
            print(json.dumps(pkgs, indent=2))
        else:
            for p in pkgs:
                print(f"{p['id']:20s}  {p['kind']:6s}  {p['category']:9s}  [{p['evidence']}]  {p['name']}")
        return 0

    if args.cmd == "info":
        pkg = find_package(catalog, args.id)
        if args.json:
            print(json.dumps(pkg, indent=2))
        else:
            print(f"{pkg['name']} ({pkg['id']} v{pkg['version']})")
            print(f"  kind: {pkg['kind']}  category: {pkg['category']}  arch: {pkg['arch']}  evidence: {pkg['evidence']}")
            print(f"  summary: {pkg['summary']}")
            print(f"  limitations: {pkg.get('limitations', 'none')}")
            print(f"  teardown: {pkg['teardown']}")
        return 0

    if args.cmd == "plan":
        pkg = find_package(catalog, args.id)
        plan = make_plan(
            catalog,
            pkg,
            guard,
            selinux=args.selinux,
            url=args.url,
            artifact=Path(args.artifact) if args.artifact else None,
            expected_sha256=args.sha256,
        )
        print(json.dumps(plan, indent=2))
        return 0

    if args.cmd == "install":
        pkg = find_package(catalog, args.id)
        artifact = Path(args.artifact) if args.artifact else None
        if not args.execute:
            plan = make_plan(
                catalog,
                pkg,
                guard,
                selinux=args.selinux,
                url=args.url,
                artifact=artifact,
                expected_sha256=args.sha256,
            )
            print(json.dumps({"dry_run": True, "plan": plan}, indent=2))
            return 0
        target = make_target(args, guard)
        res = install_package(
            target,
            catalog,
            pkg,
            guard,
            selinux=args.selinux,
            url=args.url,
            artifact=artifact,
            expected_sha256=args.sha256,
        )
        print(json.dumps(res, indent=2))
        return 0

    if args.cmd == "status":
        target = make_target(args, guard)
        res = check_status(target, catalog, guard, selinux=args.selinux)
        print(json.dumps(res, indent=2))
        return 0

    if args.cmd == "uninstall":
        if not args.execute:
            print(json.dumps({"dry_run": True, "action": "uninstall", "id": args.id}, indent=2))
            return 0
        target = make_target(args, guard)
        res = uninstall_package(target, catalog, args.id, guard, selinux=args.selinux)
        print(json.dumps(res, indent=2))
        return 0 if res.get("ok") else 1

    return 2


if __name__ == "__main__":
    raise SystemExit(main())
