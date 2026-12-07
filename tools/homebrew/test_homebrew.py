#!/usr/bin/env python3
"""Offline unit tests for the VIDAA Homebrew Channel CLI, catalog, and server APIs."""

import hashlib
import json
import sys
import tempfile
import threading
import unittest
import urllib.request
from http.server import ThreadingHTTPServer
from pathlib import Path
from unittest.mock import patch

REPO_ROOT = Path(__file__).resolve().parents[2]
if str(REPO_ROOT) not in sys.path:
    sys.path.insert(0, str(REPO_ROOT))

from tools.homebrew import homebrew  # noqa: E402


class HomebrewCatalogAndGuardTests(unittest.TestCase):
    def setUp(self):
        self.guard = homebrew.NeverTouchGuard()
        self.catalog = homebrew.load_catalog()

    def test_catalog_validates_cleanly(self):
        errors = homebrew.validate_catalog(self.catalog, self.guard)
        self.assertEqual(errors, [])
        ids = {p["id"] for p in self.catalog["packages"]}
        self.assertTrue(
            {"alvidaa-status", "alvidaa-homebrew", "jellyfin-web", "doom-fb", "moonlight-vidaa", "alvidaa-ambilight"}.issubset(ids)
        )

    def test_never_touch_refuses_forbidden_and_traversal_paths(self):
        forbidden = [
            "/OAD/homebrew",
            "/var/local/alvidaa/../../../OAD/evil",
            "/opt/hisenseUI/homebrew",
            "/var/tvservice/reset_working",
            "/APPS/pkgs/NewUpdatedIPK.txt",
            "/APPS/channelA/hisenseUI/index.html",
            "/dev/mmcblk0p20",
            "relative/path",
        ]
        for path in forbidden:
            with self.assertRaises(homebrew.SafetyRefusal, msg=f"expected refusal for {path}"):
                self.guard.assert_allowed(path)

    def test_cli_validate_and_list(self):
        self.assertEqual(homebrew.main(["validate"]), 0)
        self.assertEqual(homebrew.main(["list", "--category", "ambilight", "--json"]), 0)


