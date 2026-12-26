# The user's own files and lines, under Wine: whatever is in a game's settings files and folder that Surreal didn't put there
# is still there, byte for byte, after Apply, Restore, the in-game check, My setup and uninstall, also when something goes wrong halfway.
# Usage: python3 tests/test_files.py <wine runner script> <WINEPREFIX> <path to Surreal.exe>
import os, shutil, stat, subprocess, time
from harness import *

ENG, DP = os.path.join(OCFG, "Engine.ini"), os.path.join(OCFG, "DeviceProfiles.ini")
GF = os.path.join(DATA, "Games", HOL.replace(":", "_"))
G = os.path.join(C, "Games")
def hol(engine=None, ini=""):   # High On Life with this Engine.ini
    fresh(ini); run("--add", r"C:\Games\High On Life")
    if engine is not None: put(ENG, engine)
def apply(g, *args): return run("--apply", g, "--profile", "2", *args)
def round_trip(what, engine, *args):
    hol(engine); a = apply(HOL, *args); wrote = rb(ENG) != engine; r = run("--restore", HOL)
    check(a.startswith("applied") and wrote and r.startswith("restored") and rb(ENG) == engine, what)

# ---- a settings file that is there but can't be read (here: over Surreal's size limit) is an error, never an empty file
hol(b"[SystemSettings]\r\nr.Mine=1\r\n")
with open(ENG, "r+b") as f: f.truncate((1 << 30) + 1)
o = apply(HOL)
check(o.startswith("error") and os.path.getsize(ENG) == (1 << 30) + 1, "a settings file that can't be read is left alone, and Apply says so")
os.remove(ENG)
fresh(); un = add(r"C:\Games\Valley"); boot = os.path.join(G, "Valley", "Valley_Data", "boot.config")
with open(boot, "r+b") as f: f.truncate((1 << 30) + 1)
o = apply(un, "--pick", "u_gfxjobs=1")
check(o.startswith("error") and os.path.getsize(boot) == (1 << 30) + 1, "the same for a Unity game's boot.config")
os.remove(boot)
# no backup, no Apply
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); put(os.path.join(DATA, "Backups"))   # a file where the folder should go
o = apply(HOL)
check(o.startswith("error") and "backup" in o and rb(ENG) == b"[SystemSettings]\r\nr.Mine=1\r\n", "when the backup can't be made, Apply stops before it changes anything")
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); put(os.path.join(DATA, "Backups"))
o = apply(HOL, "--live", "1")
check("live installed" in o and not os.path.exists(os.path.join(BIN, "dwmapi.dll")), "and takes the in-game check it was turning on out again")
fresh(); un = add(r"C:\Games\Valley"); apply(un, "--pick", "u_gfxjobs=1"); applied = rb(boot); rec = os.path.join(DATA, "Games", un.replace(":", "_") + ".orig.txt"); had = rb(rec)
shutil.rmtree(os.path.join(DATA, "Backups")); put(os.path.join(DATA, "Backups"))
o = apply(un, "--pick", "u_gfxjobs=2")
check(o.startswith("error") and b"gfx-enable-gfx-jobs=1" in applied and rb(boot) == applied and rb(rec) == had, "the same for a Unity game, which keeps the settings it had")

# ---- a file in a format Surreal can't write
odd = os.path.join(OCFG, "Scalability.ini"); big = b"\xfe\xff" + "[x]\r\ny=1\r\n".encode("utf-16-be")
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); put(odd, big); a = apply(HOL); r = run("--restore", HOL)
check(a.startswith("applied") and r.startswith("restored") and rb(ENG) == b"[SystemSettings]\r\nr.Mine=1\r\n" and rb(odd) == big, "a file in a format Surreal can't write doesn't stop Apply or Restore for the others")

