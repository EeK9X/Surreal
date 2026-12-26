#!/bin/sh
# Builds the preview and packs what goes on the rust-builds branch into rust/target/dist: the zip, latest.json, README.md.
# Usage: sh rust/package.sh "<what is new, one line per change>"
set -e
cd "$(dirname "$0")"
[ -n "$1" ] || { sed -n 2,3p "$0"; exit 2; }
sh appkit/kit.sh check
sh appkit/kit.sh build
exe=target/x86_64-pc-windows-gnu/release/Surreal-Rust.exe
if strings -a "$exe" | grep -i -E '/home/|/root|[a-z]:\\users\\[a-z]'; then echo "a folder of this PC is in the exe"; exit 1; fi
# Only DLLs that come with Windows.
if x86_64-w64-mingw32-objdump -p "$exe" | grep 'DLL Name' | grep -i -E 'libgcc|libwinpthread|libstdc|vcruntime|msvcp'; then exit 1; fi
rm -rf target/dist
NOTES="$1" python3 - "$exe" <<'PY'
import hashlib, json, os, re, sys, zipfile
exe = sys.argv[1]
version = re.search(r'^version = "(.+)"', open("app/Cargo.toml").read(), re.M)[1]
os.makedirs("target/dist")
name = "Surreal-Rust-%s-portable.zip" % version
crlf = lambda p: open(p, "rb").read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
files = {"Surreal-Rust.exe": open(exe, "rb").read(), "README.txt": crlf("README.txt"), "LICENSE.txt": b"The license of Surreal (Rust preview)\r\n\r\n" + crlf("../LICENSE.txt"),
         "THIRD-PARTY.txt": crlf("appkit/THIRD-PARTY.txt"), "THIRD-PARTY-NOTICES.txt": crlf("../THIRD-PARTY-NOTICES.txt")}
with zipfile.ZipFile("target/dist/" + name, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    for f, data in sorted(files.items()):
        z.writestr(zipfile.ZipInfo("Surreal-Rust/" + f, (2026, 1, 1, 0, 0, 0)), data, zipfile.ZIP_DEFLATED)
data = open("target/dist/" + name, "rb").read()
json.dump({"version": version, "notes": os.environ["NOTES"], "zip": name, "sha256": hashlib.sha256(data).hexdigest()},
          open("target/dist/latest.json", "w", encoding="utf-8"), indent=2)
print(name, len(data), "bytes")
PY
cp builds-README.md target/dist/README.md
