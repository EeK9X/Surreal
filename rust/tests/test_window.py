# The Rust preview's own window, driven from outside with drive.exe: every page at every text size and in both themes,
# choices, Apply, the settings copy, restore from a copy, uninstall. Checks files on disk, not only the window.
# Usage: python3 test_window.py <wine runner> <WINEPREFIX> <Surreal-Rust.exe> [part ...]
# Parts: pages, sizes, work, broken, copy. They can run side by side, each with a Wine folder of its own.
import glob, os, shutil, subprocess, sys, tempfile
from common import *
PARTS = sys.argv[4:] or ["pages", "sizes", "work", "broken", "copy"]
if VERSION != "rust": sys.exit("Only for the Rust version.")

C = os.path.join(PFX, "drive_c")
NAME = "surreal-win"
APP = os.path.join(C, NAME)
DATA = os.path.join(APP, "Data")
WINEXE = "C:\\%s\\%s" % (NAME, N.EXE)
DRIVE = os.path.join(tempfile.mkdtemp(), "drive.exe")
HERE = os.path.dirname(os.path.abspath(__file__))
subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-s", "-municode", "-o", DRIVE, os.path.join(HERE, "drive.c")], check=True)
ROAMING = os.path.join(C, "users", os.environ.get("USER", "root"), "AppData", "Roaming")
COPY = os.path.join(ROAMING, N.COPY)

# Numbers of the controls: see views::id.
ADD, SETTINGS, PLAY, APPLY, DISCARD = 1 + 1, 3, 4, 6, 7
PROFILE, TABS, LIVE, LOCK, RESTORE = 20, 40, 70, 71, 102
THEME, TEXT, COPYBTN, UNINSTALL, GAMES = 170, 180, 187, 189, 100000
GAMES_N, SEL, PENDING, SCANNING, TAB, MARKED = 0, 1, 2, 4, 5, 7

def drive(what, *steps, app=APP, exe=None):
    env = dict(os.environ, SURREAL_TEST_GPU="24564|NVIDIA GeForce RTX 4090")
    r = subprocess.run(["timeout", "170", W, DRIVE, exe or WINEXE, *[str(s) for s in steps]], cwd=app, env=env, capture_output=True, text=True)
    bad = [l for l in r.stdout.splitlines() if l.startswith("BAD")]
    check(r.returncode == 0 and not bad and r.stdout, what)
    if bad: print("   ", "; ".join(bad))
    return r.stdout
def value(out, step): return [int(l.split()[-1]) for l in out.splitlines() if l.split()[1:2] == [step]]
def ini(theme="Dark", size=100, more=""):
    return "[App]\r\nTheme=%s\r\nTextSize=%s\r\n[ManualGames]\r\nmanual:c383ce3ae00f=C:\\Games\\Hellblade2\\Hellblade2\\Binaries\\Win64\\Hellblade2-Win64-Shipping.exe\r\nmanual:d1b136c8dd1d=C:\\Games\\Arena\r\n%s" % (theme, size, more)
def fresh(text=None):
    shutil.rmtree(APP, ignore_errors=True); install(APP); os.makedirs(DATA); fixtures(DATA)
    if text is not None: open(os.path.join(DATA, "Surreal.ini"), "w", newline="").write(text)
def read(*p):
    p = os.path.join(*p)
    return text_of(p)[0] if os.path.exists(p) else ""
READY = ["own:%d=0" % SCANNING, "own:%d=2" % GAMES_N]
ENGINE = os.path.join(C, "users", os.environ.get("USER", "root"), "AppData", "Local", "Hellblade2", "Saved", "Config", "Windows", "Engine.ini")

# ---- every page, text size and theme ----
if "pages" in PARTS:
    pages = []
    for i in range(10): pages += ["press:%d" % (TABS + i), "own:%d=%d" % (TAB, i), "clean"]
    for theme, size in [("Dark", 100), ("Light", 150), ("Dark", 70), ("Light", 85), ("Dark", 125)]:
        fresh(ini(theme, size))
        out = drive("every page fits at text size %d (%s)" % (size, theme), "start", *READY, "q:4", "q:5", *pages, "press:%d" % SETTINGS, "clean", "close", "ended")
        check(value(out, "q:5") == [size] and value(out, "q:4") == [1 if theme == "Dark" else 0], "theme and text size come from the settings (%s, %d)" % (theme, size))