# ---- Surreal's blocks and the user's own lines around them
hol(b"[SystemSettings]\r\n; >>> Surreal (managed: Apply replaces everything up to the end marker)\r\nr.Old=1\r\n\r\n; a note\r\nr.Mine=1\r\n\r\n[Other]\r\nx=1\r\n")
run("--restore", HOL)
check(rb(ENG) == b"[SystemSettings]\r\n\r\n; a note\r\nr.Mine=1\r\n\r\n[Other]\r\nx=1\r\n", "a block that lost its end marker takes only its own lines with it")
round_trip("a line for the file's last section next to a new section", b"[/Script/Engine.Engine]\r\nbSmoothFrameRate=True\r\n", "--custom", r"[/Script/Engine.Engine]\nMyKey=1")
B, E = b"; >>> Surreal (managed: Apply replaces everything up to the end marker)\r\n", b"; <<< Surreal\r\n"
hol(b"[Other]\r\nx=1\r\n" + B + B + b"MyKey=1\r\n" + E + b"[SystemSettings]\r\nr.Old=1\r\n" + E); run("--restore", HOL)
check(rb(ENG) == b"[Other]\r\nx=1\r\n", "one block inside another, as 1.8.5 could write them, comes out whole")
hol(b"[Other]\r\nx=1\r\n"); apply(HOL); os.chmod(ENG, 0o644); put(ENG, rb(ENG) + b"r.Mine=1\r\n"); run("--restore", HOL)
check(rb(ENG) == b"[Other]\r\nx=1\r\n[/Script/Engine.StreamingSettings]\r\nr.Mine=1\r\n", "a line the user added under Surreal's new section keeps its section")
round_trip("line ends, blank lines and a missing last line end come back as they were", b"\n\n[SystemSettings]\nr.A=1\n\n\n\n[Other]\r\nx=1\n\n; end")
round_trip("a file in the old Windows encoding keeps its letters", "[Other]\r\nName=S\xe3o Jo\xe3o\r\n".encode("cp1252"))
GAMES = os.path.join(DATA, "Games")
for value, what in (("\u20ac5", "a value with letters of that encoding"), ("\u0416", "and one with letters it doesn't have")):
    fresh(); ds = add(r"C:\Games\Dead Space"); ish = os.path.join(G, "Dead Space", "ishimurapatch.ini"); old = "[Fix]\r\nName=S\xe3o\r\n".encode("cp1252"); put(ish, old)
    put(os.path.join(GAMES, ds.replace(":", "_") + ".custom.txt"), ("\ufeff[Ishimura:Fix]Key=" + value).encode())
    put(os.path.join(GAMES, ds.replace(":", "_") + ".ini"), "\ufeff[Selection]\r\nProfile=2\r\n".encode("utf-16-le"))
    run("--apply", ds); wrote = b"Key=" in rb(ish); run("--restore", ds)
    check(wrote and rb(ish) == old, what + " can be undone")
round_trip("a file that ends in blank lines", b"[SystemSettings]\r\nr.Mine=1\r\n\r\n\r\n")
hol(b""); apply(HOL); run("--restore", HOL)
check(rb(ENG) == b"", "an empty file of the game's stays")

# ---- the read-only flag
def ro(p): return not (os.stat(p).st_mode & stat.S_IWUSR)
for lock in ("0", "1"):
    hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); os.chmod(ENG, 0o444)
    apply(HOL, "--lock", lock); during = ro(ENG); run("--restore", HOL)
    check(during and ro(ENG) and rb(ENG) == b"[SystemSettings]\r\nr.Mine=1\r\n", "a file the user made read-only stays read-only (locking %s)" % ("on" if lock == "1" else "off"))
    os.chmod(ENG, 0o644)
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); apply(HOL); during = ro(ENG); apply(HOL); run("--restore", HOL)
check(during and not ro(ENG), "a file Surreal locked is unlocked by Restore")
own = os.path.join(C, "Chosen", "Saved", "Config", "Windows", "Engine.ini")   # the settings folder changes: what Surreal did in the old one says nothing about this one
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); apply(HOL); os.chmod(ENG, 0o644); shutil.rmtree(OCFG)
put(own, b"[SystemSettings]\r\nr.Mine=2\r\n"); os.chmod(own, 0o444)
put(os.path.join(DATA, "Surreal.ini"), rb(os.path.join(DATA, "Surreal.ini")) + b"\r\n[ConfigFolders]\r\n" + HOL.encode() + b"=C:\\Chosen\\Saved\\Config\\Windows\r\n")
apply(HOL, "--lock", "0"); wrote = b"Surreal" in rb(own); during = ro(own); run("--restore", HOL)
check(wrote and during and ro(own), "also when the game's settings folder changed since the last Apply")
os.chmod(own, 0o644); shutil.rmtree(os.path.join(C, "Chosen"))

