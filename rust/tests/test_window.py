# The Rust preview's own window, driven from outside with drive.exe: every page at every text size and in both themes,
# choices, Apply, the settings copy, restore from a copy, uninstall. Checks files on disk, not only the window.
# Usage: python3 test_window.py <wine runner> <WINEPREFIX> <Surreal-Rust.exe> [part ...]
# Parts: pages, sizes, work, broken, copy, uninstall, update. They can run side by side, each with a Wine folder of its own.
import os, shutil, subprocess, sys, tempfile, time
from common import *
PARTS = sys.argv[4:] or ["pages", "sizes", "work", "broken", "copy", "uninstall", "update"]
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
    own_data(DATA)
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
        drive("a settings file %s still opens" % name, "start", "dlg:2", "own:%d=0" % SCANNING, "close", "ended")   # "Start with default settings"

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
    time.sleep(4)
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

# ---- uninstall when something is in the way ----
if "uninstall" in PARTS:
    shutil.rmtree(COPY, ignore_errors=True)
    fresh(ini())
    before = open(ENGINE, "rb").read()
    GOING = ["start:--uninstall", "dlg:101", "dlg:1", "ended"]
    drive("apply", "start", *READY, "press:%d" % (GAMES + 1), "own:%d=1" % SEL, "press:%d" % APPLY, "own:%d=1" % MARKED, "close", "ended")
    changed = open(ENGINE, "rb").read(); block = ENGINE + ".surreal-tmp"; os.makedirs(os.path.join(block, "x"))   # Engine.ini can't be written
    drive("a game that can't be put back stops the uninstall", *GOING)
    check(changed != before and open(ENGINE, "rb").read() == changed and os.path.exists(os.path.join(APP, N.EXE)) and os.path.isdir(os.path.join(DATA, "Backups")), "the app, its records and its backups are still there")
    shutil.rmtree(block)
    theirs = {os.path.join(APP, "README.txt"): "about something else", os.path.join(APP, "photo.jpg"): "x", os.path.join(DATA, "Games", "my list.txt"): "mine"}
    for f in ["other.ini", "Backups/2026/a.txt", "Cache/web.db", "Cache/PresentMon/other.exe", "Cache/UE4SS/mine/a.txt", "Logs/other.log", "Measure/other.csv", "Reports/other.txt", "update.ini", "update/new/a.txt"]:
        theirs[os.path.join(DATA, *f.split("/"))] = "another program's"
        os.makedirs(os.path.dirname(os.path.join(DATA, *f.split("/"))), exist_ok=True)
    for p, text in theirs.items(): open(p, "w").write(text)
    drive("the next uninstall finishes the job", *GOING)
    time.sleep(4)
    check(open(ENGINE, "rb").read() == before and not os.path.exists(os.path.join(APP, N.EXE)), "the game's file is back and the app is gone")
    check(all(os.path.exists(p) and open(p).read() == text for p, text in theirs.items()), "other files in its folders stay")
    left = [os.path.relpath(os.path.join(r, f), APP) for r, _, fs in os.walk(APP) for f in fs]
    check(len(left) == len(theirs), "and nothing else does: " + ", ".join(sorted(left)))
    odd = "Apps & 100%"; folder = os.path.join(C, odd); shutil.rmtree(folder, ignore_errors=True); install(folder)
    drive("uninstall works in a folder with & and % in its name", "start:--uninstall", "dlg:101", "dlg:1", "ended", app=folder, exe="C:\\%s\\%s" % (odd, N.EXE))
    time.sleep(4)
    check(not os.path.exists(folder), "that folder is gone")

    # Unzipped into the normal version's folder: its settings are neither used nor changed nor deleted.
    fresh(ini()); os.remove(os.path.join(DATA, "about this folder.txt")); open(os.path.join(APP, "Surreal.exe"), "w").write("the normal version")
    look = lambda: {os.path.relpath(os.path.join(r, f), APP): open(os.path.join(r, f), "rb").read() for r, _, fs in os.walk(APP) for f in fs if f != N.EXE and f != "out.txt"}
    was = look()
    drive("the preview doesn't start in the normal version's folder", "start", "dlg:1", "ended")
    subprocess.run(["timeout", "60", W, WINEXE, "--list", "--out", WINEXE.rsplit("\\", 1)[0] + "\\out.txt"], cwd=APP)
    check(read(APP, "out.txt").startswith("error") and look() == was, "nor does its command line touch those files")
    drive("uninstall there", "start:--uninstall", "dlg:101", "dlg:1", "ended"); time.sleep(4)
    check(look() == was and not os.path.exists(os.path.join(APP, N.EXE)), "only the preview itself is gone")
    shutil.rmtree(APP)

