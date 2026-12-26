#!/bin/sh
# Runs the tests in this folder against one exe under Wine: the C++ version (build it with ./build.sh) or the Rust one.
# Usage: rust/tests/run_all.sh <path to Surreal.exe or Surreal-Rust.exe>
# Needs Wine, Xvfb, python3, a MinGW compiler and, for the Lua test, lupa. SURREAL_TEST_NEXT: see test_window.py. Every line that says FAIL or SKIP is shown.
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
tests="run_tests test_mysetup test_safety"
# Rust version only: its window, and the normal version's own file and game tests.
case "$EXE" in *Rust*) tests="$tests test_window test_files test_games test_lua_mod" ;; esac
for t in $tests; do
  echo "== $t"
  case $t in test_files|test_games) f=run_main.py; a=$t ;; *) f=$t.py; a= ;; esac
  timeout 1500 python3 $f "$OUT/wine.sh" "$WINEPREFIX" "$EXE" $a > "$OUT/$t.txt" 2>&1 || fail=1
  echo "$(grep -c '^PASS' "$OUT/$t.txt") passed"
  grep -E '^(FAIL|SKIP)' "$OUT/$t.txt"
  tail -1 "$OUT/$t.txt"
done
exit $fail