# ---- the record of what was changed is saved before the change
fresh(); un = add(r"C:\Games\Valley"); before = rb(boot)
put(os.path.join(DATA, "Games", un.replace(":", "_") + ".orig.txt.surreal-tmp", "x"))   # a folder in the way: the record can't be saved
o = apply(un, "--pick", "u_gfxjobs=1")
check(o.startswith("error") and rb(boot) == before, "Unity: without a record of the original lines, nothing is changed")
fresh(); ds = add(r"C:\Games\Dead Space"); dsd = os.path.join(G, "Dead Space"); ish = os.path.join(dsd, "ishimurapatch.ini")
o = apply(ds, "--custom", "[Ishimura:Odd\tname]Key=1"); wrote = rb(ish) != rb(ish.replace(".ini", ".original")); run("--restore", ds)
check(wrote and rb(ish) == rb(ish.replace(".ini", ".original")), "a section name with a tab in it can be undone")
fresh(); ds = add(r"C:\Games\Dead Space"); small = b"[Fix]\r\nSuballocate=1\r\n"; put(ish, small)
apply(ds, "--custom", "[Ishimura:Extra]Key=1"); wrote = b"[Extra]" in rb(ish); run("--restore", ds)
check(wrote and rb(ish) == small, "Restore takes out the sections Surreal added")
fresh(); ds = add(r"C:\Games\Dead Space"); os.remove(ish)
apply(ds, "--custom", "[Ishimura:Extra]Key=1"); wrote = os.path.exists(ish); run("--restore", ds)
check(wrote and not os.path.exists(ish), "and a file Surreal created, sections and all")
fresh(); un = add(r"C:\Games\Valley"); mixed = b"gfx-enable-gfx-jobs=0\r\na=1\n\nb=2\r\nc=3"; put(boot, mixed)
apply(un, "--pick", "u_gfxjobs=1"); wrote = rb(boot) != mixed; run("--restore", un)
check(wrote and rb(boot) == mixed, "mixed line ends in boot.config come back as they were")

# ---- an Apply that fails halfway, before the game was ever applied
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); put(os.path.join(DP + ".surreal-tmp", "x"))   # DeviceProfiles.ini can't be written
o = apply(HOL)
check(o.count("error") and rb(ENG) == b"[SystemSettings]\r\nr.Mine=1\r\n" and not ro(ENG), "an Apply that fails halfway puts back the files it already changed")
proxy, u = os.path.join(BIN, "dwmapi.dll"), os.path.join(BIN, "ue4ss")
hol(b"[SystemSettings]\r\nr.Mine=1\r\n"); run("--my-save", HOL); run("--my-use", HOL, "--to", "0")
off = b"Surreal-mine-off" in rb(ENG); uninstall("keep")
check(off and rb(ENG) == b"[SystemSettings]\r\nr.Mine=1\r\n", "uninstall turns My setup's lines back on in a game that was never applied")

