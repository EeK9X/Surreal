# Upscaling choices, the Least stutter preset and Windows HDR, under Wine with a stand-in for the PC's hardware and screen.
# Usage: python3 tests/test_presets.py <wine runner script> <WINEPREFIX> <path to Surreal.exe>
import getpass, os, re, shutil, subprocess, sys, tempfile, time

W, PFX, EXE = sys.argv[1:4]
C = os.path.join(PFX, "drive_c")
APP = os.path.join(C, "surreal-presets")
LOCAL = os.path.join(C, "users", getpass.getuser(), "AppData", "Local")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1
def run(*args, **env):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "90", W, os.path.join(APP, "Surreal.exe"), *args, "--out", r"C:\surreal-presets\o.txt"], cwd=APP, env={**os.environ, **env},
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""
def add(p): return run("--add", p).split()[1]
def lines(g, *args, **env): return {l.split("|")[2] for l in run("--entries", g, *args, **env).splitlines() if l.count("|") >= 3}
def dll(path, version):   # a DLL with only a version number
    with tempfile.TemporaryDirectory() as d:
        v = version.replace(".", ",")
        open(os.path.join(d, "v.rc"), "w").write("1 VERSIONINFO\nFILEVERSION %s\nPRODUCTVERSION %s\nBEGIN\nEND\n" % (v, v))
        open(os.path.join(d, "v.c"), "w").write("int DllMainCRTStartup(void) { return 1; }\n")
        subprocess.run(["x86_64-w64-mingw32-windres", "v.rc", "-O", "coff", "-o", "v.o"], cwd=d, check=True)
        subprocess.run(["x86_64-w64-mingw32-gcc", "-shared", "-nostdlib", "-s", "-o", path, "v.c", "v.o"], cwd=d, check=True)

shutil.rmtree(APP, ignore_errors=True); os.makedirs(APP); shutil.copy(EXE, APP)
for p in ["Hellblade2", "Oregon", "Arena", "End", "SwGame", "DeadIsland", "FrozenZone"]: shutil.rmtree(os.path.join(LOCAL, p), ignore_errors=True)
subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "make_fixtures.py"), PFX, os.path.join(APP, "Data")], check=True, stdout=subprocess.DEVNULL)
os.environ.update(SURREAL_TEST_GPU="24564|NVIDIA GeForce RTX 4090", SURREAL_TEST_PC="65536|16", SURREAL_TEST_HZ="144")
HB, JD, DI, FZ, HOL = add(r"C:\Games\Hellblade2"), add(r"C:\Games\Jedi"), add(r"C:\Games\DeadIsland2"), add(r"C:\Games\Frozen"), add(r"C:\Games\High On Life")
hbdll = os.path.join(C, "Games", "Hellblade2", "Hellblade2", "Binaries", "Win64", "nvngx_dlss.dll")

