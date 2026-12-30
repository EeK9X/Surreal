# Surreal

Surreal fixes and upgrades Unreal Engine games (UE4 and UE5) on Windows: shader and traversal stutter, chromatic aberration, vignette, film grain and other lens effects, quality past the game's own menus, and lighting upgrades the game already contains (for example hardware ray-traced Lumen in a game that shipped with software Lumen). It finds your games, writes the settings into the right files, and checks that the game actually uses them.

It also finds Unity, Frostbite (for example Dead Space) and RE Engine games, and accepts any other game through Add game, with the fixes that are real for each engine (see Other engines below).

## Screenshots

Made-up games, Dark theme, default window size. Click a picture for full size.

<table>
<tr>
<td align="center"><a href="docs/screenshots/overview.png"><img src="docs/screenshots/overview.png" width="420" alt="Overview tab. What Surreal changes in a game, tab by tab, and what the in-game check confirmed."></a><br><sub>Overview: what Surreal changes in a game, tab by tab, and what the in-game check confirmed.</sub></td>
<td align="center"><a href="docs/screenshots/stutter.png"><img src="docs/screenshots/stutter.png" width="420" alt="Stutter tab. Shader caching, streaming and memory fixes, each explained in a line."></a><br><sub>Stutter: shader caching, streaming and memory fixes, each explained in a line.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/clarity.png"><img src="docs/screenshots/clarity.png" width="420" alt="Clarity tab. Turn off chromatic aberration, vignette, film grain and other lens effects."></a><br><sub>Clarity: turn off chromatic aberration, vignette, film grain and other lens effects.</sub></td>
<td align="center"><a href="docs/screenshots/quality.png"><img src="docs/screenshots/quality.png" width="420" alt="Quality tab. Shadows, view distance and detail past the game's own menus."></a><br><sub>Quality: shadows, view distance and detail past the game's own menus.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/lighting.png"><img src="docs/screenshots/lighting.png" width="420" alt="Lighting tab. Ray-traced lighting and reflections the game already contains."></a><br><sub>Lighting: ray-traced lighting and reflections the game already contains.</sub></td>
<td align="center"><a href="docs/screenshots/input-lag.png"><img src="docs/screenshots/input-lag.png" width="420" alt="Input lag page. Frames queued ahead, mouse smoothing, frame-rate cap."></a><br><sub>Input lag: frames queued ahead, mouse smoothing, frame-rate cap.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/upscaler.png"><img src="docs/screenshots/upscaler.png" width="420" alt="Upscaler tab. DLSS, FSR or XeSS, their quality and the DLSS model."></a><br><sub>Upscaler: DLSS, FSR or XeSS, their quality and the DLSS model.</sub></td>
<td align="center"><a href="docs/screenshots/hdr.png"><img src="docs/screenshots/hdr.png" width="420" alt="HDR tab. Windows HDR now, and a switch to turn it on for one game."></a><br><sub>HDR: Windows HDR now, and a switch to turn it on for one game.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/verify.png"><img src="docs/screenshots/verify.png" width="420" alt="Verify tab. What the running game actually uses, setting by setting."></a><br><sub>Verify: what the running game actually uses, setting by setting.</sub></td>
<td align="center"><a href="docs/screenshots/tools.png"><img src="docs/screenshots/tools.png" width="420" alt="Tools tab. Universal Unreal Engine Unlocker, backups and Restore."></a><br><sub>Tools: Universal Unreal Engine Unlocker, backups and Restore.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/my-setup.png"><img src="docs/screenshots/my-setup.png" width="420" alt="My setup tab. Keep your own tuning, compare it with Surreal's and switch with one click."></a><br><sub>My setup: keep your own tuning, compare it with Surreal's and switch with one click.</sub></td>
<td align="center"><a href="docs/screenshots/settings.png"><img src="docs/screenshots/settings.png" width="420" alt="Settings tab. Theme, text size, settings backup and About."></a><br><sub>Settings: theme, text size, settings backup and About.</sub></td>
</tr>
<tr>
<td align="center"><a href="docs/screenshots/improvements.png"><img src="docs/screenshots/improvements.png" width="420" alt="Improvements tab. Skip intro videos and widen the view on ultrawide screens."></a><br><sub>Improvements: skip intro videos, widen the view on ultrawide screens.</sub></td>
<td align="center"><a href="docs/screenshots/presets.png"><img src="docs/screenshots/presets.png" width="420" alt="The list of presets, opened from another tab, with what each one does."></a><br><sub>Presets: what each one does, one click away on every tab.</sub></td>
</tr>
</table>

