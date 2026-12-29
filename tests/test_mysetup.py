# My setup tests under Wine: save (read only), compare, the three-way switch, byte-for-byte return, "Add to Surreal",
# mod files untouched, full restore and uninstall turning switched-off lines back on.
# Usage: python3 tests/test_mysetup.py <wine runner script> <WINEPREFIX> <path to Surreal.exe>
import getpass, os, sys, shutil, subprocess, hashlib

W, PFX, EXE = sys.argv[1], sys.argv[2], sys.argv[3]
C = os.path.join(PFX, "drive_c")
WUSER = getpass.getuser()   # Wine names the profile folder after the Linux user (root here, runner on GitHub)
APP = os.path.join(C, "surreal-my")
LOCAL = os.path.join(C, "users", WUSER, "AppData", "Local")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1
def run(*args):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "90", W, os.path.join(APP, "Surreal.exe"), *args, "--out", r"C:\surreal-my\o.txt"], cwd=APP,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""
def rb(p): return open(p, "rb").read() if os.path.exists(p) else None
def sha(p): return hashlib.sha256(open(p, "rb").read()).hexdigest()
def state(g):
    o = run("--my-state", g)
    st = {}
    for l in o.splitlines():
        if l.startswith("state "):
            for kv in l[6:].split(): k, v = kv.split("="); st[k] = int(v)
    rows = [l[4:].split("|") for l in o.splitlines() if l.startswith("row ")]
    return st, rows

shutil.rmtree(APP, ignore_errors=True); os.makedirs(APP)
shutil.copy(EXE, APP)
for p in ["Hellblade2", "Oregon", "Arena", "End", "SwGame", "DeadIsland"]: shutil.rmtree(os.path.join(LOCAL, p), ignore_errors=True)
subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "make_fixtures.py"), PFX, os.path.join(APP, "Data")], check=True, stdout=subprocess.DEVNULL)
open(os.path.join(APP, "Data", "Surreal.ini"), "wb").write(b"[App]\r\nFirstRunDone=1\r\n")
HOL = "manual:8def512991de"
run("--add", r"C:\Games\High On Life")

cfg = os.path.join(LOCAL, "Oregon", "Saved", "Config", "WindowsNoEditor")
eng, scal = os.path.join(cfg, "Engine.ini"), os.path.join(cfg, "Scalability.ini")
# The user's hand-made lines: one Surreal also sets (with another value), one it doesn't know, a section line, engine paths.
ENG = (b"[Core.System]\r\nPaths=../../../Engine/Content\r\n\r\n[SystemSettings]\r\nr.FilmGrain=1\r\nr.Tonemapper.GrainQuantization=1\r\nr.Foliage.LODDistanceScale=3\r\n"
       b"grass.CullDistanceScale=2\r\n\r\n[/Script/Engine.RendererSettings]\r\nr.DefaultFeature.MotionBlur=False\r\n")
SCAL = b"[FoliageQuality@3]\r\nfoliage.DensityScale=1.5\r\n"
open(eng, "wb").write(ENG); open(scal, "wb").write(SCAL)
# A DLSS swap mod in the game folder: never touched.
dll = os.path.join(C, "Games", "High On Life", "Oregon", "Binaries", "Win64", "nvngx_dlss.dll")
open(dll, "wb").write(b"MZ fake dlss 3.7.10" + b"\0" * 200)
dll_sha = sha(dll)

st, rows = state(HOL)
check(st.get("have") == 0 and st.get("now") == 6, "before saving: 6 of the user's lines found, [Core.System] left out")
o = run("--my-save", HOL)
check(o.strip() == "saved 6", "Save my setup: 6 lines")
check(rb(eng) == ENG and rb(scal) == SCAL, "saving only reads: the game's files are unchanged")
games = os.path.join(APP, "Data", "Games")
check(any(f.endswith(".mysetup.Engine.ini") for f in os.listdir(games)) and any(f.endswith(".mysetup.Scalability.ini") for f in os.listdir(games)), "the copy is kept in Data\\Games")

st, rows = state(HOL)
check(st["have"] == 1 and st["matches"] == 1 and st["surreal"] == 0 and st["off"] == 0, "state: My setup in the game")
kinds = {r[3]: int(r[0]) for r in rows}
check(kinds.get("r.Foliage.LODDistanceScale") == 1 and kinds.get("grass.CullDistanceScale") == 1, "unknown lines are listed as only in mine")
check(kinds.get("foliage.DensityScale") == 1, "Scalability.ini lines are compared too")
check("Paths" not in kinds, "engine paths are not treated as the user's settings")
grain = [r for r in rows if r[3] == "r.FilmGrain"]
check(len(grain) == 1 and int(grain[0][0]) == 0 and grain[0][4] == "1" and grain[0][5] == "0" and grain[0][6], "a key Surreal also sets is matched with it, with its name")
check(any(int(r[0]) == 2 for r in rows), "Surreal's own lines that the user doesn't have are listed")

# Mixed: Surreal's Recommended on top of the user's lines.
o = run("--apply", HOL, "--profile", "2")
check(o.startswith("applied"), "Recommended applied on top")
st, _ = state(HOL)
check(st["surreal"] == 1 and st["off"] == 0, "state: Surreal's settings plus the user's lines")

