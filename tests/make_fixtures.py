# Builds fake Unreal Engine game installs, config folders and a fake UE4SS package inside a Wine prefix,
# so Surreal's detection, apply, Live mode, verification and uninstall can be tested without real games.
# Usage: python3 make_fixtures.py <WINEPREFIX>
import getpass, os, sys, shutil, struct
pfx = sys.argv[1]
c = os.path.join(pfx, "drive_c")
user = os.path.join(c, "users", os.environ.get("WUSER", getpass.getuser()))
local = os.path.join(user, "AppData", "Local")
games = os.path.join(c, "Games")
shutil.rmtree(games, ignore_errors=True)

def w(path, data, mode="wb"):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, mode) as f: f.write(data)

def exe(path, build, names=()):   # names: settings and help texts in the program, as Unreal compiles them in
    body = b"MZ" + b"\0" * 4000
    if build: body += build.encode("utf-16-le") + b"\0\0"
    for n in names: body += n.encode("utf-16-le") + b"\0\0"
    body += b"\0" * 2000
    w(path, body)

# 1. UE5.3, Steam-like layout, existing UTF-16 Engine.ini with a conflicting key and another section after it
root = os.path.join(games, "Hellblade2")
exe(os.path.join(root, "Hellblade2", "Binaries", "Win64", "Hellblade2-Win64-Shipping.exe"), "++UE5+Release-5.3-CL-29314046",
    ["r.ScreenPercentage", "r.NGX.DLSS.Enable", "r.NGX.DLSS.Quality", "r.NGX.DLSS.Preset", " 11: Force preset K\n 12: Force preset L\n 13: Force preset M", "r.FidelityFX.FSR3.Enabled", "r.XeSS.Enabled", "4: Ultra Quality 5: Ultra Quality Plus 6: Anti-Aliasing"])
w(os.path.join(root, "Hellblade2", "Content", "Paks", "pakchunk0-Windows.utoc"), b"-==--==--==--==-" + bytes([5]) + b"\0" * 64)
w(os.path.join(root, "Hellblade2.exe"), b"MZ")
cfg = os.path.join(local, "Hellblade2", "Saved", "Config", "Windows")
w(os.path.join(cfg, "GameUserSettings.ini"), b"[ScalabilityGroups]\r\nsg.ShadowQuality=3\r\n")
eng = "[SystemSettings]\r\nr.SceneColorFringeQuality=1\r\nr.Custom.UserKey=7\r\n\r\n[Core.System]\r\nPaths=../../../Engine/Content\r\n\r\n[SystemSettings]\r\nr.Tonemapper.Sharpen=2\r\n\r\n[/Script/Engine.Engine]\r\nbSmoothFrameRate=True\r\n"
w(os.path.join(cfg, "Engine.ini"), b"\xff\xfe" + eng.encode("utf-16-le"))
w(os.path.join(cfg, "Engine.original.ini"), b"\xff\xfe" + eng.encode("utf-16-le"))

# 2. UE4.27, WindowsNoEditor, no Engine.ini yet
root = os.path.join(games, "High On Life")
exe(os.path.join(root, "Oregon", "Binaries", "Win64", "Oregon-Win64-Shipping.exe"), "++UE4+Release-4.27-CL-0")
os.makedirs(os.path.join(root, "Oregon", "Content", "Paks"), exist_ok=True)
w(os.path.join(local, "Oregon", "Saved", "Config", "WindowsNoEditor", "GameUserSettings.ini"), b"[/Script/Engine.GameUserSettings]\r\nbUseVSync=False\r\n")
w(os.path.join(local, "Oregon", "Saved", "Logs", "Oregon.log"), b"")

# 3. Old UE4 without a build string: version from the pak footer; config folder not created yet
root = os.path.join(games, "FF7R")
exe(os.path.join(root, "End", "Binaries", "Win64", "ff7remake_.exe"), None)
pak = b"\0" * 300 + struct.pack("<IIQQ", 0x5A6F12E1, 3, 0, 0) + b"\0" * 20
w(os.path.join(root, "End", "Content", "Paks", "end-WindowsNoEditor.pak"), pak)

# 4. UE5.1 with Easy Anti-Cheat
root = os.path.join(games, "Arena")
exe(os.path.join(root, "Arena", "Binaries", "Win64", "Arena-Win64-Shipping.exe"), "++UE5+Release-5.1")
os.makedirs(os.path.join(root, "Arena", "Content", "Paks"), exist_ok=True)
w(os.path.join(root, "EasyAntiCheat", "Settings.json"), b"{}")
w(os.path.join(local, "Arena", "Saved", "Config", "Windows", "GameUserSettings.ini"), b"[x]\r\n")