# ---- upscaler
e = lines(FZ, "--profile", "3")
check(not any("Enabled=" in l and "FSR" in l or "QualityMode" in l or "ScreenPercentage" in l for l in e), "Max quality leaves the upscaler alone until one is picked")
e = lines(FZ, "--profile", "3", "--pick", "upscaler=2,upscalemode=2")
check({"r.FidelityFX.FSR2.Enabled=1", "r.FidelityFX.FSR2.QualityMode=1"} <= e and "r.ViewDistanceScale=3" in e, "Max quality with FSR 2 Quality")
check(not any("DLSS.Enable" in l or "XeSS" in l or "FSR3.E" in l or "ScreenPercentage" in l for l in e), "only settings the game has are written, and a longer name isn't taken for a shorter one")
check(" profile 3" in run("--entries", FZ, "--profile", "3", "--pick", "upscaler=2,upscalemode=2"), "Max quality is still Max quality with an upscaler picked")
check(" profile 4" in run("--entries", FZ, "--profile", "0", "--pick", "upscaler=2"), "Game's own with an upscaler picked isn't Game's own")
e = lines(FZ, "--profile", "2", "--pick", "upscaler=1,upscalemode=1,dlssmodel=1")
check(not any("DLSS.E" in l or "QualityMode" in l or "Preset" in l for l in e), "DLSS and Native aren't offered where the game has only FSR 2")
e = lines(JD, "--profile", "2", "--pick", "upscaler=1,upscalemode=2")
check({"r.NGX.DLSS.Enable=1", "r.FidelityFX.FSR3.Enabled=0", "r.FidelityFX.FSR2.Enabled=0", "r.XeSS.Enabled=0"} <= e, "DLSS turns every other upscaler off")
check({"r.NGX.DLSS.Quality=1", "r.NGX.DLSS.DLAA.Enable=0"} <= e and not any("XeSS.Quality" in l for l in e), "Unreal 4: DLSS's own numbers, and none for an XeSS that counts the old way")
e = lines(JD, "--profile", "2", "--pick", "upscaler=2,upscalemode=5")
check({"r.FidelityFX.FSR3.Enabled=1", "r.FidelityFX.FSR2.Enabled=0", "r.NGX.DLSS.Enable=0", "r.NGX.DLSS.Quality=-2"} <= e, "with two FSR versions, only the newest goes on")
check("r.NGX.DLSS.DLAA.Enable=1" in lines(JD, "--profile", "2", "--pick", "upscalemode=1"), "Unreal 4: Native is DLAA")
e = lines(JD, "--profile", "2", "--pick", "upscaler=1", SURREAL_TEST_GPU="16384|AMD Radeon RX 7900 XT")
check("r.NGX.DLSS.Enable=1" not in e, "DLSS isn't offered without an RTX card")
dll(hbdll, "310.2.1.0")
e = lines(HB, "--profile", "2", "--pick", "upscaler=1,upscalemode=4,dlssmodel=1")
check({"r.NGX.DLSS.Enable=1", "r.AntiAliasingMethod=4", "r.ScreenPercentage=50", "r.NGX.DLSS.Preset=11", "r.XeSS.Quality=2"} <= e and not any("DLSS.Quality" in l for l in e), "Unreal 5: the screen percentage sets DLSS's mode, model K")
check(not any("Preset" in l for l in lines(HB, "--profile", "2", "--pick", "dlssmodel=3")), "model M isn't offered with a DLSS file that doesn't have it")
dll(hbdll, "310.5.0.0")
check("r.NGX.DLSS.Preset=13" in lines(HB, "--profile", "2", "--pick", "dlssmodel=3"), "model M with DLSS 310.5")
e = lines(HB, "--profile", "2", "--pick", "upscaler=4")
check({"r.NGX.DLSS.Enable=0", "r.FidelityFX.FSR3.Enabled=0", "r.XeSS.Enabled=0", "r.AntiAliasingMethod=4"} <= e, "Unreal's own upscaler turns the others off")
check(not any("AntiAliasingMethod" in l for l in lines(HOL, "--profile", "2", "--pick", "upscaler=2")), "a program Surreal can't read gets no upscaler settings")
lines(FZ, "--profile", "3", "--pick", "upscaler=2,upscalemode=3")
e = run("--entries", FZ, "--switch-profile", "5")
check("r.FidelityFX.FSR2.QualityMode=2" in e and "r.ViewDistanceScale" not in e and " profile 5" in e, "switching presets keeps the upscaler and changes the rest")
check("count 0 " in run("--entries", FZ, "--switch-profile", "0"), "Game's own clears the upscaler too")
run("--apply", FZ, "--profile", "3", "--pick", "upscaler=2")
ini = os.path.join(LOCAL, "FrozenZone", "Saved", "Config", "WindowsNoEditor", "Engine.ini")
check("r.FidelityFX.FSR2.Enabled=1" in open(ini, encoding="utf-8", errors="ignore").read(), "Apply writes the upscaler")
# A program that opens but can't be read, as during an update: the saved upscaler stays, in the game and in Surreal.
exe = os.path.join(C, "Games", "Frozen", "FrozenZone", "Binaries", "Win64", "FrozenZone-Win64-Shipping.exe")
os.rename(exe, exe + ".bak"); os.symlink("/proc/self/mem", exe)
o = run("--apply", FZ)
check("can't read this game's program" in o and "r.FidelityFX.FSR2.Enabled=1" in open(ini, encoding="utf-8", errors="ignore").read(), "a program that can't be read now: Apply stops instead of dropping the upscaler")
run("--entries", FZ, "--set-pick", "mblur=1")
os.remove(exe); os.rename(exe + ".bak", exe)
check("r.FidelityFX.FSR2.Enabled=1" in lines(FZ), "changing another setting meanwhile keeps the upscaler")

