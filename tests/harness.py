# Shared by test_safety.py and test_files.py: a fresh copy of Surreal with the made-up games, and its command line.
# Arguments of those tests: <wine runner script> <WINEPREFIX> <path to Surreal.exe>
import getpass, os, sys, shutil, subprocess, time

W, PFX, EXE = sys.argv[1], sys.argv[2], sys.argv[3]
C = os.path.join(PFX, "drive_c")
WUSER = getpass.getuser()   # Wine names the profile folder after the Linux user (root here, runner on GitHub)
NAME = "surreal-" + os.path.basename(sys.argv[0])[5:9]   # surreal-safe, surreal-file
APP, DATA = os.path.join(C, NAME), os.path.join(C, NAME, "Data")
LOCAL = os.path.join(C, "users", WUSER, "AppData", "Local")
HOL, HB = "manual:8def512991de", "manual:c383ce3ae00f"
OCFG = os.path.join(LOCAL, "Oregon", "Saved", "Config", "WindowsNoEditor")
BIN = os.path.join(C, "Games", "High On Life", "Oregon", "Binaries", "Win64")
fails = 0
def check(cond, what):
    global fails
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1
def run(*args, **env):
    out = os.path.join(APP, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "90", W, os.path.join(APP, "Surreal.exe"), *args, "--out", "C:\\" + NAME + "\\o.txt"], cwd=APP,
                   env=dict(os.environ, **env), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""
def rb(p): return open(p, "rb").read() if os.path.exists(p) else None
def put(p, data=b"mine"):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "wb").write(data)
def tree(d): return sorted(os.path.relpath(os.path.join(r, f), d).replace(os.sep, "/") for r, _, fs in os.walk(d) for f in fs)
def fresh(ini=""):   # a new copy of Surreal, and every game as installed
    for p in ["Hellblade2", "Oregon", "Arena", "End", "SwGame", "DeadIsland"]: shutil.rmtree(os.path.join(LOCAL, p), ignore_errors=True)
    shutil.rmtree(APP, ignore_errors=True); os.makedirs(APP)
    shutil.copy(EXE, APP)
    subprocess.run([sys.executable, os.path.join(os.path.dirname(__file__), "make_fixtures.py"), PFX, DATA], check=True, stdout=subprocess.DEVNULL)
    put(os.path.join(DATA, "Surreal.ini"), ("[App]\r\nFirstRunDone=1\r\n" + ini).encode())
def add(path): return run("--add", path).split()[1]
def uninstall(mode):   # then waits for Surreal.exe to delete itself, a few seconds later
    run("--uninstall-silent", mode)
    for _ in range(60):
        if not os.path.exists(os.path.join(APP, "Surreal.exe")): return True
        time.sleep(0.25)
    return False
def done():
    print("%d failed" % fails)
    sys.exit(1 if fails else 0)