# 5. Star Wars Jedi: Survivor-like: UE4.26 project SwGame, ships DLSS with Ray Reconstruction in a plugin folder
root = os.path.join(games, "Jedi")
exe(os.path.join(root, "SwGame", "Binaries", "Win64", "JediSurvivor.exe"), "++UE4+Release-4.26",
    ["r.ScreenPercentage", "r.NGX.DLSS.Enable", "r.NGX.DLSS.Quality", "Mode\n -2: Ultra Performance\n -1: Performance", "r.NGX.DLSS.DLAA.Enable", "r.FidelityFX.FSR3.Enabled", "r.FidelityFX.FSR2.Enabled",
     "r.XeSS.Enabled", "0: Performance 1: Balanced 2: Quality 3: Ultra Quality"])
os.makedirs(os.path.join(root, "SwGame", "Content", "Paks"), exist_ok=True)
dl = os.path.join(root, "Engine", "Plugins", "Runtime", "Nvidia", "DLSS", "Binaries", "ThirdParty", "Win64")
w(os.path.join(dl, "nvngx_dlss.dll"), b"MZ fake")
w(os.path.join(dl, "nvngx_dlssd.dll"), b"MZ fake")
w(os.path.join(root, "SwGame", "Binaries", "Win64", "amd_fidelityfx_dx12.dll"), b"MZ fake")
w(os.path.join(local, "SwGame", "Saved", "Config", "Windows", "GameUserSettings.ini"), b"[x]\r\n")

# 5b. Dead Island 2-like: UE4.25 project DeadIsland
root = os.path.join(games, "DeadIsland2")
exe(os.path.join(root, "DeadIsland", "Binaries", "Win64", "DeadIsland-Win64-Shipping.exe"), "++UE4+Release-4.25", ["r.ScreenPercentage", "r.FidelityFX.FSR2.Enabled", "r.NGX.DLSS.EnableOther"])
os.makedirs(os.path.join(root, "DeadIsland", "Content", "Paks"), exist_ok=True)
w(os.path.join(local, "DeadIsland", "Saved", "Config", "WindowsNoEditor", "GameUserSettings.ini"), b"[x]\r\n")

for m in ("BootAMDLogo", "BootLogo", "BootLogo_4K", "BootLoop"): w(os.path.join(root, "DeadIsland", "Content", "Movies", m + ".mp4"), m.encode())
for m in ("Intro", "Intro_4K", "DeadIsland_Titles", "DeadIsland_Titles_4K"): w(os.path.join(root, "DeadIsland", "Content", "DI2", "Movies", m + ".mp4"), m.encode())

# 5c. The same engine and upscaler in a game that listens to them
root = os.path.join(games, "Frozen")
exe(os.path.join(root, "FrozenZone", "Binaries", "Win64", "FrozenZone-Win64-Shipping.exe"), "++UE4+Release-4.25", ["r.ScreenPercentage", "r.FidelityFX.FSR2.Enabled", "r.NGX.DLSS.EnableOther"])
os.makedirs(os.path.join(root, "FrozenZone", "Content", "Paks"), exist_ok=True)
w(os.path.join(local, "FrozenZone", "Saved", "Config", "WindowsNoEditor", "GameUserSettings.ini"), b"[x]\r\n")

# 6. Unity 2022.3 (IL2CPP) with an existing boot.config
root = os.path.join(games, "Valley")
w(os.path.join(root, "Valley.exe"), b"MZ" + b"\0" * 5000)
w(os.path.join(root, "UnityPlayer.dll"), b"MZ fake")
w(os.path.join(root, "GameAssembly.dll"), b"MZ fake")
w(os.path.join(root, "UnityCrashHandler64.exe"), b"MZ" + b"\0" * 9000)
w(os.path.join(root, "Valley_Data", "globalgamemanagers"), b"\0" * 20 + b"\x16\0\0\0" + b"\0" * 24 + b"2022.3.20f1\0" + b"\0" * 200)
w(os.path.join(root, "Valley_Data", "app.info"), b"Pine Studio\nValley Days")
w(os.path.join(root, "Valley_Data", "boot.config"), b"gfx-enable-gfx-jobs=0\nwait-for-native-debugger=0\nhdr-display-enabled=0\n")
w(os.path.join(root, "Valley_Data", "boot.original"), b"gfx-enable-gfx-jobs=0\nwait-for-native-debugger=0\nhdr-display-enabled=0\n")

