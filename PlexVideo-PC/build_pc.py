"""Build Netsix and the shared VODKA phone renderer. No live server access."""
import argparse
from pathlib import Path
import hashlib
import os
import shutil
import subprocess
import sys
from tempfile import TemporaryDirectory
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "build"
DATA = OUT / "mods/PlexVideo"
MUSIC = ROOT.parent / "Plexify-PC"
HOST = MUSIC / "paired"
TOOLS = ROOT.parent / "Digamma/build/toolchain/bin"
FLAGS = ["-std=gnu11", "-O2", "-Wall", "-Wextra", "-Werror", "-I."]
CORE = ["app.c", "view.c", "catalog.c", "history.c", "art.c", "plex_video.c", "resume_store.c",
        "plex_timeline.c", "video_player.c", "net.c"]
LIBS = ["-lgdi32", "-lxinput1_4", "-lwinhttp", "-lole32", "-lwindowscodecs"]
THEMES = ("iphone", "iphone-dark", "liquid-glass", "liquid-glass-dark",
          "golden-hour", "vice-pink", "golden-hour-dark", "vice-pink-dark")
DOCS = ["Install.ps1", "README.md", "NOTICE.txt", "LICENSE", "docs/preview.png",
        "docs/pc-plex-icons.png", "docs/pc-plex-splashes.png",
        "docs/themes.png", "docs/settings.png", "docs/gallery.md", *[f"docs/themes/{name}.png" for name in THEMES]]
FILES = [*DOCS,
         "mods/PlexVideo/Player.dll", "mods/PlexVideo/plex.txt.example", "mods/Plexify/Player.dll",
         "mods/Digamma.dll"]


def run(*args, cwd=ROOT):
    subprocess.run(args, cwd=cwd, check=True)


def ps(script):
    # Windows PowerShell needs its own modules (including Get-FileHash) when
    # the parent build runs in PowerShell 7.
    env = os.environ.copy()
    env.pop("PSMODULEPATH", None)
    subprocess.run(["powershell.exe", "-NoProfile", "-File", ROOT / script],
                   cwd=ROOT, env=env, check=True)


def test(cc, ffmpeg):
    for name, files in [
        ("plex_video", ["plex_video.c"]), ("plex_timeline", ["plex_timeline.c", "plex_video.c"]),
        ("resume_store", ["resume_store.c"]), ("catalog", ["catalog.c", "resume_store.c"]),
        ("navigation", ["resume_store.c"]),
    ]:
        exe = OUT / (name + "_test.exe")
        run(cc, *FLAGS, "tests/" + name + "_test.c", *files, "-o", exe)
        with TemporaryDirectory(dir=OUT) as temp:
            run(exe, Path(temp) / "fixture.txt")
    run(sys.executable, "tests/net_test.py", "--cc", cc)
    run(sys.executable, "tests/video_player_test.py", "--cc", cc, "--ffmpeg", ffmpeg)
    run(sys.executable, "tests/smoke_test.py", "--cc", cc, "--ffmpeg", ffmpeg)
    ps("tests/install_test.ps1")


