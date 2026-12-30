# Surreal guide

What each tab does, with the details that don't fit in the app. The Guide link at the top right of every tab opens its section here.

## Overview

Pick a preset, then press Apply. Surreal backs up the game's settings files, writes the new lines and tells you after the next game session whether the game used them.

- **Off**: Surreal changes nothing, and the game runs as it shipped. Use it to compare or to start over. It takes the in-game check out too, and the next preset you pick brings it back. The HDR switch and start-up options stay as you set them.
- **Fixes only**: stutter fixes, and the effects most people turn off.
- **Least stutter**: stutter fixes picked for your PC. Upgrades that cost frame rate stay off.
- **Recommended**: fixes plus the quality and lighting upgrades worth their cost on a modern PC.
- **Max quality**: everything at its highest.

The other tabs show the preset in use at the top. **Change preset** opens the same list there.

Drag a tab left or right to move it. The smaller tabs under Performance, Graphics and More move the same way. Right-click a tab for Move left, Move right and Usual order.

"How settings reach the game" lists up to three layers. The settings file beats the game's presets. The second layer (DeviceProfiles.ini) ranks above it. The in-game check sets values inside the running game, where not even the game's menu can win.

## My setup

For games you've already tuned by hand or with another tool. **Save my setup** copies the settings files as they are and changes nothing in the game. After that you can switch between the game's own settings, yours and Surreal's, and compare them line by line. Lines you switch off stay in the file, so nothing is lost. Mods and DLL files aren't touched.

"Add to Surreal" puts your lines after Surreal's own, so yours win.

## Stutter

- **Shader compilation**: Unreal games often stop for a moment to compile a shader the first time something appears. These settings move that work into loading. **SCSKiller**, a separate free app by BlueHeisenberg, goes further and compiles shaders into your driver's cache before you play. Run it again after a game or driver update.
- **Shader preparation while loading** needs Unreal Engine 5.1 or newer.
- **Spread ray-tracing work** comes from the 21 Sacraments Patch for Silent Hill 2.
- **Background loading thread** is always on in Unreal Engine 5, so it's only listed for older games.
- **Memory clean-up timing** also skips the forced clean-up after each streamed area.
- **Graphics memory swapping** comes from the Ishimura Patch for Dead Space. The engine normally moves graphics memory on and off the card while you play. With this off, a game that runs out of graphics memory can crash.
- **Bring in new areas in smaller steps** is part of Least stutter.
- **Camera and animation stutter** (Star Wars Jedi: Survivor) turns on hidden interpolated rendering that Digital Foundry found. It raises frame rates by up to a fifth, but makes stutter worse on cards with less than 12 GB.

### Unity

- **Use more processor cores for drawing** turns on Unity's graphics jobs. Some games crash or hold their frame rate down with it.
- **Graphics mode**: DirectX 11 is often the smoothest in Unity games. A game that doesn't include the one you pick starts with its usual one.

### Frostbite and Dead Space

- **Frames prepared ahead** is how many frames the processor gets ready before the graphics card shows them. Dead Space players set 3 in NVIDIA's settings to even out stutter, so presets use 3 for that game.
- **Memory packing** is the Ishimura Patch's main fix. It packs small graphics memory requests together. Its author reports crashes on cards with 8 to 12 GB, so presets turn it off there.
- **Below refresh** caps the frame rate 3 under your screen's refresh rate, which keeps G-Sync and FreeSync working.
- **Show frame-time graph** also tells you whether the game reads Surreal's file: if it appears, it does.

## Clarity

Turning depth of field off also removes it from cutscenes. If distant characters look choppy, set Animation at a distance to Full rate.

## Quality

- **Shadow detail, Lower** saves graphics memory. Least stutter uses it on cards with less than 8 GB.
- **View distance, Nearer** gives the processor less to do. Least stutter uses it with up to 4 cores.
- **Grass and trees far away** is made for Dead Island 2. It's used instead of View distance and Model detail, and leaves fire, gas and other effects alone.
- **Above the game's highest preset** replaces the game's own menu settings for the same things.

## Upscaler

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
- **Add modern lighting to this game** works best when the game has ray tracing built in. Without it, the result depends on how the game was made.
- "Not checked in this game yet" goes away after one start with the in-game check on.

## HDR

Turn on Windows HDR before the game starts. A game or mod that starts without it stays in SDR until the next start. If the game has its own HDR setting, turn that on too, in the game. Surreal doesn't change it.

