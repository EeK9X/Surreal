# Shared by the tests in this folder, so the same checks run against the C++ and the Rust version: the names each version
# uses, starting the exe, counting. Which version it is comes from SURREAL_TEST_VERSION ("cpp" or "rust"), else from the
# name of the exe.
import os, shutil, subprocess, sys
from types import SimpleNamespace

W, PFX, EXE = sys.argv[1], sys.argv[2], sys.argv[3]
VERSION = os.environ.get("SURREAL_TEST_VERSION") or ("rust" if "rust" in os.path.basename(EXE).lower() else "cpp")

VERSIONS = {
    "cpp": SimpleNamespace(
        EXE="Surreal.exe",
        BEGIN="; >>> Surreal (managed", END="; <<< Surreal\r\n",      # around the lines Surreal writes
        PROOF_END="; <<< Surreal proof test",
        LINE_OFF=";Surreal-off: ", MINE_OFF=";Surreal-mine-off: ",    # in front of the user's lines that are off
        MOD="SurrealLive",                                            # the in-game check's mod
        COPY="Surreal Settings",                                      # folder of the settings backup
        MISSING=[]),                                                  # switches this version doesn't have
    "rust": SimpleNamespace(
        EXE="Surreal-Rust.exe",
        BEGIN="; >>> SurrealRust (managed", END="; <<< SurrealRust\r\n",
        PROOF_END="; <<< SurrealRust proof test",
        LINE_OFF=";SurrealRust-off: ", MINE_OFF=";SurrealRust-mine-off: ",
        MOD="SurrealRustLive",
        COPY="Surreal-Rust Settings",
        # The window and the shared app code own these. Take a switch out here once the exe has it: its checks then run.
        MISSING=["--shot", "--textsize", "--uninstall-silent", "--backup-to", "--restore-from"]),
}
N, NORMAL = VERSIONS[VERSION], VERSIONS["cpp"]
fails = skips = 0

def check(cond, what, needs=None):
    # needs: the switches this check is about, with the condition as a function. A version without one says SKIP, never PASS.
    global fails, skips
    missing = [s for s in (needs or "").split() if s in N.MISSING]
    if missing:
        skips += 1
        print("SKIP %s (needs %s)" % (what, " ".join(missing)), flush=True)
        return
    if callable(cond): cond = cond()
    print(("PASS " if cond else "FAIL ") + what, flush=True)
    if not cond: fails += 1

def install(app):
    os.makedirs(app, exist_ok=True)
    shutil.copy(EXE, os.path.join(app, N.EXE))

def fixtures(data):
    here = os.path.dirname(os.path.abspath(__file__))
    subprocess.run([sys.executable, os.path.join(here, "..", "..", "tests", "make_fixtures.py"), PFX, data], check=True, stdout=subprocess.DEVNULL)

NOTE = "Settings and data of Surreal-Rust. Uninstall in the app removes them.\r\n"
def own_data(data):
    # Settings put there by a test: without this note the Rust version takes the folder for the normal version's.
    note = os.path.join(data, "about this folder.txt")
    if VERSION == "rust" and os.path.isdir(data) and not os.path.exists(note): open(note, "w", newline="").write(NOTE)

def run_in(app, *args, **env):
    # What the exe wrote; empty when it wrote nothing. A switch it doesn't have would open the window: not started.
    if any(a in N.MISSING for a in args): return ""
    own_data(os.path.join(app, "Data"))
    out = os.path.join(app, "o.txt")
    if os.path.exists(out): os.remove(out)
    subprocess.run(["timeout", "90", W, os.path.join(app, N.EXE), *args, "--out", "C:\\%s\\o.txt" % os.path.basename(app)], cwd=app,
                   env=dict(os.environ, **env), stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    return open(out, encoding="utf-8").read() if os.path.exists(out) else ""

def text_of(p):
    # A text file and its encoding (the two versions write their own files in different ones).
    raw = open(p, "rb").read()
    enc = "utf-16" if raw[:2] == b"\xff\xfe" else "utf-8-sig" if raw[:3] == b"\xef\xbb\xbf" else "utf-8"
    return raw.decode(enc), enc

def finish(name):
    print("%s: %d failed, %d skipped (%s version)" % (name, fails, skips, VERSION))
    sys.exit(1 if fails else 0)