# ---- Least stutter
e = lines(HB, "--profile", "5")
check({"r.PSOPrecaching=1", "s.LevelStreamingActorsUpdateTimeLimit=2", "gc.TimeBetweenPurgingPendingKillObjects=90", "t.MaxFPS=141", "r.Streaming.PoolSize=6144"} <= e, "strong PC: every stutter fix and a cap under 144 Hz")
check(not any(l.startswith(("r.Shadow.Max", "r.ViewDistanceScale", "sg.", "r.Lumen", "RHI.MaximumFrameLatency")) for l in e), "strong PC: no upgrades that cost frame rate, no shorter frame queue")
check(" profile 5" in run("--entries", HB, "--profile", "5"), "Least stutter is recognized and saved")
e = lines(HB, "--profile", "5", SURREAL_TEST_GPU="6144|NVIDIA GeForce RTX 2060", SURREAL_TEST_PC="8192|4", SURREAL_TEST_HZ="60")
check({"r.Shadow.MaxCSMResolution=1024", "r.ViewDistanceScale=0.8", "r.Streaming.PoolSize=1536"} <= e, "small PC: less for the graphics memory and the processor")
check(not any(l.startswith(("t.MaxFPS", "gc.", "r.CreateShadersOnLoad")) for l in e), "small PC: nothing that needs more memory, and no cap at 60 Hz")
gus = os.path.join(LOCAL, "DeadIsland", "Saved", "Config", "WindowsNoEditor", "GameUserSettings.ini")
def menu(cap, hdr): open(gus, "w").write("[ScalabilityGroups]\nsg.ShadowQuality=4\n[/Script/DeadIsland.DIGameUserSettings]\nFrameRateLimit=%s\nbUseHDRDisplayOutput=%s\n" % (cap, hdr))
menu("60.000000", "True")
check(not any(l.startswith("t.MaxFPS") for l in lines(DI, "--profile", "5")), "a lower cap from the game's menu stays, also in the game's own section")
menu("0.000000", "False")
check("t.MaxFPS=141" in lines(DI, "--profile", "5"), "no cap in the menu: Surreal's")

# ---- the game's own menu wins over files, so Apply offers to hold an upscaler inside the game
o = run("--shot", r"C:\surreal-presets\s.png", "--game", JD, "--profile", "0", "--pick", "upscaler=2,upscalemode=2", "--dialog", "apply")
check("dialog Turn on the in-game check too?" in o and "menu" in o, "Apply with an upscaler picked offers the in-game check")
def held(folder):
    f = [os.path.join(d, "list.txt") for d, _, f in os.walk(os.path.join(C, "Games", folder)) if "list.txt" in f]
    return open(f[0]).read() if f else ""
run("--apply", JD, "--profile", "3", "--pick", "upscaler=2,upscalemode=2", "--live", "1")
check("S\tr.FidelityFX.FSR3.Enabled\t1" in held("Jedi") and "S\tr.FidelityFX.FSR3.QualityMode\t1" in held("Jedi"), "the in-game check holds the upscaler and its quality")
run("--restore", JD)
o = run("--shot", r"C:\surreal-presets\s.png", "--game", DI, "--profile", "3", "--pick", "upscaler=2,upscalemode=2", "--dialog", "apply")
run("--apply", DI, "--profile", "3", "--pick", "upscaler=2,upscalemode=2", "--live", "1")
check("in-game check too" not in o and not held("DeadIsland2"), "Dead Island 2, which the helper crashes, never gets it")
check(not any("FSR2.Enabled" in l or "QualityMode" in l for l in lines(DI, "--profile", "3", "--pick", "upscaler=2,upscalemode=2")), "an upscaler isn't offered in Dead Island 2, whose menu always wins")
run("--restore", DI)