# Game's own: Surreal's lines out, the user's switched off (kept in the file).
o = run("--my-use", HOL, "--to", "0")
check(o.strip() == "switched", "switch to Game's own")
t = rb(eng).decode()
check("; >>> Surreal" not in t, "Game's own: Surreal's lines are gone")
check(";Surreal-mine-off: r.Foliage.LODDistanceScale=3" in t and ";Surreal-mine-off: grass.CullDistanceScale=2" in t, "Game's own: the user's lines are switched off, not deleted")
check("\nPaths=../../../Engine/Content" in t.replace("\r", ""), "Game's own: engine paths stay on")
check(";Surreal-mine-off: foliage.DensityScale=1.5" in rb(scal).decode(), "Game's own: Scalability.ini lines switched off too")
st, _ = state(HOL)
check(st["off"] == 1 and st["surreal"] == 0 and st["profile"] == 0, "state: Game's own, profile Game's own")

# Surreal's settings: Recommended on the game's own settings.
o = run("--my-use", HOL, "--to", "2")
check(o.strip() == "switched", "switch to Surreal's settings")
t = rb(eng).decode()
check("; >>> Surreal" in t and ";Surreal-mine-off: r.Foliage.LODDistanceScale=3" in t, "Surreal's settings: Surreal's lines in, the user's still off")
st, _ = state(HOL)
check(st["off"] == 1 and st["surreal"] == 1 and st["profile"] == 2, "state: Surreal's settings (Recommended kept aside and brought back)")

# My setup: the saved copy back, byte for byte.
o = run("--my-use", HOL, "--to", "1")
check(o.strip() == "switched", "switch to My setup")
check(rb(eng) == ENG and rb(scal) == SCAL, "My setup: the files are byte for byte what was saved")
check(bool(os.stat(eng).st_mode & 0o200), "My setup: Engine.ini is not left read-only")
st, _ = state(HOL)
check(st["matches"] == 1 and st["off"] == 0 and st["surreal"] == 0, "state: My setup again")
check(sha(dll) == dll_sha, "the DLSS mod file was never touched")

# Add to Surreal.
aside = os.path.join(games, HOL.replace(":", "_") + "_surreal"); was = {x: open(aside + x, "rb").read() for x in (".ini", ".custom.txt") if os.path.exists(aside + x)}
open(aside + ".custom.txt", "wb").write(b"[Input:/Script/Engine.InputSettings]\r\nbX=1")
o = run("--my-add", HOL, "--key", "r.Foliage.LODDistanceScale"); lines = o.split("custom ")[-1].strip().split("\\n")
check(lines[0].startswith("r.Foliage.LODDistanceScale=") and lines[1:] == ["[Input:/Script/Engine.InputSettings]", "bX=1"] and "|added" in next(l for l in run("--my-state", HOL).splitlines() if "r.Foliage.LODDistanceScale" in l), "a line added next to Advanced lines of another section doesn't end up in that one")
mine = os.path.join(games, HOL.replace(":", "_") + ".mysetup.Scalability.ini"); kept = rb(mine)
open(mine, "ab").write(b"Odd=[1]\r\nOdd[0]=2\r\n")
for k, l in (("Odd", "Odd=[1]"), ("Odd[0]", "Odd[0]=2")):
    o = run("--my-add", HOL, "--key", k); s = run("--my-state", HOL); u = run("--my-add", HOL, "--key", k, "--remove")
    check("[Scalability:FoliageQuality@3] " + l in o and any("|%s|" % k in r and r.endswith("|added") for r in s.splitlines()) and l not in u, "a line with brackets is added, shown as added and taken out again: " + l)
open(mine, "wb").write(kept)
o = run("--my-add", HOL, "--key", "r.Foliage.LODDistanceScale", "--remove"); lines = o.split("custom ")[-1].strip().split("\\n")
check(lines == ["[Input:/Script/Engine.InputSettings]", "bX=1"], "Remove takes out that line only")
open(aside + ".custom.txt", "wb").write(b"[SystemSettings]\r\nr.Foliage.LODDistanceScale=3\r\nr.Other=1")
o = run("--my-add", HOL, "--key", "r.Foliage.LODDistanceScale", "--remove")
check(o.split("custom ")[-1].strip() == "[SystemSettings]\\nr.Other=1", "also when it was typed under its own section header")
os.remove(aside + ".custom.txt")
for x, d in was.items(): open(aside + x, "wb").write(d)
o = run("--my-add", HOL, "--key", "r.Foliage.LODDistanceScale")
check("r.Foliage.LODDistanceScale=3" in o, "Add to Surreal puts the user's line into Advanced")
st, rows = state(HOL)
fol = [r for r in rows if r[3] == "r.Foliage.LODDistanceScale"]
check(fol and fol[0][-1] == "added", "the row shows as added")
o = run("--my-add", HOL, "--key", "foliage.DensityScale")
check("[Scalability:FoliageQuality@3] foliage.DensityScale=1.5" in o, "a line from another file keeps its file and section")
st, _ = state(HOL)
check(st["matches"] == 1 and st["surreal"] == 0 and st["profile"] == 0, "adding while My setup is in use changes nothing in the game")
run("--my-use", HOL, "--to", "2")
t = rb(eng).decode().replace("\r", "")
check("; >>> Surreal" in t and "\nr.Foliage.LODDistanceScale=3" in t.split("; >>> Surreal", 1)[1], "added lines come with Surreal's settings")
check("foliage.DensityScale=1.5" in rb(scal).decode().split("Surreal-mine-off: foliage.DensityScale=1.5")[-1], "an added line from Scalability.ini is written there by Surreal")
run("--my-use", HOL, "--to", "1")
check(rb(eng) == ENG and rb(scal) == SCAL, "back to My setup, byte for byte")

