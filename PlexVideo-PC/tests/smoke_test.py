"""Offline library-to-player smoke test. Requires a built build/icon.o and LibVLC 3."""
import argparse
from http.server import ThreadingHTTPServer
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import threading
from urllib.parse import parse_qs, urlsplit

sys.dont_write_bytecode = True
from video_player_test import Fixture, ROOT
sys.path.insert(0, str(ROOT))
from build_pc import CORE, FLAGS, LIBS, TOOLS

POSTER = "/library/metadata/42/thumb/1"


class PhoneFixture(Fixture):
    def reply(self, data, content_type):
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if self.headers.get("X-Plex-Token") != "synthetic-only" or "synthetic-only" in self.path:
            self.server.unexpected += 1
            return self.send_error(403)
        url = urlsplit(self.path)
        if url.path == "/library/sections":
            container = {"Directory": [{"type": "movie", "title": "Fixture movies", "key": "1"}]}
        elif url.path == "/library/sections/1/all":
            container = {"size": 1, "totalSize": 1, "offset": 0, "Metadata": [
                {"type": "movie", "title": "Silent patterns", "ratingKey": "42",
                 "duration": 12000, "thumb": POSTER}]}
        elif url.path == POSTER:
            return self.reply(self.server.poster, "image/png")
        elif url.path == "/:/timeline":
            self.server.timeline.append(parse_qs(url.query))
            return self.reply(b"", "text/plain")
        else:
            return super().do_GET()
        self.reply(json.dumps({"MediaContainer": container}).encode(), "application/json")

    do_POST = do_GET


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", default=TOOLS / "x86_64-w64-mingw32-clang.exe")
    parser.add_argument("--ffmpeg", default=shutil.which("ffmpeg") or r"C:\Program Files\ShareX\ffmpeg.exe")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(dir=ROOT / "build") as work:
        app = Path(work) / "PlexVideo"
        app.mkdir()
        exe = app / "smoke.exe"
        sources = [name for name in CORE if name != "app.c"]
        subprocess.run([args.cc, *FLAGS, "tests/smoke_test.c", *sources, "build/icon.o",
                        *LIBS, "-o", exe], cwd=ROOT, check=True)
        with ThreadingHTTPServer(("127.0.0.1", 0), PhoneFixture) as server:
            server.payload = subprocess.check_output([
                args.ffmpeg, "-v", "error", "-f", "lavfi", "-i",
                "testsrc2=size=1280x720:rate=24:duration=12", "-f", "lavfi", "-i",
                "anullsrc=r=48000:cl=stereo:d=12", "-c:v", "libx264", "-preset", "ultrafast",
                "-c:a", "aac", "-f", "matroska", "-live", "1", "pipe:1"])
            server.poster = subprocess.check_output([
                args.ffmpeg, "-v", "error", "-f", "lavfi", "-i", "testsrc2=size=96x144",
                "-frames:v", "1", "-c:v", "png", "-f", "image2pipe", "pipe:1"])
            server.timeline, server.profiles, server.unexpected = [], {}, 0
            server.offsets, server.opened, server.stopped = [], set(), set()
            (app / "plex.txt").write_text(
                f"url=http://127.0.0.1:{server.server_port}\ntoken=synthetic-only\n", encoding="ascii")
            threading.Thread(target=server.serve_forever, daemon=True).start()
            try:
                subprocess.run([exe, str(server.server_port)], cwd=app, timeout=45, check=True)
            finally:
                server.shutdown()
            assert not server.unexpected and server.opened == server.stopped and len(server.opened) == 1
            assert server.offsets == [0] and server.profiles == {"42": "1280x720"}
            assert [t["state"][0] for t in server.timeline][-2:] == ["paused", "stopped"]
            for report in server.timeline:
                assert report["ratingKey"] == ["42"] and report["duration"] == ["12000"]
                assert 5000 <= int(report["time"][0]) < 12000
            assert (app / "resume.txt").is_file()
            print("Verified loopback transcode cleanup, timeline and local resume.")


if __name__ == "__main__":
    main()