# 7. Unity 2018.4 (Mono), version only in mainData
root = os.path.join(games, "Retro")
w(os.path.join(root, "Retro.exe"), b"MZ" + b"\0" * 3000)
w(os.path.join(root, "Retro_Data", "mainData"), b"\0" * 18 + b"2018.4.36f1\0" + b"\0" * 100)
os.makedirs(os.path.join(root, "Retro_Data", "Managed"), exist_ok=True)

# 8. Dead Space (2023): Frostbite with Ishimura Patch installed, no user.cfg yet
root = os.path.join(games, "Dead Space")
w(os.path.join(root, "Dead Space.exe"), b"MZ" + b"\0" * 8000)
w(os.path.join(root, "Data", "initfs_Win32"), b"fake")
w(os.path.join(root, "ishimurapatch.asi"), b"MZ fake")
w(os.path.join(root, "winmm.dll"), b"MZ fake loader")
ini = b"[Fix]\r\nSuballocate=1\r\nToggleKey=F9\r\nRaiseCopyQueue=1\r\n\r\n[FrameRate]\r\nMaxFps=0\r\n\r\n[Advanced]\r\nLogging=2\r\nHitchMs=20\r\n"
w(os.path.join(root, "ishimurapatch.ini"), ini)
w(os.path.join(root, "ishimurapatch.original"), ini)

# 9. Another Frostbite game with its own user.cfg
root = os.path.join(games, "Battlefield")
w(os.path.join(root, "bf1.exe"), b"MZ" + b"\0" * 6000)
w(os.path.join(root, "Data", "layout.toc"), b"fake")
os.makedirs(os.path.join(root, "Data", "Win32"), exist_ok=True)
cfgtxt = b"RenderDevice.RenderAheadLimit 2\r\nPerfOverlay.DrawFps 0\r\n"
w(os.path.join(root, "user.cfg"), cfgtxt)
w(os.path.join(root, "user.original"), cfgtxt)

# 10. RE Engine with REFramework and a shader cache
root = os.path.join(games, "RE4")
w(os.path.join(root, "re4.exe"), b"MZ" + b"\0" * 7000)
w(os.path.join(root, "re_chunk_000.pak"), b"fake")
w(os.path.join(root, "shader.cache2"), b"cache" * 100)
w(os.path.join(root, "dinput8.dll"), b"MZ fake")
os.makedirs(os.path.join(root, "reframework", "plugins"), exist_ok=True)

# 11. Any other game
root = os.path.join(games, "Indie")
w(os.path.join(root, "indie.exe"), b"MZ" + b"\0" * 2000)

# Fake UE4SS v4 package, already unpacked in the place Surreal caches it (Wine has no tar.exe)
def ue4ss(dst):
    shutil.rmtree(dst, ignore_errors=True)
    w(os.path.join(dst, "dwmapi.dll"), b"MZ fake proxy")
    u = os.path.join(dst, "ue4ss")
    w(os.path.join(u, "UE4SS.dll"), b"MZ fake ue4ss")
    w(os.path.join(u, "UE4SS-settings.ini"), b"[General]\r\nEnableHotReloadSystem = 1\r\n[Debug]\r\nConsoleEnabled = 1\r\nGuiConsoleEnabled = 1\r\nGuiConsoleVisible = 1\r\n")
    w(os.path.join(u, "Mods", "mods.txt"), b"CheatManagerEnablerMod : 1\r\nConsoleEnablerMod : 1\r\nBPModLoaderMod : 1\r\n\r\n; Built-in keybinds, do not move up!\r\nKeybinds : 1\r\n")
    for m in ["shared/UEHelpers/UEHelpers.lua", "ConsoleEnablerMod/Scripts/main.lua", "BPModLoaderMod/Scripts/main.lua", "Keybinds/Scripts/main.lua", "CheatManagerEnablerMod/Scripts/main.lua"]:
        w(os.path.join(u, "Mods", *m.split("/")), b"-- fake")
data = sys.argv[2] if len(sys.argv) > 2 else None
if data:
    ue4ss(os.path.join(data, "Cache", "UE4SS", "v4.0.0"))
    w(os.path.join(data, "Cache", "UE4SS", "v4.0.0.ok"), b"251ad0d1381a241750e036f5918cbf2b5d7ec58ebc608cb2dd09d459d0c81e45")   # Surreal's note that it checked and unpacked it
print("fixtures ok")