class HomebrewLifecycleTests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)
        self.guard = homebrew.NeverTouchGuard()
        self.catalog = homebrew.load_catalog()
        self.target = homebrew.LocalTarget(self.root, self.guard)

        # Seed a realistic stock Appinfo.json with existing apps.
        self.existing_apps = [
            {"Id": "1", "AppName": "Netflix", "URL": "netflix://"},
            {"Id": "3", "AppName": "YouTube", "URL": "youtube://"},
        ]
        self.target.write_text(
            self.catalog["appinfo_path"],
            json.dumps({"AppInfo": self.existing_apps}, indent=2) + "\n",
        )

    def tearDown(self):
        self.tmp.cleanup()

    def test_tile_install_status_drift_and_clean_uninstall(self):
        pkg = homebrew.find_package(self.catalog, "jellyfin-web")
        url = "http://192.168.1.50:8096/"

        res = homebrew.install_package(self.target, self.catalog, pkg, self.guard, url=url)
        self.assertTrue(res["ok"])
        self.assertEqual(res["installed"], "jellyfin-web")

        # Pristine backup preserves stock Appinfo.json byte-for-byte.
        backup_raw = self.target.read_text(res["receipt"]["backup_path"])
        self.assertEqual(json.loads(backup_raw)["AppInfo"], self.existing_apps)

        # Status reports intact.
        st = homebrew.check_status(self.target, self.catalog, self.guard)
        self.assertEqual(len(st["installed"]), 1)
        self.assertTrue(st["installed"][0]["intact"])

        # Re-installing with a new URL updates the tile without overwriting the pristine backup.
        new_url = "http://192.168.1.99:8096/"
        res2 = homebrew.install_package(self.target, self.catalog, pkg, self.guard, url=new_url)
        self.assertTrue(res2["ok"])
        self.assertEqual(json.loads(self.target.read_text(res2["receipt"]["backup_path"]))["AppInfo"], self.existing_apps)

        appinfo = json.loads(self.target.read_text(self.catalog["appinfo_path"]))
        ids = [a["Id"] for a in appinfo["AppInfo"]]
        self.assertEqual(ids, ["1", "3", "jellyfin-web"])
        self.assertEqual(appinfo["AppInfo"][-1]["URL"], new_url)

        # Simulate drift (external modification of URL) and verify status catches it.
        appinfo["AppInfo"][-1]["URL"] = "http://10.0.0.1:8096/"
        self.target.write_text(self.catalog["appinfo_path"], json.dumps(appinfo))
        drifted = homebrew.check_status(self.target, self.catalog, self.guard)
        self.assertFalse(drifted["installed"][0]["intact"])
        self.assertIn("tile URL changed in Appinfo.json", drifted["installed"][0]["drift"])

        # Uninstall removes only jellyfin-web and leaves Netflix + YouTube intact.
        un = homebrew.uninstall_package(self.target, self.catalog, "jellyfin-web", self.guard)
        self.assertTrue(un["ok"])
        after = json.loads(self.target.read_text(self.catalog["appinfo_path"]))
        self.assertEqual(after["AppInfo"], self.existing_apps)
        self.assertEqual(homebrew.check_status(self.target, self.catalog, self.guard)["installed"], [])

    def test_binary_and_daemon_require_matching_sha256_and_support_selinux(self):
        pkg = homebrew.find_package(self.catalog, "alvidaa-ambilight")
        fake_bin = self.root / "build_alvidaa_ambilight"
        payload = b"#!/bin/sh\necho fake-ambilight-daemon\n"
        fake_bin.write_bytes(payload)
        digest = hashlib.sha256(payload).hexdigest()

        # Missing sha256 fails.
        with self.assertRaises(ValueError):
            homebrew.install_package(self.target, self.catalog, pkg, self.guard, artifact=fake_bin)

        # Wrong sha256 is refused.
        with self.assertRaises(homebrew.SafetyRefusal):
            homebrew.install_package(
                self.target,
                self.catalog,
                pkg,
                self.guard,
                artifact=fake_bin,
                expected_sha256="0" * 64,
            )

        # Matching sha256 installs cleanly under /APPS when --selinux is set.
        res = homebrew.install_package(
            self.target,
            self.catalog,
            pkg,
            self.guard,
            selinux=True,
            artifact=fake_bin,
            expected_sha256=digest,
        )
        self.assertTrue(res["ok"])
        self.assertTrue(res["receipt"]["install_dir"].startswith("/APPS/alvidaa/homebrew/"))
        self.assertTrue(self.target.exists(res["receipt"]["teardown_script"]))

        st = homebrew.check_status(self.target, self.catalog, self.guard, selinux=True)
        self.assertEqual(len(st["installed"]), 1)
        self.assertTrue(st["installed"][0]["intact"])

        # Mutate binary on target -> drift check detects hash mismatch.
        self.target.write_text(res["receipt"]["binary_path"], "corrupted")
        st_bad = homebrew.check_status(self.target, self.catalog, self.guard, selinux=True)
        self.assertFalse(st_bad["installed"][0]["intact"])
        self.assertIn("binary sha256 mismatch", st_bad["installed"][0]["drift"])

        # Clean uninstall removes install_dir and receipt.
        un = homebrew.uninstall_package(self.target, self.catalog, "alvidaa-ambilight", self.guard, selinux=True)
        self.assertTrue(un["ok"])
        self.assertFalse(self.target.exists(res["receipt"]["install_dir"]))
        self.assertEqual(homebrew.check_status(self.target, self.catalog, self.guard, selinux=True)["installed"], [])

    def test_dry_run_install_does_not_write(self):
        rc = homebrew.main([
            "install",
            "alvidaa-status",
            "--url",
            "http://127.0.0.1:8765/status.html",
            "--local-root",
            str(self.root),
        ])
        self.assertEqual(rc, 0)
        self.assertEqual(homebrew.check_status(self.target, self.catalog, self.guard)["installed"], [])


class ServerHomebrewEndpointsTests(unittest.TestCase):
    def test_status_and_homebrew_http_endpoints(self):
        try:
            from server import vidaa_server
        except ImportError as exc:
            self.skipTest(f"server dependencies not installed: {exc}")

        with patch.object(vidaa_server, "HOST", ""), patch.object(vidaa_server, "probe_tcp", return_value=False):
            httpd = ThreadingHTTPServer(("127.0.0.1", 0), vidaa_server.Handler)
            thread = threading.Thread(target=httpd.serve_forever, daemon=True)
            thread.start()
            base = f"http://127.0.0.1:{httpd.server_port}"
            try:
                with urllib.request.urlopen(base + "/api/status", timeout=2) as resp:
                    self.assertEqual(resp.status, 200)
                    data = json.load(resp)
                    self.assertTrue(data["ok"])
                    self.assertGreaterEqual(data["homebrew"]["catalogCount"], 6)
                    self.assertIn("ssh", data)
                    self.assertIn("mqtt", data)

                with urllib.request.urlopen(base + "/api/homebrew/catalog", timeout=2) as resp:
                    self.assertEqual(resp.status, 200)
                    cat = json.load(resp)
                    self.assertTrue(cat["ok"])
                    self.assertGreaterEqual(len(cat["catalog"]["packages"]), 6)

                with urllib.request.urlopen(base + "/status.html", timeout=2) as resp:
                    self.assertEqual(resp.status, 200)
                    self.assertIn(b"alvidaa", resp.read())

                with urllib.request.urlopen(base + "/homebrew.html", timeout=2) as resp:
                    self.assertEqual(resp.status, 200)
                    self.assertIn(b"VIDAA Homebrew Channel", resp.read())
            finally:
                httpd.shutdown()
                httpd.server_close()


if __name__ == "__main__":
    unittest.main()
