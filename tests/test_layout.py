# The layout of every tab, Settings and the dialogs, for games of every engine, at 70%, 100% and 150% text, 150% being the
# narrowest. Nothing is drawn on a screen: Surreal.exe --layout says where everything is and tests/layout_check.py judges it.
# Usage: python3 tests/test_layout.py <wine runner> <WINEPREFIX> <Surreal.exe>
import os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
import layout_check

W, PFX, EXE = sys.argv[1:4]
C = os.path.join(PFX, "drive_c")
APP = os.path.join(C, "surreal-layout")
os.environ.update(SURREAL_TEST_GPU="24564|NVIDIA GeForce RTX 4090", SURREAL_TEST_PC="32768|8", SURREAL_TEST_HZ="144", SURREAL_TEST_HDR=r"C:\surreal-layout\screen.txt")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1

HERE = os.path.dirname(os.path.abspath(__file__))
shutil.rmtree(APP, ignore_errors=True); os.makedirs(os.path.join(APP, "Data"))
shutil.copy(EXE, APP)
subprocess.run([sys.executable, os.path.join(HERE, "make_fixtures.py"), PFX, os.path.join(APP, "Data")], check=True, stdout=subprocess.DEVNULL)
subprocess.run(["x86_64-w64-mingw32-windres", os.path.join(HERE, "fake_dlssx.rc"), "-O", "coff", "-o", os.path.join(APP, "dlssx.o")], check=True)
subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-s", "-municode", "-o", os.path.join(APP, "DLSSX.exe"), os.path.join(HERE, "fake_dlssx.c"), os.path.join(APP, "dlssx.o")], check=True)
open(os.path.join(APP, "screen.txt"), "w").write("1")
open(os.path.join(APP, "Data", "Surreal.ini"), "w").write("[App]\r\nFirstRunDone=1\r\n[Tools]\r\nDLSSX=C:\\surreal-layout\\DLSSX.exe\r\n")

def run(*args, home=APP):
    out = os.path.join(home, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "120", W, os.path.join(home, "Surreal.exe"), *args, "--out", "C:\\" + os.path.basename(home) + r"\o.txt"], cwd=home, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""
def add(path, title):
    m = re.search(r"^added (\S+)", run("--add", path, "--name", title), re.M)
    return m.group(1) if m else ""
hb = add(r"C:\Games\Hellblade2\Hellblade2\Binaries\Win64\Hellblade2-Win64-Shipping.exe", "Senua's Saga: Hellblade II")
hol = add(r"C:\Games\High On Life", "High On Life")
jedi = add(r"C:\Games\Jedi", "Star Wars Jedi: Survivor")
for path, title in ((r"C:\Games\FF7R", "Final Fantasy VII Remake Intergrade"), (r"C:\Games\Arena", "Arena Shooter"), (r"C:\Games\Valley", "Valley Days"),
                    (r"C:\Games\Dead Space", "Dead Space"), (r"C:\Games\RE4", "Resident Evil 4"), (r"C:\Games\Indie\indie.exe", "Indie Game")): add(path, title)
run("--game", hb, "--caps", "rt=1,lumen=1,nanite=1,vsm=1,hwlumen=0")
run("--apply", hb, "--profile", "2", "--live", "1")
run("--apply", hol, "--profile", "2")
frames = ["Application,ProcessID,SwapChainAddress,MsBetweenPresents"] + ["JediSurvivor.exe,1,0x1,%.3f" % (48 if i % 450 == 0 else 9) for i in range(7000)]
open(os.path.join(APP, "a.csv"), "w").write("\n".join(frames) + "\n")
run("--analyze", r"C:\surreal-layout\a.csv", "--exe", "JediSurvivor.exe", "--skip", "1", "--game", jedi, "--label", "Recommended")
cfg = next(os.path.join(d, "WindowsNoEditor") for d, _, _ in os.walk(os.path.join(C, "users")) if d.endswith(os.path.join("Oregon", "Saved", "Config")))

# Without Microsoft's Segoe UI (on GitHub) a wider font stands in, which takes 2 of the 14 kept for a later mark.
MARK = 14 if any("seg" in f.lower() for f in os.listdir(os.path.join(C, "windows", "Fonts"))) else 12
seen = 0
def judge(what, *args):
    global seen
    # One process and one copy of the app per size, at the same time.
    def one(k):
        home = APP + str(k)
        shutil.rmtree(home, ignore_errors=True); shutil.copytree(APP, home)
        return layout_check.parse(run("--layout", str(k), *args, home=home))
    pages = {}
    with ThreadPoolExecutor(4) as pool:
        for found in pool.map(one, range(4)): pages.update(found)
    seen += len(pages)
    for page, (w, h, marks) in pages.items():
        bad = layout_check.problems(w, h, marks, MARK)
        check(not bad, "%s: %s" % (what, page))
        for p in sorted(set(bad))[:12]: print("  " + p)
    return pages