# ---- a full update from a stand-in for GitHub ----
# SURREAL_TEST_NEXT: the same program built as version 9.9.9.
if "update" in PARTS and not os.environ.get("SURREAL_TEST_NEXT"):
    print("SKIP the update: set SURREAL_TEST_NEXT to an exe built as 9.9.9")
elif "update" in PARTS:
    import hashlib, http.server, io, json, threading, zipfile
    b = io.BytesIO(); nxt = open(os.environ["SURREAL_TEST_NEXT"], "rb").read()
    with zipfile.ZipFile(b, "w", zipfile.ZIP_DEFLATED) as z:
        for name, data in [(N.EXE, nxt), ("README.txt", b"Surreal (Rust preview) 9.9.9")]: z.writestr("Surreal-Rust/" + name, data)
    b = b.getvalue(); offer = {"version": "9.9.9", "notes": "New", "zip": "Surreal-Rust-9.9.9-portable.zip", "sha256": "0" * 64}
    asked = []
    class Hub(http.server.BaseHTTPRequestHandler):
        def do_GET(self):
            asked.append(self.path); name = self.path.split("/")[-1]
            data = json.dumps(offer).encode() if name == "latest.json" else b if name == offer["zip"] else None
            limited = self.path.startswith("/api/") and name != "latest.json"
            self.send_response(403 if limited else 200 if data else 404); self.send_header("Content-Length", str(len(data or b"") if not limited else 0)); self.end_headers()
            if data and not limited: self.wfile.write(data)
        def log_message(self, *a): pass
    hub = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Hub); threading.Thread(target=hub.serve_forever, daemon=True).start()
    os.environ["APPKIT_TEST_UPDATE_SERVER"] = "http://127.0.0.1:%d" % hub.server_port; os.environ["APPKIT_TEST_NO_AUTO_CHECK"] = "1"
    UPDATES = 200
    fresh(ini("Light", 85)); had = open(os.path.join(APP, N.EXE), "rb").read()
    press = "press:%d" % UPDATES
    drive("a download with a wrong checksum is refused", "start", *READY, "press:%d" % SETTINGS, press, "sleep:1500", press, "sleep:2500", "close", "ended")
    check(open(os.path.join(APP, N.EXE), "rb").read() == had and not os.path.exists(os.path.join(APP, "README.txt")), "the old version stays")
    offer["sha256"] = hashlib.sha256(b).hexdigest()
    out = drive("a good one is installed and starts by itself", "start", *READY, "press:%d" % (GAMES + 1), "press:%d" % APPLY, "own:%d=1" % MARKED, "press:%d" % SETTINGS, press, "sleep:1500", press, "ended",
                "adopt", *READY, "q:5", "q:4", "own:%d=1" % MARKED, "close", "ended")
    check(open(os.path.join(APP, N.EXE), "rb").read() == nxt and b"9.9.9" in open(os.path.join(APP, "README.txt"), "rb").read(), "the new files are in place")
    check(value(out, "q:5") == [85] and value(out, "q:4") == [0], "the settings are kept")
    extra = [f for f in os.listdir(APP) if f not in (N.EXE, "README.txt", "Data")]
    check(not extra, "nothing of the old version is left " + ", ".join(extra))
    check(any(p.startswith("/api/") for p in asked) and all(p.split("/")[-1] in ("latest.json", offer["zip"]) for p in asked), "it asks only for the update's own files")

finish("window")
