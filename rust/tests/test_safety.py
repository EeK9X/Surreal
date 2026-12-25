# Safety tests under Wine: the settings backup next to the user's own files, uninstall when a game can't be restored,
# anti-cheat added by a game update, a UE4SS copy that fails or isn't the official file, the user's own UE4SS mods,
# the settings folder picked for a game, and backups that go back completely.
# Usage: python3 rust/tests/test_safety.py <wine runner script> <WINEPREFIX> <path to Surreal.exe or Surreal-Rust.exe>
import getpass, os, shutil, subprocess, time
from common import N, NORMAL, PFX, VERSION, W, check, finish, fixtures, install, run_in

C = os.path.join(PFX, "drive_c")
WUSER = getpass.getuser()   # Wine names the profile folder after the Linux user (root here, runner on GitHub)
APP, DATA = os.path.join(C, "surreal-safe"), os.path.join(C, "surreal-safe", "Data")
LOCAL = os.path.join(C, "users", WUSER, "AppData", "Local")
ROAM = os.path.join(C, "users", WUSER, "AppData", "Roaming", N.COPY)
HOL, HB = "manual:8def512991de", "manual:c383ce3ae00f"
OCFG = os.path.join(LOCAL, "Oregon", "Saved", "Config", "WindowsNoEditor")
BIN = os.path.join(C, "Games", "High On Life", "Oregon", "Binaries", "Win64")
def run(*args, **env): return run_in(APP, *args, **env)
def rb(p): return open(p, "rb").read() if os.path.exists(p) else None
def put(p, data=b"mine"):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "wb").write(data)
def tree(d): return sorted(os.path.relpath(os.path.join(r, f), d).replace(os.sep, "/") for r, _, fs in os.walk(d) for f in fs)
def fresh(ini=""):   # a new copy of Surreal, and every game as installed
    for p in ["Hellblade2", "Oregon", "Arena", "End", "SwGame"]: shutil.rmtree(os.path.join(LOCAL, p), ignore_errors=True)
    shutil.rmtree(APP, ignore_errors=True); install(APP)
    fixtures(DATA)
    put(os.path.join(DATA, "Surreal.ini"), ("[App]\r\nFirstRunDone=1\r\n" + ini).encode())
def add(path): return run("--add", path).split()[1]
def uninstall(mode):   # then waits for Surreal.exe to delete itself, a few seconds later
    if "--uninstall-silent" in N.MISSING: return False
    run("--uninstall-silent", mode)
    for _ in range(60):
        if not os.path.exists(os.path.join(APP, N.EXE)): return True
        time.sleep(0.25)
    return False

# ---- settings backup in a folder with the user's own files
DOCS = os.path.join(C, "MyDocs")
def docs():
    shutil.rmtree(DOCS, ignore_errors=True)
    for f in ["thesis.docx", "Photos/a.jpg", "Games/my-save.txt", "Games/screenshots.ini"]: put(os.path.join(DOCS, f))
    return tree(DOCS)
shutil.rmtree(ROAM, ignore_errors=True)
fresh(); mine = docs()
run("--add", r"C:\Games\High On Life")
o = run("--backup-to", r"C:\MyDocs")
own = os.path.join(DOCS, N.COPY)
check(lambda: o.startswith("done C:\\MyDocs\\" + N.COPY) and os.path.exists(os.path.join(own, "Surreal.ini")), "the copy goes into its own Settings folder", "--backup-to")
run("--apply", HOL, "--profile", "2")
gf = HOL.replace(":", "_") + ".ini"
check(lambda: os.path.exists(os.path.join(own, "Games", gf)), "a game's settings are copied too", "--backup-to")
os.remove(os.path.join(DATA, "Games", gf))
run("--apply", add(r"C:\Games\Hellblade2"), "--profile", "1")
check(lambda: not os.path.exists(os.path.join(own, "Games", gf)), "a game's settings deleted in Surreal are deleted from the copy", "--backup-to")
check(lambda: all(f in tree(DOCS) for f in mine), "the user's own files next to the copy stay", "--backup-to")
uninstall("delete")
check(lambda: tree(DOCS) == mine and not os.path.exists(own), "delete everything takes the copy and none of the user's files", "--backup-to --uninstall-silent")

# 1.8.3 and older kept the copy in the picked folder itself
fresh("[Backup]\r\nFolder=C:\\MyDocs\r\n"); mine = docs()
put(os.path.join(DOCS, "Surreal settings backup.txt"))
run("--add", r"C:\Games\High On Life"); run("--apply", HOL, "--profile", "2")
check(lambda: os.path.exists(os.path.join(DOCS, "Games", gf)) and all(f in tree(DOCS) for f in mine), "a backup folder from 1.8.3 keeps working and keeps the user's files", "--backup-to")
fresh(); run("--restore-from", r"C:\MyDocs")
check(lambda: os.path.exists(os.path.join(DATA, "Games", gf)) and not os.path.exists(os.path.join(DATA, "Games", "my-save.txt")), "it can be restored, without the user's files", "--backup-to --restore-from")
uninstall("delete")
check(lambda: tree(DOCS) == mine, "delete everything leaves a 1.8.3 backup folder with only the user's files", "--backup-to --uninstall-silent")

