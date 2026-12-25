#!/bin/sh
# Simplify-pass guard: fails on dead code the compiler doesn't report. A function declared in a header needs a use besides its
# declaration and definition; a struct field, enum value or #define in a header needs one besides its declaration.
# Unused static functions are caught by the compiler (-Wunused-function in build.sh).
# Usage: tools/unused.sh
cd "$(dirname "$0")/.."
fail=0
for f in $(grep -hoE '^[A-Za-z_][A-Za-z0-9_:<>,\* &]*[ \*&]([a-z_][a-z0-9_]*)\(' src/*.h | sed -E 's/.*[ \*&]([a-z_][a-z0-9_]*)\($/\1/' | sort -u); do
  n=$(cat src/*.cpp src/*.c src/*.h | grep -ow "$f" | wc -l)
  if [ "$n" -le 2 ]; then echo "FAIL: $f is declared but never used"; fail=1; fi
done
python3 - <<'PY' || fail=1
import glob, re, sys
text = {f: re.sub(r'"(?:\\.|[^"\\\n])*"|//.*', '""', open(f, encoding="utf-8").read()) for f in glob.glob("src/*.[ch]") + glob.glob("src/*.cpp")}
words = re.findall(r"\w+", "\n".join(text.values()))
names = set()
for f in (f for f in text if f.endswith(".h")):
    code = text[f]
    names |= set(re.findall(r"#define (\w+)", code))
    for body in re.findall(r"\benum\b[^{;]*\{([^}]*)\}", code): names |= set(re.findall(r"(?:^|,)\s*(\w+)", body))
    for line in re.findall(r"^[ \t]+(?!return|enum|using)[A-Za-z_][\w:<>,* ]*?[ *&]([a-z_]\w*(?:\s*(?:=\s*[^,;(]+)?,\s*\**\w+)*(?:\s*(?:=|\{)[^;]*)?);", code, re.M):
        names |= set(re.findall(r"(?:^|,)\s*\**([A-Za-z_]\w*)", re.sub(r"\{[^}]*\}", "", line)))
dead = sorted(n for n in names if words.count(n) == 1)
for n in dead: print("FAIL: %s is declared but never used" % n)
sys.exit(1 if dead else 0)
PY
[ $fail = 0 ] && echo "ok: no unused functions, fields, values or defines"
exit $fail