# ---- the in-game check and files already in the game's folder
hol(); mine = {os.path.join(u, "UE4SS-settings.ini"): b"[mine]\r\n", os.path.join(u, "Mods", "shared", "UEHelpers", "UEHelpers.lua"): b"-- mine"}
for p, d in mine.items(): put(p, d)
was = tree(u); o = apply(HOL, "--live", "1"); on = "live installed" in o; listed = rb(os.path.join(u, "Mods", "mods.txt")) or b""; apply(HOL, "--live", "0")
check(on and all(rb(p) == d for p, d in mine.items()) and not os.path.exists(proxy), "files that were already there aren't replaced, or deleted with the check")
check(b"ConsoleEnablerMod : 0" in listed and tree(u) == was, "and the console switch and Surreal's own mods.txt work the same there")
hol(); apply(HOL, "--live", "1"); os.remove(os.path.join(u, "UE4SS.dll"))   # an antivirus took it
o = apply(HOL, "--live", "0")
check(o.startswith("applied") and not os.path.exists(proxy) and not os.path.exists(u), "with UE4SS.dll gone, turning the check off still takes out the rest")
hol(); put(os.path.join(u, "UE4SS.dll")); mt = os.path.join(u, "Mods", "mods.txt"); theirs = b"; my list\nTheirMod : 1\n\n\nKeybinds : 1"
put(mt, theirs); apply(HOL, "--live", "1"); on = b"SurrealLive : 1" in rb(mt); apply(HOL, "--live", "0")
check(on and rb(mt) == theirs, "the user's own UE4SS gets its mods.txt back as it was")
hol(); put(os.path.join(u, "UE4SS.dll")); put(os.path.join(u, "Mods", "SurrealLive", "Scripts", "main.lua")); apply(HOL, "--live", "0")
check(tree(u) == ["UE4SS.dll"], "and no mods.txt when it had none")
hol(); apply(HOL, "--live", "1"); mark = os.path.join(u, "Surreal-installed.txt"); exe = os.path.join(BIN, "Oregon-Win64-Shipping.exe")
put(mark, rb(mark) + b"Oregon-Win64-Shipping.exe\n\\Games\\Valley\\Valley.exe\nue4ss\\../x\n"); apply(HOL, "--live", "0")
check(os.path.exists(exe) and os.path.exists(os.path.join(G, "Valley", "Valley.exe")) and not os.path.exists(proxy), "a changed list of files never makes Surreal delete the game's own")
# in use when it should come out: Restore says so
hol(); apply(HOL, "--live", "1")
held = subprocess.Popen([W, "cmd"], stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
held.stdin.write(('cmd /k 2>>"C:%s"\r\n' % proxy[len(C):].replace("/", "\\")).encode()); held.stdin.flush(); time.sleep(2)   # a window that keeps the file open
o = run("--restore", HOL); still = os.path.exists(proxy); held.stdin.close(); held.wait(); run("--restore", HOL)
check(still and "couldn't be removed" in o, "Restore says when the in-game check couldn't be removed")
check(not os.path.exists(proxy) and not os.path.exists(u), "and the next Restore finishes it")

# ---- My setup
prev = GF + ".mysetup-previous.Engine.ini"
hol(b"[SystemSettings]\r\nr.First=1\r\n"); run("--my-save", HOL); put(ENG, b"[SystemSettings]\r\nr.Second=1\r\n"); run("--my-save", HOL); run("--my-save", HOL)
check(rb(prev) == b"[SystemSettings]\r\nr.First=1\r\n", "saving the same My setup twice keeps the previous copy")
run("--my-use", HOL, "--to", "0"); run("--entries", HOL, "--custom", "r.Typed=1"); run("--my-use", HOL, "--to", "1"); run("--my-use", HOL, "--to", "2")
check(b"r.Typed=1" in rb(ENG), "Advanced lines typed while Game's own is in use come along to Surreal's settings")
SEC = "[/Script/Engine.Engine]"
hol(b""); run("--my-save", HOL); apply(HOL, "--custom", SEC + r"\nA=1"); run("--my-use", HOL, "--to", "0"); run("--entries", HOL, "--custom", r"r.Typed=1\n" + SEC + r"\nB=2\n[SystemSettings]\nr.Late=3")
run("--my-use", HOL, "--to", "2"); t, sec, at = rb(ENG).decode(), "", {}
for l in t.splitlines():
    if l.startswith("["): sec = l
    elif "=" in l: at[l] = sec
check([at.get(k) for k in ("A=1", "B=2", "r.Typed=1", "r.Late=3")] == [SEC, SEC, "[SystemSettings]", "[SystemSettings]"], "each under the section it was typed under")

# ---- the player's own choices when their files can't be read for a moment (here: over Surreal's size limit), and what saves over them
cust, sel = GF + ".custom.txt", GF + ".ini"
hol(b""); run("--entries", HOL, "--custom", "r.Typed=1", "--pick", "ca=0")
before = rb(sel)
with open(cust, "r+b") as f: f.truncate((1 << 30) + 1)
run("--entries", HOL, "--pick", "vignette=0"); o = apply(HOL)
check(o.startswith("error") and os.path.exists(cust) and os.path.getsize(cust) == (1 << 30) + 1 and rb(sel) == before and not rb(ENG), "a click while the Advanced lines can't be read saves nothing over them")
with open(cust, "r+b") as f: f.truncate(3 + len("r.Typed=1"))
check("r.Typed=1" in run("--entries", HOL), "and they are back once the file can be read")
runs = GF + ".runs.txt"; put(runs, b"history")
with open(runs, "r+b") as f: f.truncate((1 << 30) + 1)
csv = os.path.join(APP, "f.csv"); put(csv, b"Application,ProcessID,MsBetweenPresents\r\n" + b"Game.exe,1,16.0\r\n" * 400)
o = run("--analyze", "C:\\" + NAME + "\\f.csv", "--exe", "Game.exe", "--game", HOL)
check(o.startswith("frames") and os.path.getsize(runs) == (1 << 30) + 1, "nor do stutter results over the earlier ones")
os.remove(runs)
fresh(); un = add(r"C:\Games\Valley"); own = rb(boot); apply(un, "--pick", "u_gfxjobs=1"); applied = rb(boot); rec = os.path.join(DATA, "Games", un.replace(":", "_") + ".orig.txt"); had = rb(rec)
with open(rec, "r+b") as f: f.truncate((1 << 30) + 1)
o = apply(un, "--pick", "u_gfxjobs=2"); run("--uninstall-silent", "delete"); time.sleep(6)
kept = os.path.exists(rec)
if kept:
    with open(rec, "r+b") as f: f.truncate(len(had))
check(o.startswith("error") and rb(boot) == applied and kept and rb(rec) == had, "without the record of the game's own lines, Apply changes nothing and uninstall keeps it")

# ---- the proof test, and Ishimura Patch's loader
hol(b""); run("--proof", "on", "--game", HOL); apply(HOL, "--custom", "r.ScreenPercentage=70")
t = rb(ENG).decode().replace("\r", "")
check("\nr.ScreenPercentage=25" in t and t.rindex("r.ScreenPercentage=25") > t.rindex("r.ScreenPercentage=70"), "Apply leaves a running proof test in charge")
fresh(); ds = add(r"C:\Games\Dead Space"); a, b = os.path.join(dsd, "winmm.dll"), os.path.join(dsd, "dinput8.dll")
apply(ds); run("--ishimura-switch", ds); switched = os.path.exists(b); os.rename(b, a); uninstall("keep")
check(switched and os.path.exists(a) and not os.path.exists(b), "uninstall leaves a loader the user renamed back alone")

# ---- Surreal.exe in a folder with other things in it
hol(); docs = ["README.txt", "LICENSE.txt", "THIRD-PARTY-NOTICES.txt", "README.old.txt", "LICENSE.old.txt"]
for f in docs: put(os.path.join(APP, f), b"about something else")
run("--list"); uninstall("delete")
check(all(rb(os.path.join(APP, f)) == b"about something else" for f in docs), "uninstall leaves another program's README and license files")
theirs = ["other.ini", "Games/save.dat", "Games/notes.txt", "Backups/2026/a.txt", "Cache/thumbs.db", "Cache/PresentMon/other.exe", "Cache/UE4SS/mine/a.txt", "Logs/other.log",
          "Measure/other.csv", "Reports/other.txt", "update/other.zip", "update/new/a.txt", "settings.pre-update/other.ini", "Other/deep/a.txt"]
for mode in ("keep", "delete"):
    hol(b""); apply(HOL, "--live", "1"); un = add(r"C:\Games\Valley"); apply(un, "--pick", "u_gfxjobs=1")
    for f in theirs: put(os.path.join(DATA, f), b"another program's")
    for f in ("update.ini", "update/swapped.txt", "update/version.txt", "settings.pre-update/Surreal.ini", "settings.pre-update/Games/steam_1.ini", "Cache/PresentMon/PresentMon-2.6.0-x64.exe", "Logs/surreal.log.old", "Measure/run-1-1.csv", "Reports/steam_1.hidden-settings.txt"): put(os.path.join(DATA, f), b"")
    was = len(tree(DATA)); uninstall(mode)
    check(was > len(theirs) + 20 and tree(DATA) == sorted(theirs) and all(rb(os.path.join(DATA, f)) == b"another program's" for f in theirs), "uninstall (%s) takes only Surreal's own files out of a Data folder it shares" % mode)
shutil.rmtree(APP)
done()
