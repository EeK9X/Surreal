# Update check and install under Wine, against a local stand-in for GitHub (tests/update_server.py).
# Covers: no Authorization header ever sent (public repository), an old version's saved token removed, up to date,
# newer, offline, unsafe file name, SHA-256 mismatch, wrong version inside the zip, install with settings backup,
# GitHub's hourly limit (the plain address takes over; both limited; a replaced zip), clean-up by the new copy,
# uninstall removes leftovers.
# Also: missing checksum, an interrupted swap undone at the next start, and a new version that doesn't start (rolled back).
# Usage: python3 tests/test_update.py <wine runner> <WINEPREFIX> <Surreal.exe> <Surreal.exe built as 9.9.9> <fake tar.exe> <broken 9.9.9 exe>
import hashlib, json, os, shutil, socket, subprocess, sys, time, zipfile

W, PFX, EXE, EXE9, TAR, BROKEN = sys.argv[1:7]
C = os.path.join(PFX, "drive_c")
APP = os.path.join(C, "surreal-upd")
SRV = os.path.join(C, "surreal-upd-server")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1

def free_port():
    s = socket.socket(); s.bind(("127.0.0.1", 0)); p = s.getsockname()[1]; s.close(); return p
PORT, DEAD = free_port(), free_port()
ENV = {k: v for k, v in os.environ.items() if k.lower() not in ("http_proxy", "https_proxy", "all_proxy", "no_proxy")}
def run(*args, port=None):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    env = dict(ENV, SURREAL_TEST_UPDATE_BASE="http://127.0.0.1:%d/" % (port or PORT))
    subprocess.run(["timeout", "120", W, os.path.join(APP, "Surreal.exe"), *args, "--out", r"C:\surreal-upd\o.txt"], cwd=APP, env=env,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read().strip() if os.path.exists(out) else ""
def publish(version, zipname=None, sha=None, exe=EXE9):
    zipname = zipname or "Surreal-%s-portable.zip" % version
    zp = os.path.join(SRV, "Surreal-%s-portable.zip" % version)
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_STORED) as z:   # stored: the test tar.exe doesn't inflate
        z.write(exe, "Surreal/Surreal.exe")
        z.writestr("Surreal/README.txt", "new readme of Surreal\r\n")
    real = hashlib.sha256(open(zp, "rb").read()).hexdigest()
    json.dump({"version": version, "notes": "Test notes.\nSecond line.", "zip": zipname, "sha256": real if sha is None else sha}, open(os.path.join(SRV, "latest.json"), "w"))
    return real
def rb(p): return open(p, "rb").read()

