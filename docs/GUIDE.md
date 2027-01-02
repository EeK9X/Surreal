# Surreal guide

What each tab does, with the details that don't fit in the app. Each Learn more link in Surreal opens its section here.

## Overview

Steam, Epic Games, GOG, Xbox app and EA app games are found automatically. For any other game, press Add game and pick its program file (.exe). RE Engine games get tools only, and games of other engines get the stutter check and the upscaler list.

Each setting's control is beside its name. Clicking a switch's name flips it too. For most settings, off leaves it to the game; the switch's tooltip says so. Ray tracing, Lumen and Nanite settings are hidden in games without them, as are Reflection quality and Distant lighting while Ray-traced lighting is off.

Pick a preset, then press Apply. Surreal backs up the game's settings files, writes the new lines and tells you after the next game session whether the game used them.

- **Off**: Surreal changes nothing, and the game runs as it shipped. Use it to compare or to start over. It takes the in-game check out too, and the next preset you pick brings it back. The HDR switch and start-up options stay as you set them.
- **Fixes only**: stutter fixes, and the effects most people turn off.
- **Least stutter**: stutter fixes picked for your PC. Upgrades that cost frame rate stay off. With less than 8 GB of graphics memory, shadow maps get smaller. With up to 4 processor cores, the view distance is a little shorter. With less than 16 GB of memory, the two fixes that keep more in memory stay off. On a screen of 100 Hz or more, the frame rate is capped 3 under the refresh rate, unless the game's menu has a lower cap.
- **Recommended**: fixes plus the quality and lighting upgrades worth their cost on a modern PC.
- **Max quality**: everything at its highest.

The other tabs show the preset in use at the top. **Change preset** opens the same list there.

Drag a tab left or right to move it. The smaller tabs under Performance, Graphics and More move the same way. Right-click a tab for Move left, Move right and Usual order.

"How settings reach the game" lists up to three layers. The settings file beats the game's presets. The second layer (DeviceProfiles.ini) ranks above it. The in-game check sets values inside the running game, where not even the game's menu can win.

## My setup

For Unreal Engine games you've already tuned (by hand, or with another tool or mod), the My setup tab keeps your work:

