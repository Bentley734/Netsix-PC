# Netsix for iFruit

Stream movies and TV shows from your Plex Media Server on the iFruit phone in GTA VI. Browse your libraries, pick up a title in **Continue Watching**, or choose a show, season and episode. Returning to the phone home screen stops playback.

**[Download v0.1.4 for Windows x64](https://github.com/Bentley734/Netsix-PC/releases/download/v0.1.4/Netsix-PC-v0.1.4-win64.zip)** · [Installation](#installation) · [Upgrading](#upgrading) · [Settings](#settings) · [All eight themes](PlexVideo-PC/docs/gallery.md) · [Controls](#controls)

![Libraries, Movies and Now Playing in Vice Pink Dark](PlexVideo-PC/docs/preview.png)

*These screenshots use fictional titles and sample artwork rendered by the Windows app.*

## New in v0.1.4

Netsix opens directly in your saved theme. The shared phone renderer skips the splash screen and supports a fourth tile for GameShark when you have it installed. You can still pin an icon or let it follow your theme.

Upgrading from Plex PC? Your resume points, preferences and Plex connection stay in `mods\PlexVideo`.

![Eight Netsix home screen icons in the light and dark versions of iPhone, Liquid Glass, Golden Hour and Vice Pink](PlexVideo-PC/docs/pc-plex-icons.png)

## Settings

Select **Settings** below the library list, or press **R3** (click the right stick) or **I** from any browsing page. Settings work even when the server is offline. Use up and down to select a row and left and right to change its value.

- **App icon** opens first. Select any icon to keep it, or choose the link symbol for **Match theme**. The header previews your selection.
- **Menu style** changes the menus and playback controls. The video keeps its original colors.
- **Video quality** and **Volume** control playback in Netsix.

Changes save automatically. Press **B** or **Backspace** to return to the same list and selection. If iFruit still shows a previous icon, close and reopen the phone.

![Finding Settings below the library list, matching the theme and keeping a fixed icon](PlexVideo-PC/docs/settings.png)

### Themes

While browsing, press **LB / RB** or **Q / E** to preview each theme. Choose iPhone, Liquid Glass, Golden Hour or Vice Pink in light or dark. New installations start in **Vice Pink Dark**. Netsix opens directly in your saved style. Sixify and Digamma keep their own selections.

![All eight Netsix themes](PlexVideo-PC/docs/themes.png)

[See the library, movie list and playback screens in every theme](PlexVideo-PC/docs/gallery.md)

## Installation

You need Windows x64, a working VODKA install for GTA VI, access to a Plex Media Server with a movie or TV library, and **64-bit VLC 3**. The phone renderer targets VODKA 0.7.0–0.7.3 and GTA VI 1.0.2.1. The default playback modes use your server’s video transcoder.

You can install [Digamma PC v0.5.5](https://github.com/Bentley734/Digamma-PC/releases/tag/v0.5.5), Sixify v0.1.3, Netsix v0.1.4 and GameShark v0.2.0 in any order. They share one `mods\Digamma.dll`. Each app is optional. Use the current installers so older versions do not replace the shared file.

1. Install [VLC for Windows](https://www.videolan.org/vlc/download-windows.html) in `C:\Program Files\VideoLAN\VLC`. Keep the `plugins` folder intact. You can leave VLC closed.
2. Download [Netsix-PC-v0.1.4-win64.zip](https://github.com/Bentley734/Netsix-PC/releases/download/v0.1.4/Netsix-PC-v0.1.4-win64.zip) from the [release](https://github.com/Bentley734/Netsix-PC/releases/tag/v0.1.4). GitHub’s source archives omit the compiled players.
3. Close VODKA, GTA VI and the standalone music player. Extract the entire ZIP into its own folder **outside VODKA**.
4. Open PowerShell in the extracted folder containing `Install.ps1`. Run the first command to preview changes, then the second to install.

   ```powershell
   .\Install.ps1 -WhatIf
   .\Install.ps1
   ```

   The default location is `%LOCALAPPDATA%\VODKA`. For a portable copy, add `-VodkaDir 'D:\VODKA'` to both commands using the folder containing `vodka.exe`.

5. [Connect to Plex](#plex-settings) in the **installed** mods folder. If you already use Sixify, Netsix can reuse its Plex connection automatically.
6. Enable **Digamma.dll** in VODKA and start the game. Open the iFruit phone, select **Netsix** and press **A** or **Enter**. Choose a library and a movie or episode to start watching.

## Upgrading

Run the [installer](#installation) over your existing VODKA installation. Leave `mods\PlexVideo` in place. Netsix keeps your server connection, resume points, volume, quality, menu style and icon.

**Netsix works on its own.** Netsix and [Sixify PC v0.1.3](https://github.com/Bentley734/Sixify-PC/releases/tag/v0.1.3) include the same `mods\Digamma.dll`. Run each installer from its own folder to update both apps. Keep only one copy of `Digamma.dll` enabled.

The Netsix installer preserves Digamma games and saves, music settings and the queue. It can update a recognized legacy music player for automatic audio switching. It leaves unrecognized music builds alone. To roll back, close VODKA and follow `Restore.txt` in the dated `PlexVideo-backup-*` folder under VODKA. Backups are created when existing files are replaced.

## Plex settings

Netsix reads the first existing file below. You can use the same Plex connection as Sixify.

1. `mods/PlexVideo/plex.txt`
2. `mods/Plexify/plex.txt`
3. `mods/Spotify/plex.txt`

For a separate connection, copy `plex.txt.example` to `plex.txt` in the PlexVideo folder. Set `url=` to your server address including its port (for example, `https://plex.example.com:32400`) and put your Plex token after `token=`. Save the file as plain text. Use HTTPS for remote connections. An invalid override stops the lookup, so correct it or remove the override to return to shared settings. Never share your settings file.

Normal playback sends progress to Plex and stores local resume points in `mods/PlexVideo/resume.txt`. This file includes server addresses, title names, IDs and positions. Keep it private. Continue Watching uses the server's results first, with a local fallback if the request fails. Preferences are kept in `prefs.bin`.

## Controls

| Xbox | Keyboard | Browse | Watch |
| --- | --- | --- | --- |
| A | Enter or Space | Open or play | Pause, resume or retry |
| B | Backspace | Up one level or exit | Return to the list |
| D-pad up / down | Up / down | Move selection | Volume in 5% steps |
| D-pad left / right | Left / right | Change page | Seek by 10 seconds |
| LB / RB | Q / E | Previous / next theme | — |
| R3 | I | Open Settings | — |
| X | X | Cycle playback quality | Restart the title |
| Y | Y | Refresh | Play the next episode if available |
| | Escape | Close | Close |

The phone icon is the launch method. Release the selection button before navigating. Stick movement and both triggers remain available to the game on supported Xbox mappings. A completed episode advances in Plex order when the next episode is available.

## Playback

- **720p** is the default server conversion at up to 4 Mbps. **360p** requests up to 1.5 Mbps. Enable video transcoding on your server. This player uses Windows audio with an independent volume default of 50%.
- **Direct** tries a compatible original from the beginning. The first version must be a single supported MP4, MOV, M4V or MKV file with H.264 or HEVC at up to 1080p and 50 Mbps. Unsupported files and failed starts fall back to 720p. Resuming and seeking in Direct mode also use 720p conversion. The header shows the active mode during playback.
- The video keeps its aspect ratio inside the 864 × 1536 portrait phone display. VLC runs in the background. The player uses the default audio track and currently has no subtitle or track picker.
- Playing a video pauses Sixify. When you leave the video, Netsix resumes only the music it paused. GTA’s own radio and other Windows apps keep their existing settings.

## Troubleshooting

- **Unrecognized shared renderer** — The installer stops before changing files. Check for a newer release first. If you choose to replace a custom build, close VODKA, move only `mods\Digamma.dll` to a backup folder outside `mods` and rerun the installer. Keep all player folders in place.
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

## Credits

Netsix builds on Bentley734’s Plex Video and Digamma PC. Thanks to hadobedo for FruitBasket and FruityFish, including the networking work, and to VideoLAN for LibVLC. The shared phone renderer builds on aaddrruuss’s [larp-phone-mod](https://github.com/aaddrruuss/larp-phone-mod) and ReVIctory. See [NOTICE.txt](NOTICE.txt) for source links and licensing.
