# UI tests under Wine: the real window driven from outside (tests/ui_window.c), and Settings at 300% where the
# Ko-fi link must show and fit. Usage: python3 tests/test_ui.py <wine runner> <WINEPREFIX> <Surreal.exe> <ui_window.exe> <version> <ui_uninstall.exe> <ui_drive.exe>
import os, re, shutil, subprocess, sys

W, PFX, EXE, UIW, VER, UIU, UID = sys.argv[1:8]
C = os.path.join(PFX, "drive_c")
APP = os.path.join(C, "surreal-ui")
fails = 0
os.environ["SURREAL_TEST_UPDATE_BASE"] = "http://127.0.0.1:9/"   # nothing answers there: the check at startup stays off the internet
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1

shutil.rmtree(APP, ignore_errors=True); os.makedirs(os.path.join(APP, "Data"))
shutil.copy(EXE, APP); shutil.copy(UIW, APP); shutil.copy(UID, os.path.join(APP, "ui_drive.exe"))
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
def scale(dpi): subprocess.run([W, "reg", "add", r"HKCU\Control Panel\Desktop", "/v", "LogPixels", "/t", "REG_DWORD", "/d", str(dpi), "/f"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
scale(288)
subprocess.run(["timeout", "90", W, "explorer", "/desktop=logo,1920x1080", r"C:\surreal-ui\ui_window.exe", r"C:\surreal-ui", "logo"], cwd=APP, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
scale(96)
said = open(os.path.join(APP, "logo.txt")).read() if os.path.exists(os.path.join(APP, "logo.txt")) else ""
check("PASS the title bar's logo" in said and "FAIL" not in said, "the title bar's logo is sharp at 300%: " + " ".join(said.split()))

for theme in ("dark", "light"):
    o = shot("settings-300-" + theme, "--settings", "--size", "1320x860", "--scale", "3", "--theme", theme)
    m = re.search(r"kofi (-?\d+) (-?\d+) (\d+) (\d+) of (\d+)", o)
    check(m is not None and int(m.group(3)) > 100, "About shows the Ko-fi link (%s)" % theme)
    if m is None or int(m.group(3)) <= 100: print("  shot said: " + o.strip().replace("\n", " | "))
    if m:
        x, w, page = int(m.group(1)), int(m.group(3)), int(m.group(5))
        check(x >= 0 and x + w <= page - 32, "the Ko-fi link fits at 300%% (%s)" % theme)
    check(os.path.exists(os.path.join(APP, "settings-300-%s.png" % theme)), "Settings renders at 300%% (%s)" % theme)

# Tabs moved by hand, and the presets opened from another tab: real mouse and keys in the window (tests/ui_drive.c), then what was saved.
INI, HOL = os.path.join(APP, "Data", "Surreal.ini"), "manual:8def512991de"
def spots(*args):
    o = shot("tabs", "--game", HOL, "--size", "1320x860", *args)
    seen = {}
    for k, x, y in re.findall(r"^spot (.+) (-?[\d.]+) (-?[\d.]+)\s*$", o, re.M): seen.setdefault(k, (float(x), float(y)))
    return seen
def names(kind, *args): return [k[len(kind) + 1:] for k in spots(*args) if k.startswith(kind + " ")]
def drive(*cmds):
    r = subprocess.run(["timeout", "90", W, os.path.join(APP, "ui_drive.exe"), r"C:\surreal-ui", *[str(c) for c in cmds]], cwd=APP, capture_output=True, text=True, errors="replace")
    if r.returncode: print("  drive: %s %s" % (r.returncode, r.stdout.strip()))
    return r.returncode == 0
def at(s, k): return ["%.1f" % v for v in s[k]]
def saved(key):
    m = re.search(r"^%s=(.*?)\s*$" % key, open(INI, "rb").read().decode("utf-8-sig" if open(INI, "rb").read(3) == b"\xef\xbb\xbf" else "utf-16" if open(INI, "rb").read(2) == b"\xff\xfe" else "utf-8"), re.M)
    return m.group(1) if m else ""
usual = names("tab", "--tab", "0")
check(usual[0] == "Overview" and usual[-1] == "More" and "Verify" not in usual, "Verify is under More: " + ", ".join(usual))
s = spots("--tab", "0"); more = spots("--tab", "6"); usual_pages = names("page", "--tab", "6")
check(usual_pages == ["Verify", "My setup", "Tools", "Advanced"], "the pages under More")
subprocess.run([sys.executable, "-c", "import sys,re;p=sys.argv[1];d=open(p,'rb').read();open(p,'wb').write(re.sub(rb'(?m)^TextSize=.*$', b'TextSize=100', d))", INI])
drive("drag", *at(s, "tab Graphics"), "%.1f" % (s["tab Overview"][0] - 60))
check(names("tab", "--tab", "0") == ["Graphics"] + [t for t in usual if t != "Graphics"], "a tab dragged to the front stays there after a restart")
s2 = spots("--tab", "0")
drive("drag", *at(s2, "tab Performance"), "%.1f" % (s2["tab More"][0] + 60))
check(names("tab", "--tab", "0")[-1] == "Performance", "the widest tab reaches the last place")
s2 = spots("--tab", "0"); before = saved("TabOrder")
drive("dragesc", *at(s2, "tab Graphics"), "%.1f" % s2["tab HDR"][0])
check(before != "" and saved("TabOrder") == before, "Esc while dragging leaves the order alone")
drive("rclick", *at(s2, "tab Graphics"), "click", "%.1f" % (s2["tab Graphics"][0] + 40), "%.1f" % (s2["tab Graphics"][1] + 4 + 34 * 2 + 17))
check(names("tab", "--tab", "0") == usual and saved("TabOrder") == "", "Usual order in the right-click menu")
drive("click", *at(s, "tab More"), "drag", *at(more, "page Verify"), "%.1f" % (more["page Tools"][0] + 15))
check(names("page", "--tab", "6") == ["My setup", "Tools", "Verify", "Advanced"], "a page dragged two places right stays there: " + ", ".join(names("page", "--tab", "6")))
x, y = at(more, "page My setup")
drive("click", *at(s, "tab More"), "rclick", *at(spots("--tab", "6"), "page Tools"), "click", "%.1f" % (spots("--tab", "6")["page Tools"][0] + 40), "%.1f" % (float(y) + 4 + 17))
check(names("page", "--tab", "6") == ["Tools", "My setup", "Verify", "Advanced"], "Move left in the right-click menu")
perf = spots("--tab", "1")
drive("click", *at(s, "tab Performance"), "drag", *at(perf, "page Input lag"), "%.1f" % (perf["page Stutter"][0] - 30))
p = spots("--tab", "6")["page Tools"]
drive("click", *at(s, "tab More"), "rclick", "%.1f" % p[0], "%.1f" % p[1], "click", "%.1f" % (p[0] + 40), "%.1f" % (p[1] + 4 + 34 * 2 + 17))
check(names("page", "--tab", "6") == usual_pages and names("page", "--tab", "1") == ["Input lag", "Stutter"], "Usual order leaves the pages under other tabs alone")
# The update button: the same place and size with and without a newer version, inside the window, at every text size (the window
# is that many design units wide; maximized at 4K / 300% it is 1280 / zoom by 720 / zoom of them).
UPD = os.path.join(APP, "Data", "update.ini")
def newer(v):
    if v: open(UPD, "w").write("[Update]\r\nNewer=%s\r\n" % v)
    elif os.path.exists(UPD): os.remove(UPD)
def upd(*args):
    m = re.search(r"^update (.*)\|(-?[\d.]+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) of (\d+) (\d+)", shot("upd", *args), re.M)
    return (m.group(1), [float(v) for v in m.groups()[1:]]) if m else ("", [])
for pct in (70, 85, 100, 125, 150):
    zoom = 1280 / 1320 * (pct / 100 if pct <= 100 else 1 + (pct - 100) / 200)
    size = ["--settings", "--scale", "3", "--size", "%dx%d" % (1280 / zoom, 720 / zoom)]
    newer(""); plain, box = upd(*size)
    newer("99.99.99"); found, box2 = upd(*size)
    check((plain, found) == ("Check for updates", "Update to 99.99.99") and box and box == box2, "4K / 300%%, text %d%%: the button names a newer version and doesn't move" % pct)
    check(bool(box) and box[0] >= 0 and box[2] <= 280 and box[1] > 108 and box[3] <= box[5] - 56, "4K / 300%%, text %d%%: it fits above Add game" % pct)
    m = re.search(r"^startup (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) (-?[\d.]+) (\d)", shot("upd", *size), re.M)
    check(m is not None and float(m.group(1)) > 280 and float(m.group(3)) + 60 < box[4], "4K / 300%%, text %d%%: Check at startup fits in About" % pct)
    shut, opened = shot("upd", *size), shot("upd", *size, "--dialog", "credits")
    m = re.search(r"^spot license texts (-?[\d.]+) ", opened, re.M)
    check("spot credits " in shut and "spot license texts" not in shut and m is not None and float(m.group(1)) + 60 < box[4], "4K / 300%%, text %d%%: Credits is closed until opened, then fits" % pct)
newer("1.0.0"); check(upd()[0] == "Check for updates", "a version older than this one isn't offered")
newer("")
sb = re.search(r"settingsbtn (-?[\d.]+) (-?[\d.]+)", shot("upd", "--size", "1320x860"))
st = re.search(r"^startup (-?[\d.]+) (-?[\d.]+)", shot("upd", "--settings", "--size", "1320x860"), re.M)
flip = ["click", sb.group(1), sb.group(2), "click", str(float(st.group(1)) + 20), str(float(st.group(2)) + 10)]
drive(*flip); check(saved("CheckAtStartup") == "0" and re.search(r"^startup .* 0\s*$", shot("upd", "--settings"), re.M), "the Check at startup switch goes off and stays off")
drive(*flip); check(saved("CheckAtStartup") == "1", "and on again")
# A click on a switch's name flips it as the switch does; one beside the switch does nothing.
word = ["click", sb.group(1), sb.group(2), "click", str(float(st.group(1)) + 58), flip[5]]
title = ["click", sb.group(1), sb.group(2), "click", *at(spots("--settings"), "switch name Check at startup")]
drive(*word); check(saved("CheckAtStartup") == "1", "a click beside the switch leaves it alone")
drive(*title); check(saved("CheckAtStartup") == "0", "a click on its name turns it off")
drive(*title); check(saved("CheckAtStartup") == "1", "and on again")
ini = open(INI, "rb").read(); open(INI, "wb").write(ini.replace(b"[App]", b"[App]\r\nTabOrder=HDR,Gone,HDR,Overview", 1))
check(sorted(names("tab", "--tab", "0")) == sorted(usual) and names("tab", "--tab", "0")[0] == "HDR", "a saved order with unknown, missing and double names still shows every tab once")
open(INI, "wb").write(ini)
check("scskiller" in spots("--tab", "1") and "scskiller" not in spots("--tab", "7"), "SCSKiller is on the Stutter page, not under Tools too")
sel = lambda: open(SEL, "rb").read().replace(b"\0", b"") if os.path.exists(SEL) else b""
SEL = os.path.join(APP, "Data", "Games", "manual_8def512991de.ini")
before = sel()
stutter = spots("--tab", "1")
name = next(k for k in stutter if k.startswith("switch name "))
drive("click", *at(stutter, "tab Performance"), "click", *at(stutter, "page Stutter"), "click", *at(stutter, name))
check(sel() != before, "a click on a setting's name changes it: " + name[12:])
bar, over = spots("--tab", "11"), spots("--tab", "11", "--dialog", "presets")
check("change preset" in bar and not any(k.startswith("preset ") for k in bar), "other tabs show the preset bar, not the cards")
check([k for k in over if k.startswith("preset ")] == ["preset Off", "preset Fixes only", "preset Least stutter", "preset Recommended", "preset Max quality"], "Change preset opens all the presets")
drive("click", *at(s, "tab HDR"), "click", *at(bar, "change preset"), "click", *at(over, "preset Least stutter"))
check(re.search(rb"(?i)profile=5", sel()) is not None, "a preset picked from another tab is chosen")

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
