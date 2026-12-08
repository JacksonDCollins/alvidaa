#!/usr/bin/env python3
"""Shared LAN-only HTTP server for the VIDAA root-dropbear installer.

Serves model-configured HTML pages and the artifacts under ``pub/``, and stores
whatever the TV POSTs back under ``captures/``. No external domains, no TLS,
no auth.

    python3 server.py [port] [--web-dir <dir>]    # default 9000, binds 0.0.0.0
"""
import datetime
import http.server
import itertools
import os
import socketserver
import sys
import urllib.parse

COMMON_WEB = os.path.dirname(os.path.abspath(__file__))

DEFAULT_PAGES = {
    "/": "install.html",
    "/install.html": "install.html",
    "/trigger.html": "trigger.html",
}


def make_handler(web_dir, pages, common_web_dir=None):
    """Build a request handler bound to one model's web/ directory."""
    cap_dir = os.path.join(web_dir, "captures")
    os.makedirs(cap_dir, exist_ok=True)
    seq = itertools.count()

    class Handler(http.server.BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, fmt, *args):
            pass

        def _send(self, code, body, ctype):
            if isinstance(body, str):
                body = body.encode()
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.send_header("Access-Control-Allow-Origin", "*")
            self.end_headers()
            self.wfile.write(body)

        def do_GET(self):
            path = urllib.parse.urlsplit(self.path).path
            if path != "/favicon.ico":
                print("[GET] %s" % path, flush=True)

            if path.startswith("/pub/"):
                name = os.path.basename(path)
                p = os.path.join(web_dir, "pub", name)
                if os.path.isfile(p):
                    with open(p, "rb") as fh:
                        self._send(200, fh.read(), "application/octet-stream")
                else:
                    self._send(404, "not found", "text/plain")
                return

            name = pages.get(path)
            if name:
                for base in (web_dir, common_web_dir):
                    if not base:
                        continue
                    p = os.path.join(base, name)
                    if os.path.isfile(p):
                        with open(p, "rb") as fh:
                            self._send(200, fh.read(), "text/html; charset=utf-8")
                        return
            self._send(404, "not found", "text/plain")

        def do_POST(self):
            path = urllib.parse.urlsplit(self.path).path
            n = int(self.headers.get("Content-Length", 0) or 0)
            body = self.rfile.read(n).decode("utf-8", "replace")
            if path != "/recon":
                self._send(404, "not found", "text/plain")
                return
            ts = datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
            p = os.path.join(cap_dir, "run-%s-%06d.txt" % (ts, next(seq)))
            with open(p, "w") as fh:
                fh.write(body)
            print("[+] captured %d bytes -> %s" % (len(body), p), flush=True)
            self._send(200, "ok", "text/plain")

    return Handler


def serve(web_dir, pages=None, port=9000, common_web_dir=COMMON_WEB):
    """Serve ``web_dir`` on 0.0.0.0:port until interrupted."""
    page_map = DEFAULT_PAGES if pages is None else pages
    handler = make_handler(web_dir, page_map, common_web_dir=common_web_dir)
    cap_dir = os.path.join(web_dir, "captures")
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.ThreadingTCPServer(("0.0.0.0", port), handler) as httpd:
        print("[*] serving on http://0.0.0.0:%d/  (captures -> %s)" % (port, cap_dir), flush=True)
        httpd.serve_forever()


def main(argv=None):
    args = list(sys.argv[1:] if argv is None else argv)
    web_dir = os.getcwd()
    if "--web-dir" in args:
        i = args.index("--web-dir")
        web_dir = os.path.abspath(args[i + 1])
        args = args[:i] + args[i + 2:]
    port = int(args[0]) if args else 9000
    serve(web_dir, DEFAULT_PAGES, port=port)


if __name__ == "__main__":
    main()
