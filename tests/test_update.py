# Update check and install under Wine, against a local stand-in for GitHub (tests/update_server.py).
# Covers: no Authorization header ever sent (public repository), an old version's saved token removed, up to date,
# newer, offline, unsafe file name, SHA-256 mismatch, wrong version inside the zip, install with settings backup,
# GitHub's hourly limit, clean-up by the new copy, uninstall removes leftovers.
# Also: missing checksum, an interrupted swap undone at the next start, and a new version that doesn't start (rolled back).
# Usage: python3 tests/test_update.py <wine runner> <WINEPREFIX> <Surreal.exe> <Surreal.exe built as 9.9.9> <fake tar.exe> <broken 9.9.9 exe>
import hashlib, http.server, json, os, shutil, socket, subprocess, sys, threading, time, zipfile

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
PORT, DEAD, LIMIT = free_port(), free_port(), free_port()
class Limited(http.server.BaseHTTPRequestHandler):   # GitHub when the hourly limit for unsigned requests is used up
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(403); self.send_header("Content-Length", "2"); self.end_headers(); self.wfile.write(b"{}")
threading.Thread(target=http.server.ThreadingHTTPServer(("127.0.0.1", LIMIT), Limited).serve_forever, daemon=True).start()
ENV = {k: v for k, v in os.environ.items() if k.lower() not in ("http_proxy", "https_proxy", "all_proxy", "no_proxy")}
def run(*args, port=None):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    env = dict(ENV, SURREAL_TEST_UPDATE_BASE="http://127.0.0.1:%d/contents/" % (port or PORT))
    subprocess.run(["timeout", "120", W, os.path.join(APP, "Surreal.exe"), *args, "--out", r"C:\surreal-upd\o.txt"], cwd=APP, env=env,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read().strip() if os.path.exists(out) else ""
def publish(version, zipname=None, sha=None, exe=EXE9):
    zipname = zipname or "Surreal-%s-portable.zip" % version
    zp = os.path.join(SRV, "Surreal-%s-portable.zip" % version)
    with zipfile.ZipFile(zp, "w", zipfile.ZIP_STORED) as z:   # stored: the test tar.exe doesn't inflate
        z.write(exe, "Surreal/Surreal.exe")
        z.writestr("Surreal/README.txt", "new readme\r\n")
    real = hashlib.sha256(open(zp, "rb").read()).hexdigest()
    json.dump({"version": version, "notes": "Test notes.\nSecond line.", "zip": zipname, "sha256": real if sha is None else sha}, open(os.path.join(SRV, "latest.json"), "w"))
    return real
def rb(p): return open(p, "rb").read()

shutil.rmtree(APP, ignore_errors=True); shutil.rmtree(SRV, ignore_errors=True)
os.makedirs(os.path.join(APP, "Data", "Games")); os.makedirs(SRV)
shutil.copy(EXE, APP)
open(os.path.join(APP, "README.txt"), "w").write("old readme\r\n")
open(os.path.join(APP, "Data", "Surreal.ini"), "w").write("[App]\r\nFirstRunDone=1\r\nTheme=light\r\n")
open(os.path.join(APP, "Data", "Games", "x.ini"), "w").write("[Game]\r\nId=x\r\n")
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
    check(o == "uptodate 1.3.0", "same version: up to date, without any sign-in (" + o + ")")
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
    # GitHub's hourly limit for unsigned requests
    o = run("--update-check", port=LIMIT)
    check(o.startswith("error") and "hourly limit" in o, "GitHub's hourly limit: says to try again later")
    # install
    open(os.path.join(SRV, "requests.log"), "w").close()
    publish("9.9.9")
    o = run("--update-install")
    check(o == "installed 9.9.9", "update installed (" + o + ")")
    check(rb(os.path.join(APP, "Surreal.exe")) == rb(EXE9) and rb(os.path.join(APP, "Surreal.old.exe")) == before, "new Surreal.exe in place, the old one kept as Surreal.old.exe until restart")
    check(open(os.path.join(APP, "README.txt")).read().startswith("new readme") and os.path.exists(os.path.join(APP, "README.old.txt")), "the other files are replaced too")
    check(os.path.exists(os.path.join(APP, "Data", "settings.pre-update", "Surreal.ini")) and os.path.exists(os.path.join(APP, "Data", "settings.pre-update", "Games", "x.ini")), "settings backed up before the swap")
    check("Theme=light" in open(os.path.join(APP, "Data", "Surreal.ini")).read(), "settings kept")
    lg = open(os.path.join(SRV, "requests.log")).read()
    check("/contents/Surreal-9.9.9-portable.zip auth=no" in lg and "/raw/Surreal-9.9.9-portable.zip auth=no" in lg, "the zip comes through the contents API and the file host's redirect, with no Authorization header")
    # the new copy starts and cleans up
    run("--list")
    check(not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "README.old.txt")) and not os.path.exists(os.path.join(APP, "Data", "update")), "the new copy removes the old files and the download")
    o = run("--update-check")
    check(o == "uptodate 9.9.9", "after the update: up to date")
    # the real restart: the old copy starts the new one with /updated <pid>, which waits for it, cleans up and opens
    shutil.copy(os.path.join(APP, "Surreal.exe"), os.path.join(APP, "keep9.exe"))
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))   # back to 1.3.0, then update again with a restart
    open(os.path.join(SRV, "requests.log"), "w").close()
    o = run("--update-install", "--restart")
    check(o == "installed 9.9.9\nrestarted", "install and restart (" + o.replace("\n", " / ") + ")")
    for _ in range(40):
        if not os.path.exists(os.path.join(APP, "Surreal.old.exe")): break
        time.sleep(0.5)
    check(not os.path.exists(os.path.join(APP, "Surreal.old.exe")) and not os.path.exists(os.path.join(APP, "Data", "update")), "the restarted new version removed the old files")
    lgf = os.path.join(APP, "Data", "Logs", "surreal.log")
    check(os.path.exists(lgf) and "Surreal 9.9.9 started" in open(lgf, encoding="utf-8", errors="ignore").read(), "the new version started")
    subprocess.run(["timeout", "30", W, "taskkill", "/f", "/im", "Surreal.exe"], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(2)
    os.remove(os.path.join(APP, "keep9.exe"))
    # an interrupted swap (no version.txt) is undone at the next start
    shutil.copy(EXE, os.path.join(APP, "Surreal.exe"))
    open(os.path.join(APP, "README.txt"), "w").write("old readme\r\n")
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
