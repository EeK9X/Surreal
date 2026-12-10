#!/bin/sh
# Simplify-pass guard: fails when a function declared in a header is never used outside its own declaration and
# definition (dead code). Unused static functions are caught by the compiler (-Wunused-function in build.sh).
# Usage: tools/unused.sh
cd "$(dirname "$0")/.."
fail=0
for f in $(grep -hoE '^[A-Za-z_][A-Za-z0-9_:<>,\* &]*[ \*&]([a-z_][a-z0-9_]*)\(' src/*.h | sed -E 's/.*[ \*&]([a-z_][a-z0-9_]*)\($/\1/' | sort -u); do
  n=$(cat src/*.cpp src/*.c src/*.h | grep -ow "$f" | wc -l)
  if [ "$n" -le 2 ]; then echo "FAIL: $f is declared but never used"; fail=1; fi
done
[ $fail = 0 ] && echo "ok: no unused functions"
exit $fail
