---
name: verify
description: Builds Surreal, starts it under Wine and walks its main promises. Use before each commit that changes the app.
---

# Verify Surreal

Needs mingw-w64, WineHQ stable (`/opt/wine-stable`), Xvfb and python3 with lupa. Made-up games only.

1. `sh tests/run_all.sh fast`: rule checks, build, the in-game mod's test.
2. Prepare Wine once (`run_all.sh` does the same in `build/`):

       export WINEPREFIX=$PWD/build/wineprefix WINEDLLOVERRIDES="mscoree,mshtml=" WINEDEBUG=-all DISPLAY=:99
       Xvfb :99 -screen 0 1920x1080x24 &
       /opt/wine-stable/bin/wineboot -u
       printf '#!/bin/sh\nexec /opt/wine-stable/bin/wine "$@"\n' > build/wine.sh; chmod +x build/wine.sh

3. Walk these golden paths (`docs/golden-paths.md`). Each command ends with "0 failed":
   - Apply, apply again, Restore: `python3 tests/run_tests.py $PWD/build/wine.sh $WINEPREFIX build/Surreal.exe`
   - Presets and upscalers: `python3 tests/test_presets.py` with the same three arguments
   - My setup loses nothing: `python3 tests/test_mysetup.py` with the same three arguments
   - Every tab and dialog lines up, no text cut off: `python3 tests/test_layout.py` with the same three arguments
4. Screens changed? `sh tests/screenshots.sh build/wine.sh $WINEPREFIX build/Surreal.exe <folder>`, then look at every picture of a changed screen, dark and light.
5. Stop Wine with `/opt/wine-stable/bin/wineserver -k` in that prefix, never by program name.
6. Does the change need a new line in `docs/golden-paths.md`? Say which, or why not.

Two runs at the same time need a prefix each.
