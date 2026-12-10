#!/bin/sh
# Builds Surreal and packs the portable zip and the builds branch's update file:
#   dist/Surreal-<version>-portable.zip and dist/latest.json ({"version","notes","zip","sha256"}).
# Release notes for latest.json: tools/notes.txt if present (plain text, one change per line).
set -e
cd "$(dirname "$0")/.."
./build.sh
V=$(awk '/define SURREAL_VER_(MAJOR|MINOR|PATCH) /{v=v (v==""?"":".") $3} END{print v}' src/version.h)
rm -rf dist && mkdir -p dist/Surreal
cp build/Surreal.exe dist/Surreal/
sed 's/$/\r/' README.md > dist/Surreal/README.txt
sed 's/$/\r/' LICENSE.txt > dist/Surreal/LICENSE.txt
sed 's/$/\r/' THIRD-PARTY-NOTICES.txt > dist/Surreal/THIRD-PARTY-NOTICES.txt
(cd dist && python3 -c "
import zipfile, os
z = zipfile.ZipFile('Surreal-$V-portable.zip', 'w', zipfile.ZIP_DEFLATED)
for f in sorted(os.listdir('Surreal')): z.write(os.path.join('Surreal', f))
z.close()")
python3 - "$V" <<'PY'
import hashlib, json, os, sys
v = sys.argv[1]
z = "Surreal-%s-portable.zip" % v
notes = open("tools/notes.txt", encoding="utf-8").read().strip() if os.path.exists("tools/notes.txt") else ""
sha = hashlib.sha256(open(os.path.join("dist", z), "rb").read()).hexdigest()
json.dump({"version": v, "notes": notes, "zip": z, "sha256": sha}, open("dist/latest.json", "w", encoding="utf-8"), indent=2)
print("latest.json:", v, sha)
PY
ls -la dist/*.zip dist/latest.json