**Turn on for this game** switches Windows HDR on when you press Play in Surreal and waits for the screen before starting the game. It goes off again about 10 seconds after the game closes, so a game that restarts itself keeps it, unless it was on before. If you start the game from Steam or another launcher, Surreal can't switch it in time. If you close Surreal while playing, HDR goes off the next time you open it. The experimental label is there because screens differ: if yours doesn't switch, `Data\Logs\surreal.log` says what Windows answered.

**Colors dull after HDR?** If "Automatically manage color for apps" is on in Windows' display settings, Windows can stop using it when HDR goes off, while still showing it as on. Surreal switches it off and on again after it turns HDR off. If HDR went off some other way, press **Fix colors**. Needs Windows 11 24H2 or later.

RenoDX is a free mod that adds or improves HDR. Its page for each game says whether the game's own HDR should be on or off.

## Improvements

These are your own choices: they never change the preset, and they stay when you switch presets.

- **Intro videos** skips the logos at startup. Dead Island 2 ignores the usual setting, so there Surreal renames the logo, intro and title videos in `DeadIsland\Content\Movies` and `DeadIsland\Content\DI2\Movies`. The legal and autosave screens aren't videos and still need a key press. Game's own, Restore and uninstalling Surreal name them back. If the game doesn't start afterwards, choose Game's own and Apply.
- **Ultrawide field of view** shows more at the sides on ultrawide screens. On other screens it changes nothing.

## Input lag

- **Frame-rate cap, Uncapped** removes the engine's cap and smoothing. Some games tie physics or animation to it. **Below refresh** caps at 3 under your screen's refresh rate.
- **Fullscreen mode** (Unity): exclusive fullscreen gives the game the screen to itself. Unity games remember the last mode, so to go back choose Game's own here and change it in the game's display menu.
- **Open on screen** (Unity): the numbers usually follow Windows' display order (Settings > System > Display > Identify).
- **Triple buffering** (Frostbite) adds a frame of input lag with V-Sync on. With V-Sync off it changes nothing.

## Verify

- **In-game check** loads UE4SS and Surreal's small mod into the game. They set every value at the highest priority, read it back and set it again if the game changes it. They also learn which lighting the game shipped with. It's never used in games with anti-cheat, because loading anything into those can get you banned.
- **Lock the settings file** makes it read-only, so a game that rewrites its settings when it closes can't drop Surreal's lines.
- **Second settings layer** ranks above the settings file.
- **Proof test** starts the game once at 25% resolution. If it looks very blurry, the game reads Surreal's settings. For Frostbite games it shows the game's own frame-rate counter instead.
- **Stutter check** uses PresentMon, Intel's free tool. Play the same route with Off and then with your settings to compare. A stutter is a frame that takes at least 2.5 times as long as the ones around it. A freeze takes over 33 ms, long enough to see. Windows asks for permission each time, because reading frame timing needs administrator rights.

## Tools

- **Universal Unreal Engine Unlocker (UUU)** is an app by Otis_Inf. Version 3 is free and covers Unreal Engine 4.15 to 4.26. Newer versions are paid, on Otis_Inf's Patreon. Start the game, open UUU and inject. Press Copy commands in Surreal and paste them into UUU's console. In a version with Dump CVars, press it next, so Surreal can check the values and list settings the developers hid.
- **Ishimura Patch** is a free fix for Dead Space by lukeman3000, installed from its own page. EA app copies need another loader name, which Surreal can switch for you.
- **Control Flow Guard** is a Windows protection. Some players report less stutter in Frostbite games on DirectX 12 with it off for that game. It makes that one game less protected, and Surreal doesn't change it for you.
- **REFramework** is a free mod framework by praydog. Download the build for your game.
- **Rebuild shader cache** (RE Engine) moves the game's cache into Surreal's backups. The next start builds a new one, which can take a few minutes. You can put the old one back.
- **Settings folder**: Surreal writes Engine.ini, Game.ini, Input.ini and DeviceProfiles.ini there.
- **Restore** takes every Surreal line out, unlocks the files and removes the in-game check.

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

## Updates

**Check for updates**, at the bottom left, asks GitHub for a newer version. Surreal also asks by itself about 10 seconds after it opens, at most once a day. Settings > About > **Check at startup** turns that off.

When there is a newer version, the button says so. Press it to read what changed and install it. Nothing is downloaded before that, and your settings are kept.