# a new copy of Surreal never writes over an earlier backup
fresh(); shutil.rmtree(ROAM, ignore_errors=True)
put(os.path.join(ROAM, "Surreal.ini"), b"[App]\r\nTheme=light\r\n"); put(os.path.join(ROAM, "Games", "steam_1.ini"), b"[Selection]\r\nProfile=3\r\n"); put(os.path.join(ROAM, "Surreal settings backup.txt"))
o = run("--backup-to", "C:\\users\\" + WUSER + "\\AppData\\Roaming\\" + N.COPY)
prev = [d for d in os.listdir(ROAM) if d.startswith("Previous ")]
check(lambda: len(prev) == 1 and rb(os.path.join(ROAM, prev[0], "Surreal.ini")) == b"[App]\r\nTheme=light\r\n" and os.path.exists(os.path.join(ROAM, prev[0], "Games", "steam_1.ini")) and "Previous" in o, "starting fresh moves the earlier backup aside", "--backup-to")
run("--backup-to", "C:\\users\\" + WUSER + "\\AppData\\Roaming\\" + N.COPY)
check(lambda: len([d for d in os.listdir(ROAM) if d.startswith("Previous ")]) == 1, "choosing the same folder again moves nothing", "--backup-to")
o = run("--backup-to", r"C:\surreal-safe\Data")
check(lambda: o.startswith("error"), "a backup inside Surreal's own Data folder is refused", "--backup-to")
uninstall("delete")
check(lambda: not os.path.exists(ROAM), "delete everything takes the earlier backup too", "--backup-to --uninstall-silent")

# ---- uninstall when a game's file can't be put back: the record of the original lines stays
fresh(); un = add(r"C:\Games\Valley")
run("--apply", un, "--profile", "2", "--pick", "u_gfxjobs=1")
boot = os.path.join(C, "Games", "Valley", "Valley_Data", "boot.config")
put(boot + ".surreal-tmp/x")   # a folder where Surreal writes its new file first, so writing fails
went = uninstall("keep")
rec = os.path.join(DATA, "Games", un.replace(":", "_") + ".orig.txt")
check(lambda: went and os.path.exists(rec) and os.path.isdir(os.path.join(DATA, "Backups")), "uninstall keeps the Data folder when a game couldn't be restored", "--uninstall-silent")
shutil.rmtree(boot + ".surreal-tmp"); install(APP)
uninstall("delete")
check(lambda: rb(boot) == rb(boot.replace("boot.config", "boot.original")) and not os.path.exists(DATA), "a second uninstall finishes the job", "--uninstall-silent")

