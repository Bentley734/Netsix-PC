# Plex for iFruit

Stream movies and TV shows from your Plex Media Server on the iFruit phone in GTA VI. Browse your libraries, pick up a title in **Continue Watching**, or choose a show, season and episode. Returning to the phone home screen stops playback.

**[Download v0.1.1 for Windows x64](https://github.com/Bentley734/Plex-PC/releases/download/v0.1.1/Plex-PC-v0.1.1-win64.zip)** · [Installation](#installation) · [All eight themes](PlexVideo-PC/docs/gallery.md) · [Controls](#controls)

![Libraries, Movies and Now Playing in Vice Pink Dark](PlexVideo-PC/docs/preview.png)

*These screenshots use fictional titles and sample artwork rendered by the Windows app.*

## Themes

While browsing, use **LB / RB** on a controller or **Q / E** on a keyboard to change the theme. The selection updates immediately and stays in place when you return. During playback the controls follow the selected theme and the video retains its original colors.

Plex uses Digamma’s eight PC themes. Choose iPhone, Liquid Glass, Golden Hour or Vice Pink in either the original or dark style. The first launch uses **Vice Pink Dark**. Your volume, quality and playback history carry over from Plex Video. The existing folder remains `mods/PlexVideo` so the update can read your saved settings.

![All eight Plex themes](PlexVideo-PC/docs/themes.png)

[See the library, movie list and playback screens in every theme](PlexVideo-PC/docs/gallery.md)

## Installation

You need Windows x64, a working VODKA install for GTA VI, access to a Plex Media Server with a movie or TV library, and **64-bit VLC 3**. The default playback modes use your server’s video transcoder.

1. Install [VLC for Windows](https://www.videolan.org/vlc/download-windows.html) in `C:\Program Files\VideoLAN\VLC`. Keep the `plugins` folder intact. You can leave VLC closed.
2. Download [Plex-PC-v0.1.1-win64.zip](https://github.com/Bentley734/Plex-PC/releases/download/v0.1.1/Plex-PC-v0.1.1-win64.zip) from the [release](https://github.com/Bentley734/Plex-PC/releases/tag/v0.1.1). GitHub’s source archives are for developers and omit the compiled players. You can compare the ZIP’s SHA-256 against the published `SHA256SUMS.txt` with `Get-FileHash .\Plex-PC-v0.1.1-win64.zip`.
3. Close VODKA, GTA VI and the standalone music player. Extract the entire ZIP to a folder **outside VODKA**.
4. Open PowerShell in the extracted folder containing `Install.ps1`. Run `.\Install.ps1` for the default `%LOCALAPPDATA%\VODKA` installation. For a portable copy, run `.\Install.ps1 -VodkaDir 'D:\VODKA'` with the folder containing `vodka.exe`. Add `-WhatIf` to preview the changes.
5. [Connect to Plex](#plex-settings) in the **installed** mods folder. If you already use Spotiϝy with Plex, you can reuse its connection automatically.
6. Enable **Digamma.dll** in VODKA and start the game. Open the iFruit phone, select **Plex** and press **A** or **Enter**. Choose a library and a movie or episode to start watching.

**Digamma.dll** is the shared phone renderer. Plex works on its own without installing the emulator or music app. The renderer shows only the apps with installed players.

The installer adds the Plex player and updates the shared renderer. If the supported older Spotiϝy music player needs automatic audio switching, the installer updates it too. An unrecognized music player is left alone. The installer preserves the Digamma player, music library, saves, preferences and account settings. It backs up changed files in a dated PlexVideo-backup folder under VODKA. Follow the restore instructions there to undo the update.

## Plex settings

The app reads the first existing file below. You can use the same Plex connection as Spotiϝy.

1. `mods/PlexVideo/plex.txt`
2. `mods/Plexify/plex.txt`
3. `mods/Spotify/plex.txt`

For a separate connection, copy `plex.txt.example` to `plex.txt` in the PlexVideo folder. Set `url=` to your server address including its port (for example, `http://192.168.1.10:32400`) and put your Plex token after `token=`. Save the file as plain text. Use HTTPS for remote connections. An invalid override stops the lookup, so correct it or remove the override to return to shared settings. Never share your settings file.

Normal playback sends progress to Plex and stores local resume points in `mods/PlexVideo/resume.txt`. This file includes server addresses, title names, IDs and positions. Keep it private. Continue Watching uses the server's results first, with a local fallback if the request fails. Preferences are kept in `prefs.bin`.

## Controls

| Xbox | Keyboard | Browse | Watch |
| --- | --- | --- | --- |
| A | Enter or Space | Open or play | Pause, resume or retry |
| B | Backspace | Up one level or exit | Return to the list |
| D-pad up / down | Up / down | Move selection | Volume in 5% steps |
| D-pad left / right | Left / right | Change page | Seek by 10 seconds |
| LB / RB | Q / E | Previous / next theme | — |
| X | X | Cycle playback quality | Restart the title |
| Y | Y | Refresh | Play the next episode if available |
| | Escape | Close | Close |

The phone icon is the launch method. Release the selection button before navigating. Both sticks and triggers remain available to the game on supported Xbox mappings. A completed episode advances in Plex order when the next episode is available.

## Playback

- **720p** is the default server conversion at up to 4 Mbps. **360p** requests up to 1.5 Mbps. Enable video transcoding on your server. This player uses Windows audio with an independent volume default of 50%.
- **Direct** tries a compatible original from the beginning. The first version must be a single supported MP4, MOV, M4V or MKV file with H.264 or HEVC at up to 1080p and 50 Mbps. Unsupported files and failed starts fall back to 720p. Resuming and seeking in Direct mode also use 720p conversion. The header shows the active mode during playback.
- The video keeps its aspect ratio inside the 864 × 1536 portrait phone display. VLC runs in the background. The player uses the default audio track and currently has no subtitle or track picker.
- Playing video pauses the supported in-phone music player. Leaving video resumes music only if the video player paused it. GTA's own radio and other Windows apps keep their existing settings.

## Troubleshooting

- **Missing icon** — Check that VODKA has the bundled `mods/Digamma.dll` enabled and that `mods/PlexVideo/Player.dll` is present. Restart VODKA after updating the renderer.
- **No libraries** — Check the first existing connection file in [Plex settings](#plex-settings). Confirm that the server is reachable from this PC and that the account has access to a movie or TV library.
- **Playback fails** — Check the VLC version and plugin folder, try 360p and verify that your server can transcode the title. Direct mode still uses conversion for resume and seeking.

## Build and verify

The source tree contains sibling PlexVideo-PC and Plexify-PC directories. Use Windows, Python 3.11+ with Pillow, LLVM-MinGW, the stable Rust MSVC toolchain with its build tools and cached Cargo dependencies, PowerShell, VLC 3 x64 and FFmpeg. From the repository root (or the extracted ZIP’s `source` folder), run the following with your own tool paths. The renderer builds offline after Cargo has fetched its dependencies.

```powershell
Set-Location PlexVideo-PC
cargo fetch --locked --manifest-path ..\Plexify-PC\paired\Cargo.toml
python build_pc.py --toolchain 'D:\llvm-mingw\bin' --ffmpeg 'D:\ffmpeg\bin\ffmpeg.exe' --test
```

Use `--package` to generate the ZIP and run all tests. The automated tests use synthetic media and local fixtures. The opt-in live diagnostic is excluded from the build and does not report playback progress. The ZIP omits personal configuration, media and resume data. See [NOTICE.txt](NOTICE.txt) and [LICENSE](LICENSE) for credits and terms. This independent mod is unaffiliated with Plex, VideoLAN or Rockstar Games.