## Download

Get `Surreal-<version>-portable.zip` from [Releases](https://github.com/EeK9X/Surreal/releases/latest). Each release also has `SHA256SUMS.txt` to check the download.

## First run on Windows

Surreal isn't code-signed yet, so Windows may warn you the first time you run it.

- **"Windows protected your PC"** (Microsoft Defender SmartScreen): click **More info**, then **Run anyway**.
- **Smart App Control** (Windows 11): when it's on, Windows blocks apps that aren't signed. There's no Run anyway button and no way to allow a single app, so Surreal can't run on a PC with Smart App Control on.

## Requirements

- Windows 10 or 11 (64-bit)
- Games from Steam, Epic Games, GOG, the Xbox app, the EA app, or any game folder you pick

## Portable by default

Surreal is portable. Unzip `Surreal-<version>-portable.zip` anywhere you can write to (not Program Files) and run `Surreal.exe`. Everything it keeps is in the `Data` folder next to it. Deleting the folder removes Surreal completely.

The one exception is optional: on first run Surreal asks whether to keep a backup of your settings in `%APPDATA%\Surreal Settings` (or in a `Surreal Settings` folder it makes inside a folder you choose). That copy survives deleting the Surreal folder, and a new copy of Surreal can restore it. If an earlier backup is already there, Surreal moves it into a `Previous` folder instead of writing over it. You can change this later under Settings.

## How to use it

The [guide](docs/GUIDE.md) explains every tab. The Guide link at the top right of each tab opens its section.

1. Pick a game on the left. Steam, Epic Games, GOG, the Xbox app and the EA app are found automatically. Use Add game for anything else: pick the game's program file (.exe).
2. Choose a preset: Fixes only, Least stutter, Recommended or Max quality. Off changes nothing. Fine-tune any tab if you want.
3. Press Apply (or Apply & Play).
4. Start the game once and close it. Surreal checks what took effect and shows it under More > Verify.

For the strongest guarantee turn on the in-game check under More > Verify. It loads a small free helper (UE4SS, downloaded once from GitHub and checked against the official file) and Surreal's mod into the game. They set every value at the highest priority inside the running game, read it back, and report it. It is never offered for games with anti-cheat. If a game update adds anti-cheat later, Surreal tells you and takes the check out when you next press Apply or Play.

Some games get fixes made just for them. Star Wars Jedi: Survivor has the hidden camera and animation stutter fix that Digital Foundry found, on the Stutter tab under "Fixes for this game". Dead Island 2 has a fix for grass and trees that lose detail a short way ahead, on the Quality tab. The Jedi fix only works inside the running game, so turn on the in-game check (or use UUU).

## Upscalers

The Upscaler tab sets the game's upscaler (DLSS, FSR, XeSS or Unreal's own), its quality and the DLSS model (K, L or M). Surreal reads the game's program and lists only what's built in. Your choice stays when you switch presets; Off clears it.

A game's own menu usually wins over settings files. With the in-game check on, Surreal's choice wins instead.

The tab also lists the DLSS, FSR, XeSS, Reflex and frame-generation files the game ships, with their versions. If you have DLSSX, another app by EeK9X, pick your copy there once. Surreal then uses it to set the DLSS model and quality in the NVIDIA driver, to update the game's DLSS files and to put the originals back.

