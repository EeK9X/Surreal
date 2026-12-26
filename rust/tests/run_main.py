# Runs a test from the normal version's tests folder against the Rust version, with the Rust version's names put in, so
# both versions are held to the same checks. Uninstall goes through the real dialogs.
# Usage: python3 run_main.py <wine runner script> <WINEPREFIX> <Surreal-Rust.exe> <test_files|test_games>
import os, re, subprocess, sys, tempfile, time, types
HERE = os.path.dirname(os.path.abspath(__file__))
MAIN = os.path.join(HERE, "..", "..", "tests")
test = sys.argv.pop(4)
import common
from common import EXE, N, PFX, W, own_data

NAMES = [("; >>> Surreal (", "; >>> SurrealRust ("), ("; <<< Surreal", "; <<< SurrealRust"), ("Surreal-mine-off", "SurrealRust-mine-off"),
         ("Surreal-installed.txt", "SurrealRust-installed.txt"), ("SurrealLive", N.MOD), ("Surreal.exe", N.EXE)]
# Not for this version: only the normal version's 1.8.5 ever wrote a block inside a block.
# This version tells its update files by their text, not by their name: test_window.py checks a shared Data folder.
SKIP = ["one block inside another, as 1.8.5 could write them, comes out whole"] + ["uninstall (%s) takes only Surreal's own files out of a Data folder it shares" % m for m in ("keep", "delete")]
def source(name):
    text = open(os.path.join(MAIN, name + ".py"), encoding="utf-8").read()
    for a, b in NAMES: text = text.replace(a, b)
    return text
def module(name):
    m = types.ModuleType(name); m.__file__ = os.path.join(MAIN, name + ".py")
    exec(compile(source(name), m.__file__, "exec"), m.__dict__); return m

sys.argv[0] = os.path.join(MAIN, test + ".py")   # its name becomes part of the folder Surreal runs in
H = sys.modules["harness"] = module("harness")
check = H.check
H.check = lambda ok, what: print("SKIP " + what, flush=True) if what in SKIP else check(ok, what)
main_run = H.run
def run(*args, **kw):
    own_data(H.DATA)
    return main_run(*args, **kw)
H.run = run
DRIVE = os.path.join(tempfile.mkdtemp(), "drive.exe")
subprocess.run(["x86_64-w64-mingw32-gcc", "-O2", "-s", "-municode", "-o", DRIVE, os.path.join(HERE, "drive.c")], check=True)
def uninstall(mode):
    steps = ["dlg:100" if mode == "keep" else "dlg:101"]
    if mode == "keep":   # a copy is on already, so nothing asks for a folder
        os.makedirs(os.path.join(PFX, "drive_c", "kept", N.COPY), exist_ok=True)
        open(os.path.join(H.APP, "Data", "backup.txt"), "w").write("Path = C:\\kept\\" + N.COPY)
    r = subprocess.run(["timeout", "60", W, DRIVE, "C:\\%s\\%s" % (H.NAME, N.EXE), "start:--uninstall", *steps, "dlg:1", "ended"], cwd=H.APP, capture_output=True, text=True)
    if r.returncode: print("    uninstall:", "; ".join(r.stdout.split("\n")))
    for _ in range(60):
        if not os.path.exists(os.path.join(H.APP, N.EXE)): return True
        time.sleep(0.25)
    return False
H.uninstall = uninstall
exec(compile(source(test), sys.argv[0], "exec"), {"__name__": "__main__", "__file__": sys.argv[0]})
