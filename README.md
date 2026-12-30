# Surreal

Surreal fixes stutter, removes unwanted effects and raises quality in Unreal Engine 4 and 5 games on Windows. It finds your games, writes the settings into the right files and checks that the game uses them.

It also has fixes for Unity and Frostbite games, and tools for RE Engine games.

[Guide](https://github.com/EeK9X/Surreal/blob/main/docs/GUIDE.md)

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

Get `Surreal-<version>-portable.zip` from [Releases](https://github.com/EeK9X/Surreal/releases/latest), unzip it anywhere you can write to and run `Surreal.exe`. Needs 64-bit Windows 10 or 11.

## First run on Windows

Surreal isn't code-signed yet, so Windows may warn you the first time you run it.

- **"Windows protected your PC"** (Microsoft Defender SmartScreen): click **More info**, then **Run anyway**.
- **Smart App Control** (Windows 11): when it's on, Windows blocks apps that aren't signed. There's no Run anyway button and no way to allow a single app, so Surreal can't run on a PC with Smart App Control on.

## How to use it

1. Pick a game on the left. If it isn't there, use Add game.
2. Choose a preset and press Apply.
3. Play once. More > Verify shows what the game used.

## What Surreal touches

Surreal changes your games' settings files and backs them up first. Restore and uninstall take its changes out. Some options also rename a game file, switch Windows HDR or change NVIDIA driver settings, only when you choose them. The guide [lists every change](https://github.com/EeK9X/Surreal/blob/main/docs/GUIDE.md#what-surreal-changes) and how it's undone.

Everything Surreal keeps is in its own folder, plus a backup of your settings if you ask for one.

**Games with anti-cheat** get settings-file changes only. The in-game check is never offered there, because loading anything into those games can get you banned.

Surreal runs without administrator rights. The stutter check asks for them because Windows needs them to read frame timing. SCSKiller's cache size button and Open UUU ask too. Everything else works without them.

Surreal contacts GitHub once a day to look for a new version. Turn that off with Check at startup in Settings > About.

## Build

On Linux or WSL, install `mingw-w64` and run `./build.sh`. `sh tools/package.sh` makes the zip. `sh tests/run_all.sh` runs the tests (needs WineHQ stable, Xvfb and `pip install lupa`).

## License

Copyright (c) 2026 EeK9X. GNU GPL 3.0, see [LICENSE.txt](LICENSE.txt). Parts by others: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt). Support: [ko-fi.com/eek9x](https://ko-fi.com/eek9x).
