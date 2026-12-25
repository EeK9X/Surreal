#!/bin/sh
# Runs the tests in this folder against one exe under Wine: the C++ version (build it with ./build.sh) or the Rust one.
# Usage: rust/tests/run_all.sh <path to Surreal.exe or Surreal-Rust.exe>
# Needs Wine, Xvfb and python3. Every line that says FAIL or SKIP is shown.
EXE=$(realpath "$1") || exit 2
cd "$(dirname "$0")" || exit 2
OUT=${TEST_OUT:-$PWD/../target/tests}; mkdir -p "$OUT"
OUT=$(realpath "$OUT")
WINE=${WINE:-$(command -v /opt/wine-stable/bin/wine || command -v wine)}
export WINEPREFIX=${WINEPREFIX:-$OUT/wineprefix} WINEDLLOVERRIDES="mscoree,mshtml=" WINEDEBUG=-all
if [ -z "$DISPLAY" ]; then
  Xvfb :98 -screen 0 1920x1080x24 >/dev/null 2>&1 &
  X=$!; trap 'kill $X' EXIT; export DISPLAY=:98; sleep 1
fi
[ -d "$WINEPREFIX/drive_c/windows" ] || timeout 300 "$WINE" wineboot -u >/dev/null 2>&1 || true
printf '#!/bin/sh\nexec "%s" "$@"\n' "$WINE" > "$OUT/wine.sh"; chmod +x "$OUT/wine.sh"
fail=0
for t in run_tests test_mysetup test_safety; do
  echo "== $t"
  timeout 1500 python3 $t.py "$OUT/wine.sh" "$WINEPREFIX" "$EXE" > "$OUT/$t.txt" 2>&1 || fail=1
  echo "$(grep -c '^PASS' "$OUT/$t.txt") passed"
  grep -E '^(FAIL|SKIP)' "$OUT/$t.txt"
  tail -1 "$OUT/$t.txt"
done
exit $fail