# ---- DLSSX, with a stand-in that answers like version 2.8.3
fake = os.path.join(APP, "DLSSX.exe"); here = os.path.dirname(os.path.abspath(__file__))
subprocess.run(["x86_64-w64-mingw32-windres", os.path.join(here, "fake_dlssx.rc"), "-O", "coff", "-o", fake + ".o"], check=True)
subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-s", "-municode", "-o", fake, os.path.join(here, "fake_dlssx.c"), fake + ".o"], check=True)
def dx(do): return run("--dlssx", JD, "--do", do)
def calls(): p = os.path.join(APP, "dlssx-calls.txt"); return open(p).read() if os.path.exists(p) else ""
check("no DLSSX" in dx("look") and not calls(), "DLSSX isn't run until it's been picked")
with open(os.path.join(APP, "Data", "Surreal.ini"), "a", encoding=("utf-16-le" if b"\0" in open(os.path.join(APP, "Data", "Surreal.ini"), "rb").read() else "utf-8")) as f: f.write("\n[Tools]\nDLSSX=C:\\surreal-presets\\DLSSX.exe\n")
check("preset=Default scale=Default dll=game originals=0 blocked=0 old=0 mod=0 error=\n" in dx("look").replace("\r", ""), "DLSSX's answers are read")
check("preset=K " in dx('--driver {game} --preset "K"') and "scale=Ultra Performance " in dx('--driver {game} --scale "Ultra Performance"'), "the driver's model and quality are set through DLSSX")
check("originals=1" in dx("--swap {game}") and "originals=0" in dx("--restore {game}"), "DLSS files are updated and put back through DLSSX")
check(all(r"C:\Games\Jedi|" in l for l in calls().splitlines()), "DLSSX only gets the selected game's folder")
check(not os.path.exists(os.path.join(APP, "Data", "dlssx.log")), "its answer file is deleted")
open(os.path.join(APP, "dlssx-state.txt"), "w").write("K\nDefault\ngame\n0 1")
check("error=Can't write to the game's folder. Do it in DLSSX" in dx("--swap {game}"), "what DLSSX couldn't do is shown")

open(os.path.join(APP, "dlssx-state.txt"), "w").write("K\nDefault\ngame\n0 2")
check("blocked=1" in dx("look"), "a game DLSSX can't check for anti-cheat isn't offered new files")
os.remove(os.path.join(APP, "dlssx-state.txt"))

# A game whose own program has no DLSS, with a mod that adds it: DLSS quality in the driver does nothing there.
o = run("--dlssx", DI, "--do", "look")
check("mod=0" in o, "no DLSS files, no mod")
didll = os.path.join(C, "Games", "DeadIsland2", "DeadIsland", "Binaries", "Win64", "nvngx_dlss.dll")
had = os.path.exists(didll); open(didll, "ab").close()
check("mod=1" in run("--dlssx", DI, "--do", "look"), "DLSS that a mod brings is recognized")
if not had: os.remove(didll)

# Off means nothing of Surreal's in the game, the in-game check included.
def live(): return re.search(r"live=(\d)", run("--entries", FZ)).group(1)
run("--entries", FZ, "--profile", "2", "--live", "1"); on = live()
run("--entries", FZ, "--switch-profile", "0"); off = live()
run("--entries", FZ, "--switch-profile", "2")
check((on, off, live()) == ("1", "0", "1"), "Off turns the in-game check off, and the next preset turns it back on")

run("--entries", FZ, "--profile", "2", "--live", "1"); run("--entries", FZ, "--switch-profile", "0", "--discard"); run("--entries", FZ, "--switch-profile", "2")
check(live() == "0", "after Discard, a preset doesn't turn the in-game check on")

# ---- the proof test's resolution isn't overruled by the in-game check
HBL = os.path.join(C, "Games", "Hellblade2")
run("--apply", HB, "--profile", "2", "--pick", "upscaler=2,upscalemode=2", "--live", "1")
def scale():
    f = [os.path.join(d, "list.txt") for d, _, f in os.walk(HBL) if "list.txt" in f]
    return [l for l in open(f[0]).read().splitlines() if "r.ScreenPercentage" in l] if f else []