DLSS needs an RTX card. When a game ships DLSS Ray Reconstruction but leaves it off, the Lighting tab offers to turn it on.

## Least stutter

This preset turns on the stutter fixes and leaves out upgrades that cost frame rate. It also looks at your PC:

- Less than 8 GB of graphics memory: smaller shadow maps.
- Up to 4 processor cores: a slightly shorter view distance.
- Less than 16 GB of memory: leaves out the two fixes that keep more in memory.
- A screen of 100 Hz or more: a frame-rate cap 3 under the refresh rate, unless the game's menu already has a lower one.

## HDR

The HDR tab shows whether Windows HDR is on for your main screen and turns it on or off. It also shows what the game's settings file says about its own HDR, and whether RenoDX is installed. RenoDX needs Windows HDR on before the game starts.

An experimental switch per game, off by default, turns Windows HDR on when you press Play in Surreal, before the game starts, and off again when the game closes. If HDR was already on, Surreal leaves it on. If you close Surreal while playing, HDR goes off the next time you open it.

## My setup

For Unreal Engine games you've already tuned (by hand, or with another tool or mod), the My setup tab keeps your work:

1. Press **Save my setup**. Surreal copies the game's settings files as they are now into `Data\Games`, leaving its own lines out. Nothing in the game changes.
2. **Compare** lists your lines next to Surreal's settings: different values, lines only you have (kept exactly as you wrote them), lines only Surreal has, and lines that match. "Game decides" means a line isn't set, so the game uses its own value.
3. **In the game now** switches between three states with one click: **Off** (your lines and Surreal's switched off, not deleted), **My setup** (your saved files put back byte for byte, Surreal adds nothing) and **Surreal's settings** (the game's own settings plus Surreal's preset). Run the stutter check in each to compare.
4. **Add to Surreal** takes one of your lines (or all of them) into Surreal's settings for that game, so they come with Surreal's settings from then on.

Only settings files change, always with a backup first. It never touches DLL files, pak mods or other game files. Save again replaces the copy and keeps the previous one, which you can put back. Restore and uninstall turn any lines that Off switched off back on.

## Other engines

Each engine keeps its settings differently, so each one gets only the tabs and fixes that work for it. The presets are Off and Recommended.

- **Unity**: Stutter (use more processor cores for drawing, experimental; graphics mode DirectX 11, 12 or Vulkan) and Input lag (fullscreen mode, open on screen). Surreal writes the game's `boot.config` in its `<Game>_Data` folder; graphics mode and the display options are start-up options, so they only apply when you start the game with Play in Surreal (Advanced shows them to copy into Steam's launch options). Epic Games, EA app and Xbox app games can't take start-up options from Surreal; for Epic and EA, Surreal shows where to add them in that launcher. After the game runs, Verify reads its own log to show which graphics mode and processor cores it actually used.
- **Frostbite**: frames prepared ahead (preset to 3 for Dead Space only), a frame-rate cap just under your screen's refresh rate, a frame-time graph for testing, motion blur and triple buffering, written as console lines to `user.cfg` next to the game. Newer Frostbite games can ignore that file, so Verify has a proof test: it turns on the game's own frame-rate counter for one start. Tools explains how to turn off Control Flow Guard for one game in Windows Security, which players report reduces stutter in Frostbite games on DirectX 12. Surreal doesn't change Windows settings itself.
- **Dead Space (2023)**: works with the Ishimura Patch, a separate community fix you install from its own page (Surreal can't include it). When it's installed, the Stutter tab has its memory packing (off in presets on 8 to 12 GB graphics cards, where its author reports crashes) and its frame-rate cap. Tools shows whether it loaded and how many hitches it logged, and can switch it to the loader name the EA app version needs.
- **RE Engine**: nothing to change in the game's files. Tools has SCSKiller, REFramework (found or not, with its page) and Rebuild shader cache, which moves the game's `shader.cache2` into Surreal's backups so the game builds a fresh one (and can put the old one back).
- **Any other game**: the stutter check and the upscaler list.

Every line Surreal changes in these files is recorded with what it was before, so Restore and uninstall put the files back exactly. Surreal adds no markers to them.

## Stutter check

More > Verify > Stutter check measures one minute of play and counts stutters and freezes, with the average frame rate and the slowest 1% of frames. Start the game, press Measure one minute, allow the Windows permission prompt (reading frame timing needs administrator rights), switch to the game within 10 seconds and play somewhere it usually stutters. A chime plays when it's done. Measure the same route with Off and with your Surreal settings to see the difference. It uses PresentMon, Intel's free frame-timing tool, downloaded once from GitHub (about 1 MB, checked against the official file) into `Data\Cache`.

## Other tools

The Stutter page has SCSKiller, a separate free app that compiles shaders before you play. Tools has UUU, a separate app for games that ignore settings files: its version 3 is free and covers Unreal Engine 4.15 to 4.26, newer versions are paid. Surreal works with both but doesn't include them.

## Text size and window size

Settings > Appearance > **Text size** slider (five stops: 70%, 85%, 100%, 125% and 150%, with 100% in the middle) sets the size of everything in Surreal. Surreal always opens maximized, on the screen you left it on, and everything grows with the screen. When it isn't maximized, the text size also sets the window's size. Dragging the window wider or narrower, or the grip in its bottom-right corner, makes everything larger or smaller until Surreal closes; height only shows more or less. **Reset window size** takes the window out of maximized and back to its usual size.

## Updates

**Check for updates**, at the bottom left, looks for a newer version on the `builds` branch of Surreal's GitHub repository. Surreal also looks by itself about 10 seconds after it opens, at most once a day. Turn that off with Settings > About > **Check at startup**. When there is a newer version, the button says so, for example "Update to 2.0.0". Nothing is downloaded until you press it: Surreal then shows the version and what's new, with **Install update** and **Not now**. Installing downloads the portable zip, checks it against its published SHA-256 checksum, backs up your settings to `Data\settings.pre-update`, replaces Surreal's files and restarts. If anything fails, the current version stays as it was.

Surreal's repository is public, so checking needs no account or sign-in. GitHub's API allows 60 requests an hour from one internet address, which people on the same VPN or office network share. Past that, Surreal gets the update from GitHub's plain file address, which can be about 5 minutes behind.

## Uninstall

Settings > Uninstall Surreal, or run `Surreal.exe --uninstall`. You choose to keep your settings (copied to the backup folder) or delete everything. Surreal takes its lines out of every game it changed (including Unity's `boot.config`, Frostbite's `user.cfg` and Ishimura Patch's settings, and switches the patch's loader back if Surreal renamed it), unlocks those files, removes the in-game check from games, deletes its own files and removes itself. A shader cache moved by Rebuild shader cache is deleted with Surreal's Data folder; the game has already built a new one. It never deletes the folder you unzipped into, or its `Data` folder, while there are files of other programs or your own in them. If a game's files can't be put back (for example because they're locked), Surreal says which ones and keeps its Data folder, which has the original lines and backups.