# A file with its own line ends, double blank lines and no Surreal lines: saved and put back exactly.
odd = b"[SystemSettings]\nr.FilmGrain=1\n\n\n[/Script/Engine.Engine]\nbSmoothFrameRate=True\n\n"
open(eng, "wb").write(odd)
run("--my-save", HOL); run("--my-use", HOL, "--to", "2"); run("--my-use", HOL, "--to", "1")
check(rb(eng) == odd, "a file with LF line ends and blank lines comes back byte for byte")
open(eng, "wb").write(ENG); run("--my-save", HOL)

# Hand edit after saving.
open(eng, "ab").write(b"r.ViewDistanceScale=2\r\n")
st, _ = state(HOL)
check(st["matches"] == 0, "a hand edit after saving shows as changed")
o = run("--shot", r"C:\surreal-my\s.png", "--game", HOL, "--dialog", "switch")
check("Save your changes first?" in o, "switching offers to save an edit made after the game was selected")
run("--my-save", HOL)
check(any(".mysetup-previous." in f for f in os.listdir(games)), "saving again keeps the previous copy")
st, _ = state(HOL)
check(st["matches"] == 1 and st["lines"] == 7, "the new copy holds the edit")

# The choices in use are kept aside before a switch resets them. When that fails (here: a folder has the file's name), nothing changes.
run("--my-use", HOL, "--to", "2"); run("--apply", HOL, "--custom", "r.Keep=1")
cust = os.path.join(games, HOL.replace(":", "_") + ".custom.txt"); before = rb(eng)
if os.path.exists(aside + ".custom.txt"): os.remove(aside + ".custom.txt")
os.mkdir(aside + ".custom.txt")
for to in ("0", "1"):
    o = run("--my-use", HOL, "--to", to)
    check(o.startswith("error") and b"r.Keep=1" in rb(cust) and rb(eng) == before, "no switch when the choices can't be kept aside (to %s)" % to)
os.rmdir(aside + ".custom.txt"); run("--my-use", HOL, "--to", "2"); run("--apply", HOL, "--custom", "r.Keep=1")
o = run("--my-use", HOL, "--to", "1")
check(o.strip() == "switched" and b"r.Keep=1" in rb(aside + ".custom.txt"), "once they can be, the switch goes on and keeps them")
# Start-up options typed after picking Game's own, not applied yet.
run("--my-use", HOL, "--to", "2"); run("--entries", HOL, "--profile", "0"); os.remove(cust)
ini = cust.replace(".custom.txt", ".ini"); t = rb(ini).decode("utf-16")
open(ini, "wb").write(b"\xff\xfe" + t.replace("LaunchArgs=", "LaunchArgs=-mine").encode("utf-16-le"))
run("--my-use", HOL, "--to", "1")
check("LaunchArgs=-mine" in rb(aside + ".ini").decode("utf-16") and b"r.Keep=1" in rb(aside + ".custom.txt"), "typed start-up options are kept aside too")

# Restore says when it clears Advanced lines.
o = run("--shot", r"C:\surreal-my\s.png", "--game", HOL, "--dialog", "confirm")
check("Restore the game's own settings?" in o and "Advanced" not in o, "the Restore question")
run("--entries", HOL, "--custom", "r.Typed=1")
o = run("--shot", r"C:\surreal-my\s.png", "--game", HOL, "--dialog", "confirm")
check("the lines you typed under Advanced are cleared as well" in o, "it says that your Advanced lines go too")
run("--entries", HOL, "--custom", " ")

# Full restore and uninstall turn switched-off lines back on.
run("--my-use", HOL, "--to", "0")
run("--restore", HOL)
t = rb(eng).decode()
check("Surreal-mine-off" not in t and "\nr.Foliage.LODDistanceScale=3" in t.replace("\r", ""), "Restore turns the user's lines back on")
run("--my-use", HOL, "--to", "0")
o = run("--uninstall-silent", "keep", "--revert", "1")
check("uninstalled" in o, "uninstall runs")
t = rb(eng).decode()
check("Surreal-mine-off" not in t and "grass.CullDistanceScale=2" in t, "uninstall turns the user's lines back on")
check(sha(dll) == dll_sha, "the DLSS mod file is still untouched")

print("%d failed" % fails)
sys.exit(1 if fails else 0)