check(scale() and scale()[0].startswith("S\t"), "the in-game check sets the resolution")
run("--proof", "on", "--game", HB); check(scale()[0].startswith("#"), "not during the proof test")
tmp = [os.path.join(d, "list.txt.surreal-tmp") for d, _, f in os.walk(HBL) if "list.txt" in f][0]
engine = os.path.join(LOCAL, "Hellblade2", "Saved", "Config", "Windows", "Engine.ini")
run("--proof", "off", "--game", HB); os.mkdir(tmp); run("--proof", "on", "--game", HB); os.rmdir(tmp)
check(b"proof test" not in open(engine, "rb").read().replace(b"\0", b""), "a proof test that can't start leaves the settings file alone")
run("--proof", "on", "--game", HB)
run("--proof", "off", "--game", HB); check(scale()[0].startswith("S\t"), "and again afterwards")
run("--restore", HB)

# ---- Improvements
check(" profile 5" in run("--entries", FZ, "--profile", "5", "--pick", "intros=1") and any("bMoviesAreSkippable" in l for l in lines(FZ, "--profile", "5", "--pick", "intros=1")), "skipping intro videos keeps the preset Least stutter")
run("--entries", FZ, "--switch-profile", "5"); run("--entries", FZ, "--set-pick", "intros=1"); o = run("--entries", FZ, "--switch-profile", "1")
check(" profile 1" in o and "bMoviesAreSkippable" in o, "and stays on when switching presets")
mv = os.path.join(C, "Games", "DeadIsland2", "DeadIsland", "Content", "Movies")
mv2 = os.path.join(C, "Games", "DeadIsland2", "DeadIsland", "Content", "DI2", "Movies")
def vids():   # the second folder follows the first, or this says so
    off = [f.endswith(".surreal-off") for f in os.listdir(mv2)]
    return sorted(os.listdir(mv)) if len(off) == 4 and len(set(off)) == 1 and off[0] == os.path.exists(os.path.join(mv, "BootLogo.mp4.surreal-off")) else ["the folders differ"]
ALL = ["BootAMDLogo.mp4", "BootLogo.mp4", "BootLogo_4K.mp4", "BootLoop.mp4"]
run("--apply", DI, "--profile", "2"); check(vids() == ALL, "presets leave Dead Island 2's videos alone")
run("--entries", FZ, "--switch-profile", "0"); run("--entries", FZ, "--switch-profile", "1"); o = run("--entries", FZ, "--set-pick", "mblur=1")
check(" profile 4" in o and "bMoviesAreSkippable" not in o, "changing another setting never turns an improvement on")
run("--entries", FZ, "--switch-profile", "0"); run("--apply", FZ, "--profile", "1", "--pick", "intros=1")
for d, _, fs in os.walk(os.path.join(APP, "Data", "Games")):   # as an older version left it: on by the preset, so in the game but not among the choices
    for f in fs:
        q = os.path.join(d, f); b = open(q, "rb").read(); n = b"intros=1\r\n".decode().encode("utf-16-le") if b[:2] == b"\xff\xfe" else b"intros=1\r\n"
        if f.endswith(".ini") and b.count(n) == 2: k = b.find(n, b.find("[Picks]".encode("utf-16-le") if b[:2] == b"\xff\xfe" else b"[Picks]")); open(q, "wb").write(b[:k] + b[k + len(n):]); old = q
