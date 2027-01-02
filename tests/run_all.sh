#!/bin/sh
# Builds Surreal and runs every test under Wine on Linux (the same steps CI runs).
# Needs: mingw-w64, Wine (WineHQ stable), Xvfb, python3 with lupa. Usage: tests/run_all.sh [fast]
#   fast: build, rule checks and the Lua mod test only (what draft pull requests run).
set -e
cd "$(dirname "$0")/.."
ROOT=$(pwd)
bash tools/lint.sh
sh tools/unused.sh
bash tools/release-due-test.sh
./build.sh >/dev/null
python3 tests/test_lua_mod.py | tail -1
[ "$1" = "fast" ] && exit 0

WINE=${WINE:-$(command -v /opt/wine-stable/bin/wine || command -v wine)}
export WINEPREFIX=${WINEPREFIX:-$ROOT/build/wineprefix} WINEDLLOVERRIDES="mscoree,mshtml=" WINEDEBUG=-all
if [ -z "$DISPLAY" ]; then Xvfb :99 -screen 0 1920x1080x24 >/dev/null 2>&1 & export DISPLAY=:99; sleep 1; fi
[ -d "$WINEPREFIX/drive_c/windows" ] || timeout 300 "$(dirname "$WINE")/wineboot" -u >/dev/null 2>&1 || true
W="$ROOT/build/wine.sh"
printf '#!/bin/sh\nexec "%s" "$@"\n' "$WINE" > "$W"; chmod +x "$W"

# Helpers for the update and safety tests: a 9.9.9 build that expects the PresentMon stand-in, that stand-in, a tar.exe
# stand-in and a 9.9.9 exe that doesn't start.
T="$ROOT/build/t"; rm -rf "$T"; mkdir -p "$T/src"
cp -r src res build.sh "$T/src/"
sed -i 's/SURREAL_VER_MAJOR [0-9]*/SURREAL_VER_MAJOR 9/; s/SURREAL_VER_MINOR [0-9]*/SURREAL_VER_MINOR 9/; s/SURREAL_VER_PATCH [0-9]*/SURREAL_VER_PATCH 9/' "$T/src/src/version.h"
x86_64-w64-mingw32-gcc -O2 -s -municode -o "$T/presentmon.exe" tests/fake_presentmon.c
sed -i "s/PM_SHA = \"[0-9a-f]*\"/PM_SHA = \"$(sha256sum "$T/presentmon.exe" | cut -d' ' -f1)\"/" "$T/src/src/measure.cpp"
(cd "$T/src" && ./build.sh >/dev/null && cp build/Surreal.exe "$T/Surreal-9.9.9.exe")
x86_64-w64-mingw32-gcc -O2 -s -o "$T/tar.exe" tests/fake_tar.c
x86_64-w64-mingw32-windres tests/fake_broken.rc -O coff -o "$T/broken.o"
x86_64-w64-mingw32-gcc -s -o "$T/broken.exe" tests/fake_broken.c "$T/broken.o"
x86_64-w64-mingw32-gcc -O2 -s -municode -o "$T/ui_window.exe" tests/ui_window.c -luser32 -lgdi32
x86_64-w64-mingw32-gcc -O2 -s -municode -o "$T/ui_drive.exe" tests/ui_drive.c -luser32
x86_64-w64-mingw32-gcc -O2 -s -municode -o "$T/ui_uninstall.exe" tests/ui_uninstall.c -luser32
V=$(awk '/define SURREAL_VER_(MAJOR|MINOR|PATCH) /{v=v (v==""?"":".") $3} END{print v}' src/version.h)

fail=0
for t in "tests/run_tests.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_mysetup.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_presets.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_safety.py $W $WINEPREFIX build/Surreal.exe $T/Surreal-9.9.9.exe $T/presentmon.exe" \
         "tests/test_files.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_games.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_layout.py $W $WINEPREFIX build/Surreal.exe" \
         "tests/test_ui.py $W $WINEPREFIX build/Surreal.exe $T/ui_window.exe $V $T/ui_uninstall.exe $T/ui_drive.exe" \
         "tests/test_update.py $W $WINEPREFIX build/Surreal.exe $T/Surreal-9.9.9.exe $T/tar.exe $T/broken.exe $T/ui_drive.exe"; do
  echo "== $t" | cut -d' ' -f1-2
  timeout 1500 python3 $t > "$T/out.txt" 2>&1 || fail=1
  grep -c '^PASS' "$T/out.txt" | sed 's/$/ passed/'
  grep -A3 '^FAIL' "$T/out.txt" | grep '^FAIL\|^  ' || true   # with the details a test prints under a failure
  tail -1 "$T/out.txt"
done
exit $fail
