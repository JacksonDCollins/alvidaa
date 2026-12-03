import json
import socket
import tempfile
import threading
import unittest
import urllib.request
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from unittest.mock import patch

from server import vidaa_server


class StatusEndpointTests(unittest.TestCase):
    def setUp(self):
        self.temp_dir = tempfile.TemporaryDirectory()
        root = Path(self.temp_dir.name)
        self.config_path = root / "config.json"
        self.tokens_path = root / "tokens.json"
        self.recon_path = root / "recon-report.json"
        self.host_path = root / ".host"
        self.keys_dir = root / "keys"
        self.keys_dir.mkdir()
        self.launcher_path = self.keys_dir / "launcher.json"

        self.config_path.write_text(json.dumps({
            "serverUrl": "http://127.0.0.1:8765",
            "tv": {"model": "50A51HUV", "firmware": "09.01O.P0813", "soc": "MT9602"},
            "ota": {"blocked": True, "dnsSinkhole": True, "detail": "nameservers: 192.168.0.2"},
            "hook": {"version": "v8", "killSwitch": False, "watchdogAlive": True},
            "watcher": {"enabled": True, "interval": 3, "cooldown": 6,
                        "homeDelay": 5, "paused": False},
        }))

        self.patches = [
            patch.object(vidaa_server, "CONFIG_FILE", str(self.config_path)),
            patch.object(vidaa_server, "TOKENS_FILE", str(self.tokens_path)),
            patch.object(vidaa_server, "RECON_FILE", str(self.recon_path)),
            patch.object(vidaa_server, "HOST_FILE", str(self.host_path)),
            patch.object(vidaa_server, "KEYS", str(self.keys_dir)),
            patch.object(vidaa_server, "LAUNCHER_FILE", str(self.launcher_path)),
            patch.object(vidaa_server, "HOST", ""),
            patch.object(vidaa_server.Handler, "bridge", None),
        ]
        for p in self.patches:
            p.start()
            self.addCleanup(p.stop)

    def tearDown(self):
        self.temp_dir.cleanup()

    def _start_server(self):
        httpd = ThreadingHTTPServer(("127.0.0.1", 0), vidaa_server.Handler)
        thread = threading.Thread(target=httpd.serve_forever, daemon=True)
        thread.start()
        self.addCleanup(lambda: (httpd.shutdown(), httpd.server_close(), thread.join(timeout=2)))
        return f"http://127.0.0.1:{httpd.server_port}"

    def test_status_renders_when_bridge_down_and_never_leaks_secrets(self):
        # Write realistic secrets to tokens.json and cert/key PEM files
        secret_access = "SUPER_SECRET_ACCESS_TOKEN_999"
        secret_refresh = "SUPER_SECRET_REFRESH_TOKEN_888"
        secret_client = "SECRET_CLIENT_ID_777"
        secret_user = "SECRET_USER_666"
        secret_pem = "-----BEGIN PRIVATE KEY-----\nMIIEvQIBADANBgkqhkiG9w0BAQEF\n-----END PRIVATE KEY-----\n"

        self.tokens_path.write_text(json.dumps({
            "accesstoken": secret_access,
            "refreshtoken": secret_refresh,
            "_client_id": secret_client,
            "_username": secret_user,
            "_profile": "2024",
        }))
        (self.keys_dir / "vidaa_cert.pem").write_text("-----BEGIN CERTIFICATE-----\nCERTDATA\n-----END CERTIFICATE-----\n")
        (self.keys_dir / "vidaa_key.pem").write_text(secret_pem)

        # Point bridgeHealthUrl at a closed local port to simulate bridge down
        sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        sock.bind(("127.0.0.1", 0))
        closed_port = sock.getsockname()[1]
        sock.close()

        cfg = json.loads(self.config_path.read_text())
        cfg["bridgeHealthUrl"] = f"http://127.0.0.1:{closed_port}/health"
        self.config_path.write_text(json.dumps(cfg))

        base = self._start_server()
        with urllib.request.urlopen(base + "/api/status", timeout=3) as resp:
            self.assertEqual(resp.status, 200)
            raw = resp.read().decode("utf-8")

        for secret in (secret_access, secret_refresh, secret_client, secret_user, "BEGIN PRIVATE KEY", "MIIEvQIBADAN"):
            self.assertNotIn(secret, raw)

        data = json.loads(raw)
        self.assertTrue(data["ok"])
        self.assertEqual(data["source"], "server")
        self.assertTrue(data["bridge"]["configured"])
        self.assertFalse(data["bridge"]["up"])
        self.assertTrue(data["mqtt"]["paired"])
        self.assertTrue(data["mqtt"]["tokenLoaded"])
        self.assertTrue(data["mqtt"]["certPresent"])
        self.assertFalse(data["mqtt"]["connected"])
        self.assertEqual(data["tv"]["model"], "50A51HUV")
        self.assertEqual(data["hook"]["version"], "v8")
        self.assertTrue(data["ota"]["blocked"])
        self.assertTrue(data["ota"]["dnsSinkhole"])
        self.assertEqual(data["launcher"]["homeDelay"], 5)

    def test_status_aggregates_on_tv_bridge_health(self):
        class MockBridgeHealth(BaseHTTPRequestHandler):
            def log_message(self, fmt, *args):
                pass

            def do_GET(self):
                body = json.dumps({
                    "ok": True,
                    "version": "bridge-test-1.2",
                    "uptimeSec": 321,
                    "mqtt": True,
                    "paired": True,
                    "clients": 2,
                    "dropbear": {"addr": "127.0.0.1:8008", "port": 8008, "listening": True},
                }).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        mock_bridge = ThreadingHTTPServer(("127.0.0.1", 0), MockBridgeHealth)
        t = threading.Thread(target=mock_bridge.serve_forever, daemon=True)
        t.start()
        self.addCleanup(lambda: (mock_bridge.shutdown(), mock_bridge.server_close(), t.join(timeout=2)))

        cfg = json.loads(self.config_path.read_text())
        cfg["bridgeHealthUrl"] = f"http://127.0.0.1:{mock_bridge.server_port}/health"
        self.config_path.write_text(json.dumps(cfg))

        base = self._start_server()
        with urllib.request.urlopen(base + "/api/status", timeout=3) as resp:
            data = json.load(resp)

        self.assertTrue(data["bridge"]["up"])
        self.assertEqual(data["bridge"]["version"], "bridge-test-1.2")
        self.assertEqual(data["bridge"]["uptimeSec"], 321)
        self.assertEqual(data["bridge"]["clients"], 2)
        self.assertTrue(data["mqtt"]["connected"])
        self.assertTrue(data["mqtt"]["paired"])
        self.assertEqual(data["dropbear"]["port"], 8008)
        self.assertTrue(data["dropbear"]["listening"])

    def test_dropbear_direct_tcp_probe_open_and_closed(self):
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        port = listener.getsockname()[1]

        try:
            with patch.object(vidaa_server, "HOST", "127.0.0.1"):
                st_open = vidaa_server.build_status(ssh_port=port, probe_timeout=0.3)
            self.assertEqual(st_open["dropbear"], {"port": port, "listening": True})
            self.assertEqual(st_open["tv"]["ip"], "127.0.0.1")
        finally:
            listener.close()

        with patch.object(vidaa_server, "HOST", "127.0.0.1"):
            st_closed = vidaa_server.build_status(ssh_port=port, probe_timeout=0.3)
        self.assertEqual(st_closed["dropbear"], {"port": port, "listening": False})

    def test_status_html_page_is_served_and_readonly(self):
        base = self._start_server()
        with urllib.request.urlopen(base + "/status.html", timeout=3) as resp:
            self.assertEqual(resp.status, 200)
            html = resp.read().decode("utf-8")

        self.assertIn("/api/status", html)
        self.assertIn("recon.html", html)
        self.assertIn("?debug", html)
        self.assertNotIn("POST", html)


if __name__ == "__main__":
    unittest.main()