# a folder whose name reads like a Windows variable: uninstall deletes Surreal there, not somewhere else
ODD = os.path.join(C, "Apps & %OS% 100%"); shutil.rmtree(ODD, ignore_errors=True); install(ODD)
if "--uninstall-silent" not in N.MISSING:
    subprocess.run(["timeout", "90", W, os.path.join(ODD, N.EXE), "--uninstall-silent", "delete"], cwd=ODD, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(60):
        if not os.path.exists(ODD): break
        time.sleep(0.25)
check(lambda: not os.path.exists(ODD), "uninstall works from a folder with % and & in its name", "--uninstall-silent")
shutil.rmtree(ODD, ignore_errors=True)

# ---- the in-game check
eac = os.path.join(C, "Games", "High On Life", "EasyAntiCheat")
u, proxy = os.path.join(BIN, "ue4ss"), os.path.join(BIN, "dwmapi.dll")
fresh(); run("--add", r"C:\Games\High On Life")
run("--apply", HOL, "--profile", "2", "--live", "1")
check(os.path.exists(proxy), "in-game check on, no anti-cheat yet")
put(os.path.join(eac, "Settings.json"), b"{}")
check("pending 1 " in run("--entries", HOL), "a game update added anti-cheat: a change is waiting to be applied")
run("--apply", HOL, "--profile", "2")
check(not os.path.exists(proxy) and not os.path.exists(u), "Apply takes the in-game check out of a game that has anti-cheat now")
check("pending 0 " in run("--entries", HOL), "nothing is waiting after that")
shutil.rmtree(eac)
# mods the user added to Surreal's UE4SS
run("--apply", HOL, "--profile", "2", "--live", "1")
put(os.path.join(u, "Mods", "TheirMod", "Scripts", "main.lua")); mt = os.path.join(u, "Mods", "mods.txt")
put(mt, rb(mt) + b"TheirMod : 1\r\n")
run("--apply", HOL, "--profile", "2", "--live", "0")
check(tree(u) == ["Mods/TheirMod/Scripts/main.lua", "Mods/mods.txt"] and not os.path.exists(proxy), "turning the check off keeps the user's own mods and takes out the rest")
run("--apply", HOL, "--profile", "2", "--live", "1")
check(b"TheirMod : 1" in rb(mt) and N.MOD.encode() + b" : 1" in rb(mt), "turning it on again keeps their mod switched on")
put(os.path.join(u, "Mods", N.MOD, "list.txt.surreal-tmp", "x"))   # a folder where the new list is written first
o = run("--apply", HOL, "--profile", "2", "--live", "1", "--custom", "[wrong")
check("Couldn't write" in o and "Some Advanced lines were skipped" in o and "a [ without" in o, "Apply reports both the in-game check's problem and the skipped lines")
run("--entries", HOL, "--custom", " ")
shutil.rmtree(u); os.remove(proxy)
# a copy that fails halfway leaves nothing behind
put(os.path.join(u, "UE4SS-settings.ini", "x"))   # a folder in the way of a file
o = run("--apply", HOL, "--profile", "2", "--live", "1")
check("live error" in o and not os.path.exists(proxy) and not os.path.exists(os.path.join(u, "UE4SS.dll")), "a UE4SS copy that fails is taken out again")
shutil.rmtree(u, ignore_errors=True)
# only the official file, completely unpacked
os.remove(os.path.join(DATA, "Cache", "UE4SS", "v4.0.0.ok"))
put(os.path.join(APP, "fake.zip"), b"PK\5\6" + b"\0" * 18)
o = run("--apply", HOL, "--profile", "2", "--live", "1", SURREAL_TEST_UE4SS_ZIP=r"C:\surreal-safe\fake.zip")
check("didn't match the official file" in o and not os.path.exists(proxy), "a UE4SS file that isn't the official one is refused, and an unchecked folder isn't used")

# ---- the settings folder picked for a game
pickd = os.path.join(C, "Chosen", "Saved", "Config", "Windows"); os.makedirs(pickd, exist_ok=True)
fresh("[ConfigFolders]\r\n" + HOL + "=C:\\Chosen\\Saved\\Config\\Windows\r\n")
run("--add", r"C:\Games\High On Life"); hb = add(r"C:\Games\Hellblade2")
lst = {l.split("|")[0]: l.split("|") for l in run("--list").splitlines()}
check(lst[HOL][5] == "C:\\Chosen\\Saved\\Config\\Windows\\" and lst[HOL][6] == "confirmed", "a picked settings folder is used after a restart")
fresh(); run("--add", r"C:\Games\High On Life"); add(r"C:\Games\Hellblade2")
for d in ["Oregon", "Hellblade2"]: shutil.rmtree(os.path.join(LOCAL, d))
put(os.path.join(LOCAL, "OddName", "Saved", "Config", "Windows", "GameUserSettings.ini"), b"[x]\r\n")
o = run("--find-config", HOL, "--selected", HB)
ini = (rb(os.path.join(DATA, "Surreal.ini")) or b"").decode()
check("OddName" in o.split("|")[0] and "OddName" not in o.split("|")[1] and HOL + "=" in ini.split("[ConfigFolders]")[-1], "a folder found by starting a game goes to that game, not the one selected since")
shutil.rmtree(os.path.join(LOCAL, "OddName"))
# another folder picked after an Apply: Surreal's lines leave the first one
fresh(); run("--add", r"C:\Games\High On Life"); run("--apply", HOL, "--profile", "2")
had = os.path.exists(os.path.join(OCFG, "Engine.ini"))
gdk = os.path.join(C, "Chosen", "Saved", "Config", "WinGDK"); put(os.path.join(gdk, "GameUserSettings.ini"), b"[x]\r\n")
put(os.path.join(DATA, "Surreal.ini"), rb(os.path.join(DATA, "Surreal.ini")) + b"\r\n[ConfigFolders]\r\n" + HOL.encode() + b"=C:\\Chosen\\Saved\\Config\\WinGDK\r\n")
run("--apply", HOL, "--profile", "2")
check(had and os.listdir(OCFG) == ["GameUserSettings.ini"] and os.path.exists(os.path.join(gdk, "Engine.ini")), "after picking another settings folder, Apply takes Surreal's lines out of the first one")
check(b"[WinGDK DeviceProfile]" in (rb(os.path.join(gdk, "DeviceProfiles.ini")) or b""), "a picked WinGDK folder gets the Xbox app's device profile")

# ---- backups
def backups(g):
    d = os.path.join(DATA, "Backups", g.replace(":", "_"))
    return sorted(os.listdir(d)) if os.path.exists(d) else []
fresh(); un, bf = add(r"C:\Games\Valley"), add(r"C:\Games\Battlefield")
run("--apply", un, "--profile", "2", "--pick", "u_gfxjobs=1")
applied, original, n = rb(boot), rb(boot.replace("boot.config", "boot.original")), backups(un)
time.sleep(1.1); run("--restore", un)
new = [b for b in backups(un) if b not in n] or ["none"]
check(rb(boot) == original and new[0] != "none" and rb(os.path.join(DATA, "Backups", un.replace(":", "_"), new[0], "boot.config")) == applied, "Restore on a Unity game makes a backup first")
run("--restore-backup", un, "--stamp", new[0])
check(rb(boot) == applied, "that backup goes back as it was")
o = run("--restore-backup", un, "--stamp", "20010101-000000")
check(o.startswith("error") and rb(boot) == applied, "a backup that isn't there changes nothing")
run("--restore", un)
check(rb(boot) == original, "and Restore still undoes Surreal's lines in it")
run("--proof", "on", "--game", bf)
check(len(backups(bf)) == 1, "the proof test makes a backup first")
run("--proof", "off", "--game", bf)

fresh(); run("--add", r"C:\Games\High On Life")
eng, dp = os.path.join(OCFG, "Engine.ini"), os.path.join(OCFG, "DeviceProfiles.ini")
put(eng, b"[SystemSettings]\r\nr.Mine=1\r\n")
run("--apply", HOL, "--profile", "2", "--live", "1")
o = run("--restore-backup", HOL)
check(o.startswith("backup restored") and rb(eng) == b"[SystemSettings]\r\nr.Mine=1\r\n" and not os.path.exists(dp), "an Unreal backup goes back without Surreal's lines or files left over")
check(not os.path.exists(proxy), "and without the in-game check")
check("pending 0 " not in run("--entries", HOL, "--profile", "2"), "after a backup, Surreal's settings can be applied again")
b2 = backups(HOL)
run("--apply", HOL, "--profile", "2"); time.sleep(1.1); run("--apply", HOL, "--profile", "1")
with_lines = [b for b in backups(HOL) if b not in b2][-1]
run("--restore-backup", HOL, "--stamp", with_lines); had = os.path.exists(dp)
run("--restore", HOL)
check(had and not os.path.exists(dp) and rb(eng) == b"[SystemSettings]\r\nr.Mine=1\r\n", "a backup with Surreal's lines in it can still be undone completely")

# Ishimura Patch removed before Restore: its settings still get their own values back
fresh(); ds = add(r"C:\Games\Dead Space"); dsd = os.path.join(C, "Games", "Dead Space")
run("--apply", ds, "--profile", "2")
os.remove(os.path.join(dsd, "ishimurapatch.asi"))
changed = rb(os.path.join(dsd, "ishimurapatch.ini")) != rb(os.path.join(dsd, "ishimurapatch.original"))
run("--restore", ds)
check(changed and rb(os.path.join(dsd, "ishimurapatch.ini")) == rb(os.path.join(dsd, "ishimurapatch.original")), "Restore puts back Ishimura Patch's settings after the patch was removed")

# ---- a game where the normal Surreal is at work: this preview changes nothing there
if VERSION == "rust":
    theirs = ("[SystemSettings]\r\n" + NORMAL.BEGIN + ": Apply replaces everything up to the end marker)\r\nr.FilmGrain=0\r\n" + NORMAL.END).encode()
    fresh(); run("--add", r"C:\Games\High On Life"); put(eng, theirs)
    before = tree(OCFG)
    o = [run("--apply", HOL, "--profile", "2", "--live", "1"), run("--proof", "on", "--game", HOL), run("--my-save", HOL), run("--my-use", HOL, "--to", "0")]
    check(all(x.startswith("error") for x in o), "a game with the normal Surreal's lines is refused")
    check(rb(eng) == theirs and tree(OCFG) == before and not os.path.exists(proxy), "and nothing in it changes")
    fresh(); run("--add", r"C:\Games\High On Life")
    theirs = os.path.join(BIN, "ue4ss", "Mods", NORMAL.MOD, "Scripts", "main.lua"); put(theirs); put(os.path.join(BIN, "ue4ss", "UE4SS.dll"), b"MZ")
    before = tree(BIN), tree(OCFG)
    check(run("--apply", HOL, "--profile", "2", "--live", "1").startswith("error") and (tree(BIN), tree(OCFG)) == before, "the same with the normal Surreal's in-game check")

shutil.rmtree(DOCS, ignore_errors=True); shutil.rmtree(os.path.join(C, "Chosen"), ignore_errors=True)
finish("safety")
