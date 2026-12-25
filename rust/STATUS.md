# Surreal in Rust: status

Paused on December 25, 2026. This is a rebuild of Surreal 1.8.5 on its own branch. It isn't finished or released, and it never updates or replaces the normal version. Use the normal Surreal until a preview is announced.

## What works

- Every tab and Settings, for Unreal, Unity, Frostbite and RE Engine games
- Finding games, profiles, Apply, Restore, My setup, the in-game check and the stutter check's own logic
- The settings copy, uninstall (keep or delete), and `--` commands for scripts
- Its own markers, folders and names, so it doesn't touch games the normal version has changed

## Tested, all under Wine on Linux

- The normal version's tests, adapted to run against both versions
- The new window through real button presses: five text sizes, both themes, choosing, Apply, Restore, broken settings files, the settings copy, both kinds of uninstall
- The release build, also loaded at another address the way Windows does it (`appkit/check-exe.py`)

Not tried yet: a real PC, real games and stores, the UE4SS and PresentMon downloads, installing an update.

## Left before a preview

1. Run every test once more on the final build, and add the window and Lua tests to `tests/run_all.sh`
2. Look at the light theme, 4K at 300% and the Unity, Frostbite and RE Engine pages
3. Test the updater, and feed the file readers random and cut-off input
4. `PARITY.md` (old against new, line by line) and `THREAT_MODEL.md`
5. Compare start time, memory and size with 1.8.5
6. The zip's readme, the package script, then publish on the `rust-builds` branch

## Build and test

From this folder, with Rust 1.100.1 and MinGW-w64: `sh appkit/kit.sh build`. Don't use Rust 1.101.0, its programs crash on Windows. Tests: `cargo test -p surreal` with Wine as the runner, `sh tests/run_all.sh <exe>`, and `python3 tests/test_window.py` (usage at the top of the file).

`appkit/` is a copy shared with other apps. Don't edit it here.