shutil.rmtree(APP, ignore_errors=True); shutil.rmtree(SRV, ignore_errors=True)
os.makedirs(os.path.join(APP, "Data", "Games")); os.makedirs(SRV)
shutil.copy(EXE, APP)
open(os.path.join(APP, "README.txt"), "w").write("old readme of Surreal\r\n")
open(os.path.join(APP, "Data", "Surreal.ini"), "w").write("[App]\r\nFirstRunDone=1\r\nTheme=light\r\n")
open(os.path.join(APP, "Data", "Games", "steam_1.ini"), "w").write("[Game]\r\nId=x\r\n")
sysdir = os.path.join(C, "windows", "system32")
had_tar = os.path.exists(os.path.join(sysdir, "tar.exe"))
if not had_tar: shutil.copy(TAR, os.path.join(sysdir, "tar.exe"))
server = subprocess.Popen([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "update_server.py"), SRV, str(PORT)])
time.sleep(1)
try:
    publish("1.3.0", exe=EXE)
    # an access token saved by an older version (private repository) is removed at start; other keys stay
    open(os.path.join(APP, "Data", "update.ini"), "w").write("[Update]\r\nTokenEnc=0123abcd\r\nToken=github_pat_old\r\nChannel=stable\r\n")
    o = run("--update-check")
    ui = rb(os.path.join(APP, "Data", "update.ini")).decode("utf-16", "ignore") + rb(os.path.join(APP, "Data", "update.ini")).decode("latin-1")
    check("TokenEnc" not in ui and "github_pat_old" not in ui and "Channel" in ui, "an old saved token is removed, other update settings kept")
    open(os.path.join(APP, "Data", "update.ini"), "w").write("[Update]\r\nTokenEnc=0123abcd\r\n")
    run("--list")
    check(not os.path.exists(os.path.join(APP, "Data", "update.ini")), "update.ini holding only an old token is deleted")
    check(o == "uptodate 1.3.0", "same version: up to date (" + o + ")")
    lg = open(os.path.join(SRV, "requests.log")).read()
    check("/contents/latest.json auth=no accept=application/vnd.github.raw+json" in lg and "auth=yes" not in lg, "asks the contents API for the raw latest.json, with no Authorization header")
    # offline
    o = run("--update-check", port=DEAD)
    check(o.startswith("error") and "couldn't reach GitHub" in o, "offline: says GitHub couldn't be reached")
    # newer
    publish("9.9.9")
    o = run("--update-check")
    check(o.startswith("newer 9.9.9 Surreal-9.9.9-portable.zip ") and "Test notes." in o, "newer version found with its notes")
    # unsafe name
    publish("9.9.9", zipname="../Surreal.exe")
    o = run("--update-check")
    check(o.startswith("error") and "unexpected file" in o, "latest.json naming anything but Surreal-<version>-portable.zip is refused")
    # no checksum published
    publish("9.9.9", sha="")
    o = run("--update-check")
    check(o.startswith("error") and "checksum" in o, "latest.json without a SHA-256 is refused")
    # bad checksum
    before = rb(os.path.join(APP, "Surreal.exe"))
    publish("9.9.9", sha="0" * 64)
    o = run("--update-install")
    check(o.startswith("error") and "SHA-256" in o and rb(os.path.join(APP, "Surreal.exe")) == before and not os.path.exists(os.path.join(APP, "Data", "update")), "checksum mismatch: nothing installed, download removed")
    # the zip holds a different version than latest.json says
    publish("9.8.0", exe=EXE)   # newer than this build, but the exe inside is this build
    o = run("--update-install")
    check(o.startswith("error") and "not 9.8.0" in o and rb(os.path.join(APP, "Surreal.exe")) == before, "a zip with another version inside is refused")
    # GitHub's hourly limit: the API says no, so the plain address gives the file, and the API is asked once
    def limit(**kw):
        for f, code in (("limited", kw.get("api")), ("limited-plain", kw.get("plain"))):
            p = os.path.join(SRV, f)
            if code is not None: open(p, "w").write(str(code))
            elif os.path.exists(p): os.remove(p)
        open(os.path.join(SRV, "requests.log"), "w").close()
    def asked(path): return sum(l.startswith(path) for l in open(os.path.join(SRV, "requests.log")))
    publish("9.9.9")
    limit()
    run("--update-check")
    check(asked("/contents/") == 1 and asked("/plain/") == 0, "API works: the plain address isn't asked")
    for code in (403, 429):
        limit(api=code)
        o = run("--update-check")
        check(o.startswith("newer 9.9.9 ") and asked("/contents/") == 1 and asked("/plain/latest.json") == 1, "API limited (%d): the newer version is found at the plain address, the API asked once" % code)
    for code in (429, 0):
        limit(api=403, plain=code)
        o = run("--update-check")
        check(o.startswith("error") and "limiting requests" in o, "API limited, plain address %s: says GitHub is limiting requests (%s)" % ("limited too" if code else "gives no answer", o))
    limit(api=403)
    publish("9.9.9", sha="0" * 64)
    o = run("--update-install")
    check(o.startswith("error") and "SHA-256" in o and rb(os.path.join(APP, "Surreal.exe")) == before, "API limited: a zip from the plain address with the wrong checksum is refused")
    publish("9.9.9")
    # latest.json still names a zip that a newer publish has replaced
    zp = os.path.join(SRV, "Surreal-9.9.9-portable.zip")
    for code in (None, 403):
        limit(api=code)
        os.rename(zp, zp + ".gone")
        o = run("--update-install")
        os.rename(zp + ".gone", zp)
        check(o.startswith("error") and "again in 5 minutes" in o and rb(os.path.join(APP, "Surreal.exe")) == before and not os.path.exists(os.path.join(APP, "Data", "update")), "zip replaced (API %s): says to check again in 5 minutes, nothing changed" % ("limited" if code else "works"))
    limit(api=403)
    o = run("--update-install")
    check(o == "installed 9.9.9" and asked("/contents/") == 2 and asked("/plain/") == 2, "API limited: check and install both finish from the plain address (" + o + ")")
    limit()
    # back to this build for the normal install below
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))
    for f in ("Surreal.old.exe", "README.old.txt"): os.remove(os.path.join(APP, f))
    open(os.path.join(APP, "README.txt"), "w").write("old readme of Surreal\r\n")
    for d in ("update", "settings.pre-update"): shutil.rmtree(os.path.join(APP, "Data", d))
    # install
    open(os.path.join(SRV, "requests.log"), "w").close()
    publish("9.9.9")
    o = run("--update-install")
    check(o == "installed 9.9.9", "update installed (" + o + ")")
    check(rb(os.path.join(APP, "Surreal.exe")) == rb(EXE9) and rb(os.path.join(APP, "Surreal.old.exe")) == before, "new Surreal.exe in place, the old one kept as Surreal.old.exe until restart")
    check(open(os.path.join(APP, "README.txt")).read().startswith("new readme") and os.path.exists(os.path.join(APP, "README.old.txt")), "the other files are replaced too")
    check(os.path.exists(os.path.join(APP, "Data", "settings.pre-update", "Surreal.ini")) and os.path.exists(os.path.join(APP, "Data", "settings.pre-update", "Games", "steam_1.ini")), "settings backed up before the swap")
    check("Theme=light" in open(os.path.join(APP, "Data", "Surreal.ini")).read(), "settings kept")
    lg = open(os.path.join(SRV, "requests.log")).read()
    check("/contents/Surreal-9.9.9-portable.zip auth=no" in lg and "/raw/Surreal-9.9.9-portable.zip auth=no" in lg, "the zip comes through the contents API and the file host's redirect, with no Authorization header")
    # the new copy starts and cleans up
    run("--list")
    check(not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "README.old.txt")) and not os.path.exists(os.path.join(APP, "Data", "update")), "the new copy removes the old files and the download")
    o = run("--update-check")
    check(o == "uptodate 9.9.9", "after the update: up to date")
    # the real restart: the old copy starts the new one with /updated <pid>, which waits for it, cleans up and opens
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))   # back to 1.3.0, then update again with a restart
    open(os.path.join(SRV, "requests.log"), "w").close()
    o = run("--update-install", "--restart")
    check(o == "installed 9.9.9\nrestarted", "install and restart (" + o.replace("\n", " / ") + ")")
    for _ in range(40):
        if not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "Data", "update")): break   # the folder goes last
        time.sleep(0.5)
    check(not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "Data", "update")), "the restarted new version removed the old files")
    lgf = os.path.join(APP, "Data", "Logs", "surreal.log")
    check(os.path.exists(lgf) and "Surreal 9.9.9 started" in open(lgf, encoding="utf-8", errors="ignore").read(), "the new version started")
    subprocess.run(["timeout", "30", W, "taskkill", "/f", "/im", "Surreal.exe"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2)
    # an interrupted swap (no version.txt) is undone at the next start
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))
    open(os.path.join(APP, "README.txt"), "w").write("old readme of Surreal\r\n")
    publish("9.9.9")
    o = run("--update-install")
    os.remove(os.path.join(APP, "Data", "update", "version.txt"))
    run("--list")   # this start finds the half-done swap and undoes it
    check(rb(os.path.join(APP, "Surreal.exe")) == before and open(os.path.join(APP, "README.txt")).read().startswith("old readme") and not os.path.exists(os.path.join(APP, "Data", "update")), "an interrupted update is rolled back at the next start")
    run("--list")
    check(not os.path.exists(os.path.join(APP, "Surreal.failed.exe")) and not os.path.exists(os.path.join(APP, "Surreal.old.exe")), "the roll-back's leftovers are removed at the following start")
    # a new version that doesn't start is rolled back
    publish("9.9.9", exe=BROKEN)
    o = run("--update-install", "--restart")
    check("didn't start properly" in o and rb(os.path.join(APP, "Surreal.exe")) == before and open(os.path.join(APP, "README.txt")).read().startswith("old readme"), "a new version that doesn't start: the old one is put back (" + o.replace("\n", " / ") + ")")
    run("--list")
    check(not any(f.endswith((".old.exe", ".failed.exe", ".old.txt", ".failed.txt")) for f in os.listdir(APP)), "no leftovers after that roll-back")
    # Surreal.exe in a folder with another program's files
    data = [os.path.join(APP, "Data", *f.split("/")) for f in ("update/other.zip", "update/new/a.txt", "settings.pre-update/other.ini", "settings.pre-update/Games/save.dat")]
    for f in data: os.makedirs(os.path.dirname(f), exist_ok=True); open(f, "w").write("about something else\r\n")
    for f in ("README.txt", "LICENSE.old.txt"): open(os.path.join(APP, f), "w").write("about something else\r\n")
    publish("9.9.9")
    o = run("--update-install"); run("--list")
    check(o == "installed 9.9.9" and all(rb(os.path.join(APP, f)) == b"about something else\r\n" for f in ("README.txt", "LICENSE.old.txt")) and not os.path.exists(os.path.join(APP, "README.old.txt")), "an update leaves another program's README and license files in the same folder")
    check(all(rb(f) == b"about something else\r\n" for f in data) and not os.path.exists(os.path.join(APP, "Data", "update", "swapped.txt")), "and its files in a Data folder both use")
    for f in data: os.remove(f)
    os.rmdir(os.path.dirname(data[1]))
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))
    # uninstall removes leftovers of an update
    shutil.copy(EXE, os.path.join(APP, "Surreal.old.exe"))
    run("--uninstall-silent", "delete")
    time.sleep(6)
    check(not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "Data")), "uninstall removes the old version's files")
finally:
    server.terminate()
    if not had_tar: os.remove(os.path.join(sysdir, "tar.exe"))
print("update tests: %d failed" % fails)
sys.exit(1 if fails else 0)
