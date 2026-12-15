"""Exercise the Windows HTTP stack against a synthetic loopback Plex fixture."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit

ROOT = Path(__file__).resolve().parents[1]


class Fixture(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def handle(self):
        try:
            super().handle()
        except (ConnectionAbortedError, ConnectionResetError, BrokenPipeError):
            # The oversized-body cases deliberately close before EOF.
            pass

    def reply(self, status, data=b"", **headers):
        self.send_response(status)
        for key, value in headers.items():
            self.send_header(key, value)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        if data:
            self.wfile.write(data)

    def chunks(self, *chunks):
        self.send_response(200)
        self.send_header("Transfer-Encoding", "chunked")
        self.end_headers()
        for data in chunks:
            self.wfile.write(b"%x\r\n" % len(data) + data + b"\r\n")
        self.wfile.write(b"0\r\n\r\n")

    def do_GET(self):
        url = urlsplit(self.path)
        path, args = url.path, parse_qs(url.query)
        self.server.calls.append((self.command, path))
        if path == "/empty":
            return self.reply(200)
        if self.headers.get("X-Plex-Token") != "synthetic-only" or "synthetic-only" in self.path:
            return self.reply(403)
        if path == "/redirect":
            return self.reply(302, Location="/unexpected")
        if path == "/denied":
            return self.reply(401)
        if path == "/short":
            self.send_response(200)
            self.send_header("Content-Length", "16")
            self.send_header("Connection", "close")
            self.end_headers()
            self.wfile.write(b"short")
            self.close_connection = True
            return
        if path == "/chunked":
            return self.chunks(b"a\x00b", b"c", b"de")
        if path == "/bytes":
            return self.reply(200, bytes(range(256)) * 512)
        if path in ("/range", "/bad-start", "/bad-total", "/bad-length"):
            start = 1 << 33
            if self.headers.get("Range") != f"bytes={start}-":
                return self.reply(416)
            total = start + (8 if path == "/bad-total" else 4)
            first = start - 1 if path == "/bad-start" else start
            data = b"ta" if path == "/bad-length" else b"tail"
            return self.reply(206, data, **{"Content-Range": f"bytes {first}-{start+3}/{total}"})
        if path == "/library/sections" and self.headers.get("Accept") == "application/json":
            return self.reply(200, b'{"MediaContainer":{"Directory":['
                                   b'{"key":"1","type":"movie"},{"key":"2","type":"artist"},'
                                   b'{"key":"3","type":"show"}]}}')
        if path == "/video/:/transcode/universal/stop" and args.get("session") == [self.server.session]:
            self.server.stopped += 1
            return self.reply(200)
        if path.startswith("/video/:/transcode/universal/"):
            session = self.headers.get("X-Plex-Session-Identifier")
            if not session or args.get("session") != [session] or args.get("offset") != ["31"]:
                return self.reply(400)
            if "path=%2Flibrary%2Fmetadata%2F123&" not in url.query:
                return self.reply(400)
            resolution, bitrate = [("640x360", "1500"), ("1280x720", "4000")][self.server.stopped]
            if (args.get("videoResolution") != [resolution] or args.get("videoBitrate") != [bitrate]
                    or args.get("maxVideoBitrate") != [bitrate]):
                return self.reply(400)
            if path.endswith("/decision"):
                self.server.session = session
                return self.reply(200, b'{"MediaContainer":{"transcodeDecisionCode":1001}}')
            if path.endswith("/start.mkv") and session == self.server.session:
                return self.chunks(b"data")
        if path == "/:/timeline":
            if args.get("state") == ["playing"] and args.get("time") == ["31000"]:
                return self.reply(405 if self.command == "POST" else 200)
            if args.get("state") == ["stopped"] and args.get("time") == ["60000"]:
                return self.reply(204)
        return self.reply(404)

    do_POST = do_GET


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--cc", default="x86_64-w64-mingw32-clang.exe")
    args = parser.parse_args()
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as work:
        exe = Path(work) / "net-test.exe"
        subprocess.run([args.cc, "-std=gnu11", "-O2", "-I.", "tests/net_test.c", "net.c",
                        "plex_video.c", "plex_timeline.c", "-o", exe, "-lwinhttp"], cwd=ROOT, check=True)
        with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
            server.calls = []
            server.session = None
            server.stopped = 0
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                subprocess.run([exe, f"http://127.0.0.1:{server.server_port}"], timeout=30, check=True)
            finally:
                server.shutdown()
            assert ("GET", "/unexpected") not in server.calls
            assert server.stopped == 2
            assert server.calls[-3:] == [("POST", "/:/timeline"), ("GET", "/:/timeline"),
                                         ("POST", "/:/timeline")]


if __name__ == "__main__":
    main()
