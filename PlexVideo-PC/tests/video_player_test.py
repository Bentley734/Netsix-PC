"""Exercise callback playback via real LibVLC 3, using only synthetic local media."""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import json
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
            pass

    def do_GET(self):
        url = urlsplit(self.path)
        path, args = url.path, parse_qs(url.query)
        if self.headers.get("X-Plex-Token") != "synthetic-only" or "synthetic-only" in self.path:
            return self.send_error(403)
        if path.endswith("/start.mkv"):
            self.server.offsets.append(int(args["offset"][0]))
            self.server.profiles[args["path"][0].split("/")[-1]] = args["videoResolution"][0]
            self.send_response(200)
            self.send_header("Content-Type", "video/x-matroska")
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            payload = self.server.payload
            for i in range(0, len(payload), 11759):
                block = payload[i:i+11759]
                self.wfile.write(b"%x\r\n" % len(block) + block + b"\r\n")
            self.wfile.write(b"0\r\n\r\n")
            return
        if path.startswith("/library/metadata/"):
            key = path.split("/")[-1]
            self.server.metadata.append(key)
            route = f"/library/parts/{key}/123456/file.mp4"
            if key == "6":
                route = f"//127.0.0.1:{self.server.server_port}/unsafe"
            media = {"width": 3840 if key == "5" else 1280, "height": 720,
                     "videoCodec": "h264", "Part": [{"key": route}] * (2 if key == "8" else 1)}
            item = {"ratingKey": key, "type": "movie", "Media": [media]}
            payload = json.dumps({"MediaContainer": {"Metadata": [item]}}).encode()
        elif path.startswith("/library/parts/"):
            key = path.split("/")[3]
            self.server.parts.add(key)
            payload = b"invalid video data" * 100 if key == "7" else self.server.movie
            header = self.headers.get("Range")
            if header:
                start = int(header.removeprefix("bytes=").removesuffix("-"))
                self.server.ranges.add(start)
                self.send_response(206)
                self.send_header("Content-Range", f"bytes {start}-{len(payload)-1}/{len(payload)}")
                payload = payload[start:]
            else:
                self.send_response(200)
            self.send_header("Content-Type", "video/mp4")
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)
            return
        elif path.endswith("/decision"):
            payload = b'{"MediaContainer":{"transcodeDecisionCode":1001}}'
            self.server.opened.add(args["session"][0])
        elif path.endswith("/stop"):
            self.server.stopped.add(args["session"][0])
            payload = b""
        else:
            self.server.unexpected += 1
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Length", str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)


def main():
    args = argparse.ArgumentParser()
    args.add_argument("--cc", default="x86_64-w64-mingw32-clang.exe")
    args.add_argument("--ffmpeg", default="ffmpeg")
    args.add_argument("--size", default="1280x720")
    params = args.parse_args()
    with tempfile.TemporaryDirectory(dir=ROOT) as work:
        exe = Path(work) / "libvlc_test.exe"
        subprocess.run([params.cc, "-std=gnu11", "-O2", "-I.", "-Wall", "-Wextra", "-Werror",
                        "tests/video_player_test.c", "video_player.c", "net.c", "plex_video.c",
                        "-o", exe, "-lwinhttp"], cwd=ROOT, check=True)
        payload = subprocess.check_output([
            params.ffmpeg, "-v", "error", "-f", "lavfi", "-i",
            f"testsrc2=size={params.size}:rate=24:duration=4", "-f", "lavfi", "-i",
            "anullsrc=r=48000:cl=stereo:d=4", "-c:v", "libx264", "-preset", "ultrafast",
            "-c:a", "aac", "-f", "matroska", "-live", "1", "pipe:1"])
        mp4 = Path(work) / "direct.mp4"
        subprocess.run([params.ffmpeg, "-v", "error", "-i", "pipe:0", "-c", "copy", mp4],
                       input=payload, check=True)
        with ThreadingHTTPServer(("127.0.0.1", 0), Fixture) as server:
            server.payload = payload
            server.movie = mp4.read_bytes()
            server.ranges, server.metadata, server.parts = set(), [], set()
            server.profiles, server.unexpected = {}, 0
            server.offsets, server.opened, server.stopped = [], set(), set()
            threading.Thread(target=server.serve_forever, daemon=True).start()
            width, height = [int(x) for x in params.size.split("x")]
            longest = max(864, width, height)
            expected = [str((n * 864 + longest // 2) // longest) for n in (width, height)]
            try:
                subprocess.run([exe, "http://127.0.0.1:%d" % server.server_port, *expected],
                               cwd=work, check=True, timeout=60)
            finally:
                server.shutdown()
            assert server.opened == server.stopped
            assert server.offsets[0] == 0 and 12 in server.offsets and server.offsets[-2:] == [6, 0]
            assert server.metadata == ["4", "5", "6", "7", "8"]
            assert server.parts == {"4", "7"} and not server.unexpected
            assert "4" not in server.profiles
            assert all(server.profiles[k] == "1280x720" for k in ("1", "5", "6", "7", "8", "9"))
            assert server.profiles["10"] == "640x360"
            if len(server.movie) > 1024 * 1024:
                assert server.ranges


if __name__ == "__main__":
    main()