pages = judge("all games")
check(len(pages) > 200 and sum(len(m) for _, _, m in pages.values()) > 20000, "every tab and dialog was measured (%d)" % len(pages))
# The sidebar starts with the search box: the logo, name and version are on the title bar only.
def first_in_sidebar(ms): return min((m for m in ms if m.layer == 0 and m.x < layout_check.SIDE and m.kind in ("text", "cut") + layout_check.BOXES), key=lambda m: (m.y, m.kind != "field"))
tops = [first_in_sidebar(ms) for p, (_, _, ms) in pages.items() if " tab " in p]
check(len(tops) > 100 and all(m.kind == "field" and m.y == 16 for m in tops), "the sidebar starts with the search box, 16 from the top")
# Learn more: after these descriptions only, whole at every size, and no Guide link on the tabs.
LINKS = {1: ["stutter"], 6: ["verify"], 8: ["advanced"], 9: ["my-setup"], 10: ["dlssx"], 11: ["hdr"]}
def links(p): return [m.text for m in pages[p][2] if m.kind == "link"]
of_jedi = {p: int(re.search(r" tab (\d+),", p).group(1)) for p in pages if p.startswith("Star Wars Jedi: Survivor tab ")}
wrong = ["%s: %s" % (p, links(p)) for p, t in of_jedi.items() if links(p) != LINKS.get(t, [])]
check(set(LINKS) <= set(of_jedi.values()) and not wrong, "Learn more is on its six pages and nowhere else" + "".join("\n  " + x for x in wrong))
check(not [p for p, (_, _, ms) in pages.items() for m in ms if m.text == "Guide" and not p.startswith("dialog cfg")], "no Guide link on any tab")
# Settings that would do nothing aren't there; the two that depend on Ray-traced lighting come and go with it.
def listed(pages, title, tab): return [m.text for p, (_, _, ms) in pages.items() if p.startswith("%s tab %d, 1320 wide, zoom 1.0" % (title, tab)) for m in ms if m.kind == "name"]
with_rt = listed(pages, "Senua's Saga: Hellblade II", 4)
off = listed(judge("preset Off", "--game", hb, "--profile", "0"), "Senua's Saga: Hellblade II", 4)
check("Reflection quality" in with_rt and "Distant lighting" in with_rt, "with Ray-traced lighting on, its two settings are listed")
check("Ray-traced lighting" in off and "Reflection quality" not in off and "Distant lighting" not in off, "with it off, they aren't")
ds = listed(pages, "Dead Space", 1) + listed(pages, "Dead Space", 5)
check(ds.count("Frame-rate cap") == 1, "Ishimura Patch's frame-rate cap is the only one listed with the patch in the game")
judge("technical names, changes waiting", "--game", hb, "--profile", "3", "--tech")
judge("own mix", "--game", jedi, "--profile", "2", "--pick", "upscaler=2,upscalemode=2,taa=2,sharpen=2,dlssrr=1", "--tech")
# A setting hidden because the game turned out not to have it isn't a change waiting either.
run("--apply", hol, "--profile", "3"); run("--game", hol, "--caps", "rt=0,lumen=0,nanite=0,vsm=0,hwlumen=0")
check(not [1 for _, _, ms in judge("no ray tracing after all", "--game", hol).values() for m in ms if "not applied yet" in m.text], "hidden settings don't count as changes")
ini = os.path.join(cfg, "Engine.ini")
if os.path.exists(ini): os.chmod(ini, 0o644)   # Surreal locks the file it wrote
open(ini, "w").write("[SystemSettings]\nr.FilmGrain=1\nr.Foliage.LODDistanceScale=3\n")
run("--restore", hol); run("--my-save", hol); run("--my-use", hol, "--to", "2")
judge("My setup saved", "--game", hol)
for g in (hb, hol): run("--restore", g)   # unlocks the made-up games' files for the next test

# The checks themselves: a page that is right, and the same page with one thing wrong at a time.
M = layout_check.Mark
good = [M("card", 0, 1, 312, 300, 712, 200, 1, ""), M("name", 0, 1, 332, 316, 120, 20, 1, "Overlay"), M("switch", 0, 1, 483, 316, 40, 20, 1, ""), M("text", 0, 1, 533, 340, 20, 20, 1, "What it does"),
        M("name", 0, 1, 332, 400, 100, 20, 1, "Detail"), M("choices", 0, 1, 483, 394, 200, 32, 3, ""), M("button", 0, 1, 332, 450, 324, 32, 1, "One"), M("button", 0, 1, 664, 450, 340, 32, 1, "Two")]
good[-2], good[-1] = good[-2]._replace(w=332), good[-1]._replace(x=672, w=332)
good.append(M("rated", 0, 1, 332, 394, 0, 0, 1, ""))
check(layout_check.problems(1056, 594, good) == [], "a page that follows the rules passes")
for what, i, change in (("a control at the far right", 2, dict(x=950)), ("a control out of its column", 5, dict(x=488)), ("5 px between buttons", 7, dict(x=669, w=335)), ("unequal buttons", 7, dict(w=250)),
                        ("cut-off text", 3, dict(kind="cut")), ("a long switch name", 1, dict(text="Keep this one thing on")), ("a taller box", 5, dict(h=36)), ("edges 4 apart", 6, dict(x=336, w=328)),
                        ("On after a switch", 3, dict(text="On", y=316)), ("no room for marks", 5, dict(w=500))):
    wrong = list(good); wrong[i] = wrong[i]._replace(**change)
    check(layout_check.problems(1056, 594, wrong) != [], "caught: " + what)
print("%d failed" % fails)
sys.exit(1 if fails else 0)
