# UI tests under Wine: the real window driven from outside (tests/ui_window.c), and Settings at 300% where the
# Ko-fi link must show and fit. Usage: python3 tests/test_ui.py <wine runner> <WINEPREFIX> <Surreal.exe> <ui_window.exe> <version> <ui_uninstall.exe>
import os, re, shutil, subprocess, sys

W, PFX, EXE, UIW, VER, UIU = sys.argv[1:7]
C = os.path.join(PFX, "drive_c")
APP = os.path.join(C, "surreal-ui")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1

shutil.rmtree(APP, ignore_errors=True); os.makedirs(os.path.join(APP, "Data"))
shutil.copy(EXE, APP); shutil.copy(UIW, APP)
subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "make_fixtures.py"), PFX, os.path.join(APP, "Data")], check=True, stdout=subprocess.DEVNULL)
COPY = os.path.join(C, "surreal-ui-copy", "Surreal Settings"); shutil.rmtree(os.path.dirname(COPY), ignore_errors=True); os.makedirs(COPY)
open(os.path.join(APP, "Data", "Surreal.ini"), "w").write("[App]\r\nFirstRunDone=1\r\n[Backup]\r\nFolder=C:\\surreal-ui-copy\\Surreal Settings\r\n[ManualGames]\r\nmanual:8def512991de=C:\\Games\\High On Life\r\n")

# Layout of Settings (design units) for the slider clicks in ui_window.exe.
def shot(name, *args):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "90", W, os.path.join(APP, "Surreal.exe"), "--shot", "C:\\surreal-ui\\%s.png" % name, *args,
                    "--out", r"C:\surreal-ui\o.txt"], cwd=APP, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""
lay = shot("layout", "--settings", "--size", "1320x860")
ms, mb = re.search(r"slider (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)", lay), re.search(r"settingsbtn (-?[\d.]+)", lay)
check(ms is not None and mb is not None, "the shot reports where the slider and the Settings button are")
geom = [mb.group(1), ms.group(1), ms.group(2), ms.group(3)] if ms and mb else []
r = subprocess.run(["timeout", "400", W, os.path.join(APP, "ui_window.exe"), r"C:\surreal-ui", VER, *geom], cwd=APP,
                   capture_output=True, text=True, errors="replace")
for line in r.stdout.splitlines():
    if line.startswith(("PASS", "FAIL")): check(line.startswith("PASS"), "window: " + line[5:])
    elif line.startswith("  "): print(line)
check(r.returncode == 0, "window test finished")

for theme in ("dark", "light"):
    o = shot("settings-300-" + theme, "--settings", "--size", "1320x860", "--scale", "3", "--theme", theme)
    m = re.search(r"kofi (-?\d+) (-?\d+) (\d+) (\d+) of (\d+)", o)
    check(m is not None and int(m.group(3)) > 100, "About shows the Ko-fi link (%s)" % theme)
    if m is None or int(m.group(3)) <= 100: print("  shot said: " + o.strip().replace("\n", " | "))
    if m:
        x, w, page = int(m.group(1)), int(m.group(3)), int(m.group(5))
        check(x >= 0 and x + w <= page - 32, "the Ko-fi link fits at 300%% (%s)" % theme)
    check(os.path.exists(os.path.join(APP, "settings-300-%s.png" % theme)), "Settings renders at 300%% (%s)" % theme)

# Uninstall must not flash a console window (the self-delete helper runs hidden).
UN = os.path.join(C, "surreal-un")
shutil.rmtree(UN, ignore_errors=True); os.makedirs(os.path.join(UN, "Data"))
shutil.copy(EXE, UN); shutil.copy(UIU, UN)
open(os.path.join(UN, "Data", "Surreal.ini"), "w").write("[App]\r\nFirstRunDone=1\r\n")
def uninstall_test(*args):
    r = subprocess.run(["timeout", "90", W, os.path.join(UN, "ui_uninstall.exe"), r"C:\surreal-un", *args], cwd=UN,
                       capture_output=True, text=True, errors="replace")
    print("  " + r.stdout.strip().replace("\n", " | "))
    return r
r = uninstall_test()
check("exe removed: yes" in r.stdout, "uninstall removes the exe")
check("console windows seen: 0" in r.stdout, "uninstall shows no console window")

# Uninstall asked for by hand (--uninstall, no main window) while a changed game runs: it says which game to close, waits, then goes on.
# The game is a program that only sleeps (ui_uninstall.exe itself), with the version text of the made-up game at its end.
os.makedirs(os.path.join(UN, "Data")); shutil.copy(EXE, UN)
GAME = os.path.join(C, "Games", "High On Life", "Oregon", "Binaries", "Win64", "Oregon-Win64-Shipping.exe")
fixture = open(GAME, "rb").read(); open(GAME, "wb").write(open(UIU, "rb").read() + fixture)
def app(*args): subprocess.run(["timeout", "90", W, os.path.join(UN, "Surreal.exe"), *args], cwd=UN, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
app("--add", r"C:\Games\High On Life"); app("--apply", "manual:8def512991de", "--profile", "2")
r = uninstall_test(r"C:\Games\High On Life\Oregon\Binaries\Win64\Oregon-Win64-Shipping.exe")
check("asked to close the game: yes" in r.stdout, "uninstall with a changed game running asks to close it")
check("went on after retry: yes" in r.stdout and not os.path.exists(os.path.join(UN, "Data")), "after closing the game, uninstall goes on")
open(GAME, "wb").write(fixture)
shutil.rmtree(UN, ignore_errors=True)

print("%d failed" % fails)
sys.exit(1 if fails else 0)