1. Press **Save my setup**. Surreal copies the game's settings files as they are now into `Data\Games`, leaving its own lines out. Nothing in the game changes.
2. **Compare** lists your lines next to Surreal's settings: different values, lines only you have (kept exactly as you wrote them), lines only Surreal has, and lines that match. "Game decides" means a line isn't set, so the game uses its own value.
3. **In the game now** switches between three states with one click: **Off** (your lines and Surreal's switched off, not deleted), **My setup** (your saved files put back byte for byte, Surreal adds nothing) and **Surreal's settings** (the game's own settings plus Surreal's preset). Run the stutter check in each to compare.
4. **Add to Surreal** takes one of your lines (or all of them) into Surreal's settings for that game, so they come with Surreal's settings from then on.

Only settings files change, always with a backup first. It never touches DLL files, pak mods or other game files. Save again replaces the copy and keeps the previous one, which you can put back. Restore and uninstall turn any lines that Off switched off back on.

"Add to Surreal" puts your lines after Surreal's own, so yours win.

## Stutter

- **Shader compilation**: Unreal games often stop for a moment to compile a shader the first time something appears. These settings move that work into loading. **SCSKiller**, a separate free app by BlueHeisenberg, goes further and compiles shaders into your driver's cache before you play. Run it again after a game or driver update.
- **Shader preloading** needs Unreal Engine 5.1 or newer.
- **Background loading thread** is always on in Unreal Engine 5, so it's only listed for older games.
- **Memory clean-up** also skips the forced clean-up after each streamed area.
- **VRAM swapping**: the engine normally moves graphics memory on and off the card while you play. With this off, a game that runs out of graphics memory can crash.
- **Gradual area loading** is part of Least stutter.
- **Camera jitter fix** (Star Wars Jedi: Survivor) turns on the game's hidden interpolated rendering. It only works inside the running game, so turn on the in-game check or use UUU. It raises frame rates by up to a fifth, but makes stutter worse on cards with less than 12 GB.

### Unity

Surreal writes `boot.config` in the game's `<Game>_Data` folder. Graphics mode and the display options are start-up options, so they only apply when you press Play in Surreal. Advanced shows them to copy into Steam's launch options. Epic Games, EA app and Xbox app games can't take them from Surreal; for Epic and EA, Surreal shows where to add them. After the game runs, Verify reads the game's log to show which graphics mode and processor cores it used.

- **Multicore drawing** turns on Unity's graphics jobs. Some games crash or hold their frame rate down with it.
- **Graphics mode**: DirectX 11 is often the smoothest in Unity games. A game that doesn't include the one you pick starts with its usual one.

### Frostbite and Dead Space

Surreal writes console lines to `user.cfg` next to the game. Newer Frostbite games can ignore that file. The proof test under Verify shows whether yours reads it.

- **Render-ahead frames** is how many frames the processor gets ready before the graphics card shows them. Dead Space players set 3 in NVIDIA's settings to even out stutter, so presets use 3 for that game.
- **Memory packing** is the Ishimura Patch's main fix. It packs small graphics memory requests together. It can crash on cards with 8 to 12 GB, so presets turn it off there.
- **Below refresh** caps the frame rate 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.
- **Frame-time graph** also tells you whether the game reads Surreal's file: if it appears, it does.

## Clarity

Turning depth of field off also removes it from cutscenes. If distant characters look choppy, set Distant animation to Full rate.

## Quality

- **Shadow detail, Lower** saves graphics memory. Least stutter uses it on cards with less than 8 GB.
- **View distance, Nearer** gives the processor less to do. Least stutter uses it with up to 4 cores.
- **Distant plant detail** is made for Dead Island 2. It's used instead of View distance and Distant model detail, and leaves fire, gas and other effects alone.
- **Cinematic quality** replaces the game's own menu settings for the same things.

## Upscaler

Your choice stays when you switch presets; Off clears it. DLSS needs an RTX card. The tab also lists the DLSS, FSR, XeSS, Reflex and frame-generation files the game ships, with their versions.

**Upscaler** lists what's built into the game's program. **Upscaler quality** is how much of your screen's resolution the game draws first:

| Choice | Of each side | On a 4K screen |
|---|---|---|
| Native | 100% | 2160p |
| Quality | 67% | 1440p |
| Balanced | 59% | 1270p |
| Performance | 50% | 1080p |
| Ultra | 33% | 720p |

The game's own menu usually wins over settings files, because it sets the upscaler while the game runs. The in-game check holds your choice there instead. The menu may still show the old name. It isn't available in games with anti-cheat or in Dead Island 2, where its helper crashes. There, pick the upscaler in the game's menu.

**DLSS model**: K suits Native, Quality and Balanced, M is made for Performance and L for Ultra. M and L are slower on RTX 20 and 30 cards. If OptiScaler is in the game, keep one of the game's own upscalers on here and pick the final one in OptiScaler's menu.

### DLSSX

DLSSX is a separate app by the maker of Surreal. Pick your copy once with Locate DLSSX, and Surreal runs it for the selected game:

- **DLSS model**, **DLSS quality** and **DLSS version** are NVIDIA driver settings for that one game. They win over the game and over the choices above them. DLSS quality is off when a mod turns the game's FSR into DLSS, because the game's menu decides the resolution there. "Newest in the driver" uses the driver's own DLSS and changes no files.
- **Update DLSS files** replaces the game's DLSS files with the ones in DLSSX's library. If the library is empty, open DLSSX and download it first. DLSSX keeps the originals, and Put originals back restores them. Don't do this in games with online anti-cheat.

DLSSX records what it changed and undoes it when you uninstall DLSSX. Uninstalling Surreal leaves those changes in place.

## Lighting

Surreal turns on lighting the game already contains. A game built without ray tracing can't gain it from outside.

- **Ray-traced lighting** switches Lumen from its software approximation to hardware ray tracing. It's often faster on RTX and RX 7000 cards.
- **DLSS Ray Reconstruction** is offered when the game ships it but leaves it off. Choose DLSS as the upscaler: with another one, reflections and shadows get grainy.
- **Modern lighting** works best when the game has ray tracing built in. Without it, the result depends on how the game was made.
- "Not checked in this game yet" goes away after one start with the in-game check on.

## HDR

Turn on Windows HDR before the game starts. A game or mod that starts without it stays in SDR until the next start. If the game has its own HDR setting, turn that on too, in the game. Surreal doesn't change it.

**HDR while playing** switches Windows HDR on when you press Play in Surreal and waits for the screen before starting the game. It goes off again about 10 seconds after the game closes, so a game that restarts itself keeps it, unless it was on before. If you start the game from Steam or another launcher, Surreal can't switch it in time. If you close Surreal while playing, HDR goes off the next time you open it. The experimental label is there because screens differ: if yours doesn't switch, `Data\Logs\surreal.log` says what Windows answered.

**Colors dull after HDR?** If "Automatically manage color for apps" is on in Windows' display settings, Windows can stop using it when HDR goes off, while still showing it as on. Surreal switches it off and on again after it turns HDR off. If HDR went off some other way, press **Fix colors**. Needs Windows 11 24H2 or later.

RenoDX is a free mod that adds or improves HDR. Its page for each game says whether the game's own HDR should be on or off.

## Improvements

These are your own choices: they never change the preset, and they stay when you switch presets.

- **Intro videos** skips the logos at startup. Dead Island 2 ignores the usual setting, so there Surreal renames the logo, intro and title videos in `DeadIsland\Content\Movies` and `DeadIsland\Content\DI2\Movies`. The legal and autosave screens aren't videos and still need a key press. Game's own, Restore and uninstalling Surreal name them back. If the game doesn't start afterwards, choose Game's own and Apply.
- **Ultrawide view** shows more at the sides on ultrawide screens. On other screens it changes nothing.

## Input lag

- **Frame-rate cap, Uncapped** removes the engine's cap and smoothing. Some games tie physics or animation to it. **Below refresh** caps at 3 under your screen's refresh rate.
- **Fullscreen mode** (Unity): exclusive fullscreen gives the game the screen to itself. Unity games remember the last mode, so to go back choose Game's own here and change it in the game's display menu.
- **Launch monitor** (Unity): the numbers usually follow Windows' display order (Settings > System > Display > Identify).
- **Triple buffering** (Frostbite) adds a frame of input lag with V-Sync on. With V-Sync off it changes nothing.

## Verify

- **In-game check** loads UE4SS and Surreal's small mod into the game. They set every value at the highest priority, read it back and set it again if the game changes it. They also learn which lighting the game shipped with. It's never used in games with anti-cheat, because loading anything into those can get you banned. If a game update adds anti-cheat, Surreal tells you and takes the check out at the next Apply or Play. Surreal downloads UE4SS (MIT license) once from GitHub and checks it against the official file.
- **Lock settings file** makes it read-only, so a game that rewrites its settings when it closes can't drop Surreal's lines.
- **Second settings layer** ranks above the settings file.
- **Proof test** starts the game once at 25% resolution. If it looks very blurry, the game reads Surreal's settings. For Frostbite games it shows the game's own frame-rate counter instead.
- **Stutter check** measures one minute of play. Start the game, press Measure one minute, allow the Windows question, switch to the game within 10 seconds and play where it usually stutters. A chime plays when it's done. It only measures while the game is in front. It uses PresentMon, Intel's free tool (MIT license), downloaded once from GitHub (about 1 MB) and checked against the official file. Play the same route with Off and then with your settings to compare. A stutter is a frame that takes at least 2.5 times as long as the ones around it. A freeze takes over 33 ms, long enough to see. Windows asks for permission each time, because reading frame timing needs administrator rights.

## Tools

- **Universal Unreal Engine Unlocker (UUU)** is an app by Otis_Inf. Version 3 is free and covers Unreal Engine 4.15 to 4.26. Newer versions are paid, on Otis_Inf's Patreon. Start the game, open UUU and inject. Press Copy commands in Surreal and paste them into UUU's console. In a version with Dump CVars, press it next, so Surreal can check the values and list settings the developers hid.
- **Ishimura Patch** is a free fix for Dead Space by lukeman3000, installed from its own page. Surreal shows whether it loaded and how many hitches it logged. EA app copies need another loader name, which Surreal can switch for you.
- **Control Flow Guard** is a Windows protection. Some players report less stutter in Frostbite games on DirectX 12 with it off for that game. It makes that one game less protected, and Surreal doesn't change it for you. The steps are [below](#control-flow-guard).
- **REFramework** is a free mod framework by praydog. Download the build for your game.
- **Rebuild shader cache** (RE Engine) moves the game's cache into Surreal's backups. The next start builds a new one, which can take a few minutes. You can put the old one back.
- **Settings folder**: Surreal writes Engine.ini, Game.ini, Input.ini and DeviceProfiles.ini there.
- **Restore** takes every Surreal line out, unlocks the files and removes the in-game check.

### Control Flow Guard

1. Press Open Windows Security.
2. Click App & browser control, then Exploit protection settings near the bottom.
3. Click the Program settings tab, then Add program to customize > Choose exact file path.
4. Paste the game's path into the File name box and click Open. Copy game path puts it on the clipboard.
5. Scroll to Control flow guard (CFG). Tick Override system settings and switch it Off.
6. Click Apply. If Windows asks for permission, click Yes. Restart the game if it was running.

Only this game is affected. To undo: Program settings > click the game > Remove.

## Advanced

One setting per line. Your lines come after Surreal's and win over them.

| Line | What it does |
|---|---|
| `r.Name=1` or `r.Name 1` | A console variable, written to Engine.ini under `[SystemSettings]` |
| `[Engine:/Script/Engine.RendererSettings]r.Name=1` | Another file and section |
| `[Section]` on its own | Changes the section for the lines after it |
| `^r.Name=1` | A value that's only read when the game starts |
| `{500-}r.Name=1` | Only for Unreal Engine 5.0 and newer |

In Unity games each line is `key=value` for `boot.config`, for example `job-worker-count=6`. Start-up options start with `[Args]`, for example `[Args]-force-d3d11`. In Frostbite games each line is a console command, for example `GameTime.MaxVariableFps 90`. Ishimura Patch settings name their section: `[Ishimura:Fix]Suballocate=0`.

**Launch options** are used when you press Play in Surreal. `-dx12` forces DirectX 12, which ray tracing needs. Steam adds its own launch options as well and asks once to confirm Surreal's. To start from Steam instead, copy them into Steam: right-click the game > Properties > Launch Options. Restore can't remove those, so delete them there.

## Settings

Settings > **Text size** slider (five stops: 70%, 85%, 100%, 125% and 150%, with 100% in the middle) sets the size of everything in Surreal. Surreal always opens maximized, on the screen you left it on, and everything grows with the screen. When it isn't maximized, the text size also sets the window's size. Dragging the window wider or narrower, or the grip in its bottom-right corner, makes everything larger or smaller until Surreal closes; height only shows more or less. **Window size > Reset** takes the window out of maximized and back to its usual size.

**Settings backup**: everything Surreal keeps is in the `Data` folder next to it. The one exception is optional: on first run Surreal asks whether to keep a backup of your settings in `%APPDATA%\Surreal Settings` (or in a `Surreal Settings` folder it makes inside a folder you choose). That copy survives deleting the Surreal folder, and a new copy of Surreal can restore it. If an earlier backup is already there, Surreal moves it into a `Previous` folder instead of writing over it. You can change this later here.

## Updates

**Check for updates**, at the bottom left, looks for a newer version on the `builds` branch of Surreal's GitHub repository. Surreal also looks by itself about 10 seconds after it opens, at most once a day. Turn that off with Settings > About > **Check at startup**. When there is a newer version, the button says so, for example "Update to 2.0.0". Nothing is downloaded until you press it: Surreal then shows the version and what's new, with **Install update** and **Not now**. Installing downloads the portable zip, checks it against its published SHA-256 checksum, backs up your settings to `Data\settings.pre-update`, replaces Surreal's files and restarts. If anything fails, the current version stays as it was.

Surreal's repository is public, so checking needs no account or sign-in. GitHub's API allows 60 requests an hour from one internet address, which people on the same VPN or office network share. Past that, Surreal gets the update from GitHub's plain file address, which can be about 5 minutes behind.

## Uninstall

Settings > Uninstall Surreal, or run `Surreal.exe --uninstall`. You choose to keep your settings (copied to the backup folder) or delete everything. Surreal takes its lines out of every game it changed (including Unity's `boot.config`, Frostbite's `user.cfg` and Ishimura Patch's settings, and switches the patch's loader back if Surreal renamed it), unlocks those files, removes the in-game check from games, deletes its own files and removes itself. A shader cache moved by Rebuild shader cache is deleted with Surreal's Data folder; the game has already built a new one. It never deletes the folder you unzipped into, or its `Data` folder, while there are files of other programs or your own in them. If a game's files can't be put back (for example because they're locked), Surreal says which ones and keeps its Data folder, which has the original lines and backups.