## Writes outside its folder

| What | Where | When | Removed by |
|---|---|---|---|
| Settings lines between `; >>> Surreal` markers | Each game's `Saved\Config\<Windows\|WindowsNoEditor\|WinGDK>\Engine.ini`, `Game.ini`, `Input.ini`, `DeviceProfiles.ini` | When you press Apply | Restore, Game's own profile, or uninstall |
| Read-only flag on those files | Same files | Apply with Lock on | Same |
| Your own lines switched off (`;Surreal-mine-off: ` in front) or your saved copy put back | The same files, plus `Scalability.ini` | Only when you switch in My setup | Switching to My setup, Restore, or uninstall |
| Changed lines (originals recorded in `Data\Games`) | Unity: `<Game>_Data\boot.config`. Frostbite: `user.cfg` next to the game. Dead Space: `ishimurapatch.ini` | When you press Apply | Restore, Game's own profile, or uninstall |
| `winmm.dll` renamed to `dinput8.dll` (Ishimura Patch's loader) | Dead Space's game folder | Only when you press Switch to EA app version | Switch back, or uninstall |
| The game's shader cache, moved | RE Engine game folder to `Data\Backups` | Only when you press Rebuild shader cache | Put the old one back |
| UE4SS and Surreal's mod | The game's `Binaries\Win64` folder (`dwmapi.dll`, `ue4ss\`) | Only with the in-game check on | Turning it off, Restore, or uninstall. Mods you added to that UE4SS stay in `ue4ss\Mods` |
| Dead Island 2's startup videos renamed (`.surreal-off` at the end) | `DeadIsland\Content\Movies` and `DeadIsland\Content\DI2\Movies` in the game's folder | Apply with Intro videos on Skip | Game's own, Restore or uninstall |
| Windows' "Automatically manage color for apps", off and on again | A Windows display setting | After Surreal turns HDR off, or when you press Fix colors, and only if it's on | Back on within seconds. If Surreal is stopped in between, the next time it opens |
| Windows HDR on the main screen | A Windows display setting | When you press Turn on or Turn off, or Play with the experimental switch on | Your own choice stays. For the switch: Surreal, when the game closes, the next time it opens, or at uninstall |
| The game's DLSS files, and its DLSS settings in the NVIDIA driver, changed by DLSSX | The game folder and the NVIDIA driver's profile for the game | Only when you press those buttons on the Upscaler tab | Put originals back and Default there, or DLSSX's own uninstall. Uninstalling Surreal leaves them |
| PresentMon (frame timing, runs only during a stutter check) | `Data\Cache\Surreal-PresentMon` inside Surreal's folder | The first stutter check | Deleting the folder or uninstall |
| Settings backup | `%APPDATA%\Surreal Settings`, or `Surreal Settings` inside a chosen folder (1.8.3 and older: the chosen folder itself) | Only if you opt in, or when you uninstall and keep your settings | Uninstall with "delete everything", which deletes only Surreal's files there |
| When GitHub last answered an update check, and the newer version it named | `Data\update.ini` inside Surreal's folder | After each update check | Deleting the folder or uninstall |
| Update download, settings copy before an update | `Data\update`, `Data\settings.pre-update` inside Surreal's folder | Only when you install an update | Deleting the folder or uninstall |

Backups of every game file Surreal changes are kept in `Data\Backups` (the last 15 per game).

## Limits

- A game built without ray tracing can't gain it from outside. Surreal turns on what the game contains and says when something isn't there.
- Games with anti-cheat get settings-file changes only.
- Some online games reset edited files. Verify shows when that happens.
- The stutter check needs a Windows permission prompt each time, and only measures while the game is in front.
- Frostbite games can't report settings back; the proof test shows whether a game reads `user.cfg`. Unity start-up options only apply when Surreal starts the game. A game update can replace `boot.config` or `user.cfg`; Surreal notices and asks you to apply again.

## Build from source

1. On Linux (or WSL), install MinGW-w64 (`sudo apt install mingw-w64`).
2. Run `./build.sh`. The result is `build/Surreal.exe`, one file with no runtime DLLs.
3. `sh tools/package.sh` makes the portable zip and `latest.json` in `dist/`.

Tests run under Wine on Linux: `sh tests/run_all.sh` (needs WineHQ stable, Xvfb and `pip install lupa`). The version is set in one place, `src/version.h`.

## License

Copyright (c) 2026 EeK9X. Licensed under the GNU General Public License v3.0 (GPL-3.0). See [LICENSE.txt](LICENSE.txt). Shared copies and changed versions must stay under GPL-3.0 with their source code.

## Credits

Developed by EeK9X. Support: [ko-fi.com/eek9x](https://ko-fi.com/eek9x).

Third-party tools Surreal downloads or works with (UE4SS, PresentMon, SCSKiller, UUU, Ishimura Patch, REFramework) and the findings it builds on are listed with their licenses in [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