o = run("--entries", FZ); check(old and "bMoviesAreSkippable" in o and " pending 0 " in o, "what an older version's preset turned on stays")
run("--restore", FZ)
both = [os.path.join(mv, m) for m in ALL[:3]] + [os.path.join(mv2, m) for m in sorted(os.listdir(mv2))]
for m in both: os.mkdir(m + ".surreal-off")
o = run("--apply", DI, "--profile", "5", "--pick", "intros=1"); check("rename the intro videos" in o and "pending 1" in o, "videos that couldn't be renamed: it says so and Apply stays")
for m in both: os.rmdir(m + ".surreal-off"); os.rename(m, m + ".x")
o = run("--apply", DI, "--profile", "5", "--pick", "intros=1"); check("found none of the intro videos" in o and "pending 1" in o and "BootLoop.mp4" in open(os.path.join(APP, "Data", "Logs", "surreal.log"), encoding="utf-8", errors="ignore").read(), "a copy with other video names: it says so, and the log lists what is there")
for m in both: os.rename(m + ".x", m)
run("--apply", DI, "--profile", "5", "--pick", "intros=1")
SKIP = ["BootAMDLogo.mp4.surreal-off", "BootLogo.mp4.surreal-off", "BootLogo_4K.mp4.surreal-off", "BootLoop.mp4"]
check(vids() == SKIP, "Skip renames its videos in both folders, not the loading one")
open(os.path.join(mv, "BootLogo.mp4"), "w").write("newer"); run("--apply", DI, "--profile", "5", "--pick", "intros=1")
check(vids() == SKIP and open(os.path.join(mv, "BootLogo.mp4.surreal-off")).read() == "newer", "a video that an update brought back is renamed again")
run("--restore", DI); check(vids() == ALL and open(os.path.join(mv, "BootLogo.mp4")).read() == "newer", "Restore puts them back")
run("--apply", DI, "--profile", "5", "--pick", "intros=1"); run("--apply", DI, "--profile", "5", "--pick", "intros=0"); check(vids() == ALL, "so does Game's own")

# ---- Windows HDR
scr = os.path.join(APP, "screen.txt"); os.environ["SURREAL_TEST_HDR"] = r"C:\surreal-presets\screen.txt"
def screen(v=None):
    if v is not None: open(scr, "w").write(v)
    return open(scr).read()