## What Surreal changes

Everything Surreal writes outside its folder, and what it downloads into it:

| What | Where | When | Removed by |
|---|---|---|---|
| Settings lines between `; >>> Surreal` markers | Each game's `Saved\Config\<Windows\|WindowsNoEditor\|WinGDK>\Engine.ini`, `Game.ini`, `Input.ini`, `DeviceProfiles.ini` | When you press Apply | Restore, the Off preset, or uninstall |
| Read-only flag on those files | Same files | Apply with Lock on | Same |
| Your own lines switched off (`;Surreal-mine-off: ` in front) or your saved copy put back | The same files, plus `Scalability.ini` | Only when you switch in My setup | Switching to My setup, Restore, or uninstall |
| Changed lines (originals recorded in `Data\Games`) | Unity: `<Game>_Data\boot.config`. Frostbite: `user.cfg` next to the game. Dead Space: `ishimurapatch.ini` | When you press Apply | Restore, the Off preset, or uninstall |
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

Lines changed in Unity, Frostbite and Dead Space files are recorded with what they were before, so Restore and uninstall put the files back exactly.

### Administrator rights

Surreal runs without them. Three buttons ask Windows for permission: the stutter check, because reading frame timing needs it, SCSKiller's driver cache size, and Open UUU, which reaches into a running game. Everything else works without them.

## Limits

- A game built without ray tracing can't gain it from outside. Surreal turns on what the game contains and says when something isn't there.
- Games with anti-cheat get settings-file changes only.
- Some online games reset edited files. Verify shows when that happens.
- The stutter check needs a Windows permission prompt each time, and only measures while the game is in front.
- Frostbite games can't report settings back; the proof test shows whether a game reads `user.cfg`. Unity start-up options only apply when Surreal starts the game. A game update can replace `boot.config` or `user.cfg`; Surreal notices and asks you to apply again.