def package():
    # Ship only built modules, example settings and whitelisted source files.
    name = OUT / "Netsix-PC-v0.1.3-win64.zip"
    sources = set()
    for folder, patterns in [
        (ROOT, ["*.c", "*.h", "*.ps1", "build_pc.py", ".gitignore", "icon.png", "tests/*.c",
                "tests/*.py", "tests/*.ps1", *DOCS]),
        (MUSIC, ["*.c", "*.h", "build_pc.py", "Install.ps1", ".gitignore", ".gitattributes",
                 "tests/*.py", "tests/*.c", "tests/*.ps1", "tests/tone.mp3", "assets/icon.png",
                 "docs/icon.png", "docs/icon-picker.png", "docs/pc-icon-pickers.png", "docs/library.png", "docs/preview.png", "docs/screens.png", "docs/pc-splashes.png",
                 "vendor/dr_mp3.*", "paired/.gitignore", "paired/*.py", "paired/Cargo.*", "paired/LICENSE*",
                 "paired/src/**/*.rs", "paired/assets/intro/*.png", "paired/assets/icons/*.rgba",
                 "paired/artwork/icons/*.png", "paired/artwork/icons.ps1", "paired/artwork/icons/*/*.png",
                 "paired/assets/intro/*/*.png", "paired/assets/icons/*/*.rgba", "paired/assets/headers/spotify/*.bgra",
                 "paired/artwork/render-media.c", "paired/artwork/render-media.ps1",
                 "docs/pc-spotify-icons.png", "docs/pc-spotify-splashes.png", "docs/pc-plex-icons.png", "docs/pc-plex-splashes.png",
                 "docs/pc-digamma-icons.png",
                 "paired/assets/plexvideo.rgba",
                 "paired/artwork/*.png", "paired/artwork/render.c", "paired/artwork/render.ps1",
                 "paired/artwork/prompts.md"]),
    ]:
        for pattern in [*patterns, "LICENSE", "NOTICE.txt", "README.md", "plex.txt.example"]:
            sources.update(folder.glob(pattern))
    with ZipFile(name, "w", ZIP_DEFLATED, compresslevel=7) as z:
        for file in FILES:
            z.write(OUT / file, file)
        for f in sorted(sources):
            z.write(f, Path("source") / f.relative_to(ROOT.parent))
    with ZipFile(name) as z:
        assert not z.testzip()
        assert not any(Path(f).name.lower() in ("plex.txt", "resume.txt", "prefs.bin") for f in z.namelist())
        assert len(z.namelist()) == len(set(z.namelist()))
        for f in FILES:
            assert z.read(f) == (OUT / f).read_bytes()
    print(name, hashlib.sha256(name.read_bytes()).hexdigest())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--toolchain", type=Path, default=TOOLS)
    parser.add_argument("--ffmpeg", default=shutil.which("ffmpeg") or r"C:\Program Files\ShareX\ffmpeg.exe")
    parser.add_argument("--test", action="store_true")
    parser.add_argument("--package", action="store_true")
    args = parser.parse_args()
    tools = args.toolchain.resolve()
    cc = tools / "x86_64-w64-mingw32-clang.exe"
    check = args.test or args.package
    DATA.mkdir(parents=True, exist_ok=True)
    (OUT / "docs/themes").mkdir(parents=True, exist_ok=True)
    (OUT / "mods/Plexify").mkdir(exist_ok=True)
    (ROOT / "docs").mkdir(exist_ok=True)
    # Match the saved menu_style enum and the shared iFruit artwork.
    resources = "".join(f'{101+i} RCDATA "../Plexify-PC/paired/assets/icons/plex/{name}.rgba"\n'
                        for i, name in enumerate(THEMES))
    (OUT / "icon.rc").write_text(resources, encoding="ascii")
    run(tools / "x86_64-w64-mingw32-windres.exe", "-i", "build/icon.rc", "-o", "build/icon.o")
    run(cc, *FLAGS, "-shared", "-s", *CORE, "build/icon.o", *LIBS, "-o", DATA / "Player.dll")
    run(cc, *FLAGS, "tests/preview.c", "view.c", "build/icon.o", "-lgdi32", "-o", OUT / "preview.exe")
    run(OUT / "preview.exe")
    ps("tests/preview.ps1")
    if check:
        test(cc, args.ffmpeg)
    switches = ["--test"] if check else []
    run(sys.executable, "build_pc.py", "--desktop", "--toolchain", tools, *switches, cwd=MUSIC)
    run(sys.executable, "build.py", *switches, cwd=HOST)
    shutil.copyfile(HOST / "build/Digamma.dll", OUT / "mods/Digamma.dll")
    shutil.copyfile(MUSIC / "build/mods/Plexify/Player.dll", OUT / "mods/Plexify/Player.dll")
    shutil.copyfile(ROOT / "plex.txt.example", DATA / "plex.txt.example")
    for file in DOCS:
        shutil.copyfile(ROOT / file, OUT / file)
    if args.package:
        package()


if __name__ == "__main__":
    main()