def hdr(do, g=None): return run("--hdr", g or DI, "--do", do)
screen("0")
o = hdr("look")
check("supported=1 on=0 switch=0 waiting= game=0 renodx=0" in o, "the check reads Windows' and the game's HDR")
open(os.path.join(C, "Games", "DeadIsland2", "DeadIsland", "Binaries", "Win64", "renodx-deadisland2.addon64"), "w").close()
check("renodx=1" in hdr("look"), "RenoDX is found")
hdr("play")
check(screen() == "0", "the switch is off by default: Play leaves Windows HDR alone")
hdr("on"); o = hdr("play")
check(screen() == "1" and "waiting=DeadIsland-Win64-Shipping.exe" in o, "with the switch on, Play turns HDR on and notes it")
o = hdr("closed")
check(screen() == "0" and "waiting= " in o, "after the game it goes off again, also from another Surreal")
screen("0"); os.environ["SURREAL_TEST_HDR_MODE"] = "late"; o = hdr("play")
check(screen() == "1" and "ok=1" in o and "waiting=DeadIsland" in o, "HDR stays on for a screen that switches a second after Windows says yes")
o = hdr("closed")
check(screen() == "0" and "waiting= " in o, "and goes off again")
open(scr + ".colors", "w").write("1")
hdr("play"); check(open(scr + ".colors").read() == "1", "turning HDR on leaves Windows' color management alone")
hdr("closed"); check(open(scr + ".colors").read() == "101", "after HDR it's switched off and on again, so colors aren't left dull")
note = os.path.join(APP, "Data", "colors.ini"); check(not os.path.exists(note), "with nothing left to finish")
open(scr + ".colors", "w").write("10"); open(note, "w").write("[Colors]\r\ntest=1\r\n")
hdr("closed"); check(open(scr + ".colors").read() == "101" and not os.path.exists(note), "stopped halfway: it's switched on again later")
open(scr + ".colors", "w").write("10"); open(note, "w").write("[Colors]\r\ntest=1\r\n"); screen("0")
open(os.path.join(APP, "Data", "hdr.ini"), "w").write("[HDR]\r\nScreen=test\r\nExe=DeadIsland-Win64-Shipping.exe\r\n")
hdr("closed"); check(open(scr + ".colors").read() == "101" and not os.path.exists(note), "also when HDR itself had already gone off")
open(scr + ".colors", "w").write("1"); open(note, "w").write("[Colors]\r\nunplugged=1\r\n")
hdr("closed"); check(open(scr + ".colors").read() == "1" and "unplugged=1" in open(note).read(), "a screen that isn't connected keeps its turn, and no other screen gets it")
os.remove(note); os.environ["SURREAL_TEST_COLORS_MODE"] = "ignored"
check("ok=0" in hdr("colors") and not os.path.exists(note), "Fix colors says so when Windows doesn't switch it"); del os.environ["SURREAL_TEST_COLORS_MODE"]
check("ok=1" in hdr("colors") and open(scr + ".colors").read() == "101", "Fix colors switches it off and on again")
open(scr + ".colors", "w").write("0")
hdr("play"); hdr("closed"); check(open(scr + ".colors").read() == "0", "color management the user has off stays off")
os.environ["SURREAL_TEST_HDR_MODE"] = "ignored"; o = hdr("play")
check(screen() == "0" and "ok=0" in o and "waiting= " in o, "a screen that never switches is reported, with nothing left noted")
del os.environ["SURREAL_TEST_HDR_MODE"]
check("Windows HDR on: answer 0, no change" in open(os.path.join(APP, "Data", "Logs", "surreal.log"), encoding="utf-8", errors="ignore").read(), "Windows' answers are in the log")
hdr("play"); hdr("now"); check(screen() == "0", "the HDR tab's button turns it off"); o = hdr("now")
check(screen() == "1" and "waiting= " in o, "HDR turned on by hand isn't turned off after a game")
screen("1"); hdr("play"); hdr("closed")
check(screen() == "1", "HDR that was already on stays on")
screen("0"); hdr("play"); o = hdr("play", HB)
check(screen() == "0" and "waiting= " in o, "a game without the switch starts without the HDR left on for the last one")
hdr("on", HB); hdr("play"); o = hdr("failed", HB)
check(screen() == "1" and "waiting=DeadIsland" in o, "a game that doesn't start leaves the last game's HDR on")
hdr("closed"); hdr("failed")
check(screen() == "0", "a game that doesn't start gets its HDR turned off again")
hdr("play")
check("Exe=" not in open(os.path.join(APP, "Data", "Surreal.ini"), encoding="utf-8", errors="ignore").read(), "the note isn't in the file the settings backup copies")
# The window itself turns it off when the game isn't running.
p = subprocess.Popen([W, os.path.join(APP, "Surreal.exe")], cwd=APP, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
end = time.time() + 40
while screen() != "0" and time.time() < end: time.sleep(0.5)
check(screen() == "0", "opening Surreal turns off HDR left on by the last one")
subprocess.run([W, "taskkill", "/f", "/im", "Surreal.exe"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); p.wait(30)
# Play in the window: Windows can run Surreal's timer while it starts the game, and HDR must stay on then.
def build(src, out): subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-s", "-municode" if "wmain" in open(src).read() else "-O2", "-o", out, src, "-lgdi32"], check=True)
quick = os.path.join(APP, "quick.c"); open(quick, "w").write("int main(void) { return 0; }\n")
build(quick, os.path.join(C, "Games", "Hellblade2", "Hellblade2.exe")); build(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ui_play.c"), os.path.join(APP, "ui_play.exe"))
hdr("on", HB); screen("0")   # the first game in the list, which the window opens with
log = os.path.join(APP, "Data", "Logs", "surreal.log"); open(log, "w").close()
p = subprocess.Popen([W, os.path.join(APP, "Surreal.exe")], cwd=APP, env={**os.environ, "SURREAL_TEST_SLOW_START": "1"}, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
subprocess.run([W, os.path.join(APP, "ui_play.exe")], cwd=APP, timeout=60, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); time.sleep(7)
said = open(log, encoding="utf-8", errors="ignore").read()
check("Windows HDR on" in said, "Play turns HDR on")
check(screen() == "1" and "Windows HDR off" not in said, "HDR stays on while the game is still starting")
if screen() != "1": print("  log: " + said.replace("\n", " | "))
subprocess.run([W, "taskkill", "/f", "/im", "Surreal.exe"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); p.wait(30)
run("--apply", DI, "--profile", "5", "--pick", "intros=1")
os.remove(scr); o = hdr("play")
check("ok=0" in o and "waiting= " in o, "a screen without HDR: nothing changed, nothing noted")
screen("0"); hdr("play"); run("--uninstall-silent", "delete")
check(screen() == "0", "uninstall turns HDR back off")
check(vids() == ALL, "uninstall puts the videos back")
os.remove(hbdll)
print("%d failed" % fails)
sys.exit(1 if fails else 0)
