#!/usr/bin/env bash
# Rule checks that replace written rules (APP_RULES): US English, themed dialogs only, no personal paths.
# Runs in a second on Linux; CI runs it in the fast job. Usage: tools/lint.sh
set -uo pipefail
cd "$(dirname "$0")/.."
fail=0
files() { git ls-files -- "$@" ':!:third_party/**' ':!:baseline/**' ':!:**/LICENSE*' ':!:THIRD-PARTY-NOTICES.txt' ':!:tools/lint.sh'; }
report() { if [ -n "$2" ]; then echo "FAIL: $1"; echo "$2" | head -20; fail=1; else echo "ok: $1"; fi; }

# US English in everything we write (APP_RULES "Language"). Third-party code keeps its own spelling.
UK='\b(colour|colours|coloured|colouring|centre|centred|centres|behaviour|behaviours|cancelled|cancelling|analyse|analysed|analysing|grey|greyed|favourite|favourites|licence|licences|initialis(e|ed|es|ing|ation)|optimis(e|ed|es|ing|ation)|organis(e|ed|es|ing|ation)|recognis(e|ed|es|ing)|customis(e|ed|es|ing|ation)|normalis(e|ed|es|ing|ation)|visualis(e|ed|es|ing|ation)|minimis(e|ed|es|ing)|maximis(e|ed|es|ing)|prioritis(e|ed|es|ing)|summaris(e|ed|es|ing)|labelled|labelling|modelled|modelling|travelled|artefact|artefacts|catalogue|whilst)\b'
report "US English spelling" "$(files '*.cpp' '*.h' '*.hpp' '*.c' '*.rc' '*.md' '*.txt' '*.sh' '*.ps1' '*.cmd' '*.yml' '*.json' '*.ini' '*.hlsl' '*.glsl' '*.py' '*.iss' | xargs -r grep -nEi "$UK" 2>/dev/null)"

# Themed dialogs only: no MessageBox or TaskDialog calls in app code (APP_RULES "Dark mode").
report "no MessageBox/TaskDialog" "$(files 'src/**' | xargs -r grep -nE '\b(MessageBox(A|W|ExA|ExW)?|TaskDialog(Indirect)?)\s*\(' 2>/dev/null | grep -vE '^[^:]+:[0-9]+:\s*//')"

# No ellipsis at the end of a button's text, progress included (APP_RULES). Shortened text ("\n\x2026") is something else.
report "no ellipsis on buttons" "$(grep -nE '[A-Za-z][A-Za-z](\\x2026|\.\.\.)"' src/app.cpp src/views.cpp)"

# Drawing never reads files or asks Windows for them: refresh_derived and find_tools do, and the screens show the result.
report "no file checks while drawing" "$(grep -nE '\b(live_state|proof_test_on|has_surreal_blocks|list_backups|uuu_client|uuu_dump_path|scs_folder|scs_cli)\(' src/views.cpp)"

# Windows' own programs run by their full path (system_exe), so a file with the same name elsewhere never runs instead.
report "Windows programs by full path" "$(grep -nE '(run_elevated|open_shell|run_process|ShellExecuteW)\((nullptr, [^,]*, )?L"[a-z]+\.exe"' src/*.cpp)"

# Privacy: no absolute personal paths or e-mail addresses (APP_RULES "Privacy").
report "no personal paths or e-mail" "$(files | xargs -r grep -nIE '([A-Za-z]:\\\\?Users\\\\?[A-Za-z0-9._-]{2,}|/home/[a-z][a-z0-9_-]+/|/Users/[A-Za-z][A-Za-z0-9_-]+/|[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.(com|net|org|me|io))' 2>/dev/null | grep -viE 'Users\\\\?(<you>|Public|Default|runneradmin)|/home/runner/|noreply@|@users\.noreply|example\.(com|org)|git@github\.com|https?://[a-z]+@')"

# Release notes (latest.json and the GitHub release both come from tools/notes.txt) and the README say only what
# changed for users and never mention access tokens (APP_RULES "Update tokens and going public").
report "no token mentions in release notes or README" "$(grep -nHiE 'token|\bPAT\b' tools/notes.txt README.md 2>/dev/null)"

# Texts in the window stay short (APP_RULES "Short text"): a setting's description is one line of up to 15 words. The rest goes in docs/GUIDE.md.
report "setting descriptions up to 15 words" "$(python3 - <<'PY'
import re
for m in re.finditer(r'\{ "(\w+)", C_\w+, L"[^"]*", L"[^"]*",\n  L"((?:[^"\\]|\\.)*)"', open("src/catalog.cpp", encoding="utf-8").read()):
    if len(m[2].split()) > 15: print(m[1] + ": " + m[2])
PY
)"
# Every tab has its part in the guide, and each Learn more link opens a heading that is there.
report "a guide section for every tab" "$(for t in $(grep -o 'TAB_NAMES\[\] = {.*}' src/views.cpp | grep -o 'L"[^"]*"' | sed 's/^L"//; s/"$//; s/ /_/g'); do grep -qix "## $(echo "$t" | tr _ ' ')" docs/GUIDE.md || echo "$t"; done)"
report "a guide section for every Learn more link" "$(for p in $(grep -oE "(learn_h|learn_text|option_h|option_row|tool_card|draw_scskiller)\(.*|^        L\"Compiles this game.*" src/views.cpp | grep -oE 'L"[a-z]+(-[a-z]+)*"[),]' | grep -oE '[a-z]+(-[a-z]+)*' | sort -u); do grep -qiE "^##+ $(echo "$p" | tr - " ")\$" docs/GUIDE.md || echo "$p"; done)"

# Checks can't be weakened quietly (APP_RULES "Working with Claude"): no newly added skip markers or lint-disable comments.
# Compares with LINT_BASE (default origin/main) when that ref exists; a PR that needs one says why and gets EeK's OK.
base="${LINT_BASE:-origin/main}"
if git rev-parse -q --verify "$base" >/dev/null; then
  SKIP='(GTEST_SKIP|DISABLED_[A-Za-z]|\b(it|test|describe)\.(skip|only)\(|\bx(it|describe)\(|@(pytest\.mark\.)?skip|eslint-disable|@ts-(ignore|nocheck)|NOLINT)'
  report "no new skip markers or lint-disable comments" "$(git diff -U0 "$base" HEAD -- ':!:tools/lint.sh' ':!:third_party/**' | grep -E '^\+[^+]' | grep -nE "$SKIP")"
fi

exit $fail
