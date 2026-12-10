#!/usr/bin/env python3
"""LAN-only server for the 100U7Q root-dropbear installer (delegates to tools/common/web/server.py)."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
COMMON_WEB = os.path.abspath(os.path.join(HERE, "..", "..", "common", "web"))
sys.path.insert(0, COMMON_WEB)
import server as common_server  # noqa: E402

PAGES = {
    "/": "install.html",
    "/install.html": "install.html",
    "/install-u909.html": "install-u909.html",
    "/trigger.html": "trigger.html",
    "/trigger-u909.html": "trigger-u909.html",
    "/rearm.html": "rearm.html",
    "/probe.html": "probe.html",
    "/check.html": "check.html",
}

if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9000
    common_server.serve(HERE, PAGES, port=port)