# ---- old text sizes ----
if "sizes" in PARTS:
    for saved, shown in [("175", 150), ("200", 150), ("999", 100), ("x", 100)]:
        fresh(ini("system", saved))
        out = drive("a saved text size of %s opens" % saved, "start", "q:5", "close", "ended")
        check(value(out, "q:5") == [shown], "a saved text size of %s loads as %d" % (saved, shown))

# ---- choices, Apply, Discard, Restore ----
if "work" in PARTS:
    fresh(ini())
    before = open(ENGINE, "rb").read()
    s = drive("choose, discard, apply", "start", *READY, "press:%d" % (GAMES + 1), "own:%d=1" % SEL, "own:%d" % PENDING,
              "press:%d" % (PROFILE + 3), "own:%d" % PENDING, "press:%d" % DISCARD, "own:%d=0" % PENDING,
              "press:%d" % (PROFILE + 2), "own:%d" % PENDING, "press:%d" % APPLY, "own:%d=0" % PENDING, "own:%d=1" % MARKED, "nodlg", "close", "ended")
    n = value(s, "own:%d" % PENDING)
    check(len(n) == 3 and n[0] == n[2] > 0 and n[1] > n[0], "Max quality changes more than Recommended, Discard goes back")
    check(N.BEGIN in read(ENGINE) and before != open(ENGINE, "rb").read(), "Apply wrote the game's Engine.ini")
    s = drive("restore from the window", "start", *READY, "own:%d=1" % SEL, "press:%d" % (TABS + 8), "press:%d" % RESTORE, "dlg:101", "own:%d=0" % MARKED, "close", "ended")
    check(open(ENGINE, "rb").read() == before, "Restore puts the file back byte for byte")

# ---- crash safety: closing in the middle, a second start ----
if "broken" in PARTS:
    fresh(ini())
    drive("a second start brings the first window up and ends", "start", *READY, "second", "close", "ended")
    for name, text in [("of only zeros", "\0" * 300), ("cut off in the middle", "[App\r\n=\r\n" + "x" * 5000), ("that is empty", "")]:
        open(os.path.join(DATA, "Surreal.ini"), "w", newline="").write(text)
        drive("a settings file %s still opens" % name, "start", "own:%d=0" % SCANNING, "close", "ended")

# ---- the settings copy ----
if "copy" in PARTS:
    shutil.rmtree(COPY, ignore_errors=True)
    fresh(ini())
    before = open(ENGINE, "rb").read()
    drive("keep a copy", "start", *READY, "press:%d" % SETTINGS, "press:%d" % COPYBTN, "dlg:100", "press:%d" % (GAMES + 1), "press:%d" % (PROFILE + 3), "press:%d" % APPLY, "own:%d=0" % PENDING, "close", "ended")
    check("[ManualGames]" in read(COPY, "Surreal.ini"), "the copy has the settings")
    check("Profile=3" in read(COPY, "Games", "manual_c383ce3ae00f.ini"), "a game's settings are copied too")
    check(sorted(os.listdir(os.path.join(DATA, "Games"))) == sorted(os.listdir(os.path.join(COPY, "Games"))), "the copy has every file")
    stray = os.path.join(COPY, "Games", "my notes.doc"); open(stray, "w").write("mine")

    # ---- uninstall ----
    drive("uninstall and keep the settings", "start", *READY, "press:%d" % SETTINGS, "press:%d" % UNINSTALL, "dlg:101", "dlg:100", "dlg:1", "ended")
    import time; time.sleep(4)
    check(open(ENGINE, "rb").read() == before, "uninstall put the game's file back byte for byte")
    check(not os.path.exists(os.path.join(APP, N.EXE)) and not os.path.exists(DATA), "the exe and Data are gone")
    check("Profile=3" in read(COPY, "Games", "manual_c383ce3ae00f.ini"), "the copy is still there")

    install(APP)   # a new, empty folder: the first start offers the copy
    out = drive("a new copy restores the settings", "start", "dlg:100", *READY, "own:%d" % MARKED, "press:%d" % (GAMES + 1), "own:%d" % PENDING, "close", "ended")
    check(value(out, "own:%d" % MARKED) == [0] and value(out, "own:%d" % PENDING)[0] > 20, "restored settings don't count as applied")
    drive("uninstall and delete everything", "start", *READY, "press:%d" % SETTINGS, "press:%d" % UNINSTALL, "dlg:101", "dlg:1", "ended")
    time.sleep(4)
    check(os.path.exists(stray) and not os.path.exists(os.path.join(COPY, "Surreal.ini")), "the copy is gone, the user's own file next to it stays")
    check(not os.path.exists(DATA), "nothing of the app is left")
    shutil.rmtree(COPY, ignore_errors=True)

finish("window")
