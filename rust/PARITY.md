# Old against new

What Surreal 1.8.7 does, line by line, and where the Rust version stands. **Same**: works the same way. **Changed**: on purpose, the note says how. **Left out**: on purpose, the note says why.

## What works (`docs/golden-paths.md`)

| Promise | Status | Note |
|---|---|---|
| Finding Steam, Epic, GOG, Xbox app, EA app and added games, with name, engine and version | Same | The name of a GOG add-on is no longer taken for the game's; unfinished Epic entries without a program are skipped |
| Text from store files can't add anything to a command line; start-up options arrive as typed | Same | |
| Apply writes the chosen settings; twice changes nothing | Same | Between marks of its own (`SurrealRust`) |
| Restore gives every file back byte for byte | Same | |
| An Apply that can't read, back up or write a file leaves all files as they were | Same | |
| Your own lines and read-only files stay yours | Same | |
| Game's own, Surreal's settings and My setup: switching loses nothing | Same | |
| A backup goes back completely | Same | Dates read "Dec 24, 2026" |
| boot.config, user.cfg and Ishimura Patch's file go back the same way | Same | |
| Nothing is loaded into a game with anti-cheat, also when an update adds it later | Same | |
| Only the official UE4SS; taking it out leaves everything else | Changed | The mod is `SurrealRustLive`; the downloaded zip isn't kept |
| The mod changes and reports settings inside the game | Same | |
| Only the official PresentMon, alone in its folder; stutters counted right | Same | |
| Updates: checked, refused when wrong, old version stays when one fails, settings survive | Changed | Shared with EeK9X's other apps; own channel (`rust-builds`), asks once a day, off in Settings; can also install a zip you downloaded |
| The settings backup is next to your files and never over them | Changed | Folder `Surreal-Rust Settings`; files that differ are kept as "(previous)" |
| Uninstall puts every game back and deletes only its own files | Changed | If a game can't be put back it stops and removes nothing, instead of keeping only Data. Unzipped into the normal version's folder, it doesn't start and leaves that Data folder alone |
| The window opens at its default size for each text size, and every screen draws | Changed | Opens in the middle of the screen instead of where you left it |

## Screens

| Screen | Status | Note |
|---|---|---|
| Game list with search, Add game, Rescan | Same | |
| Overview, Stutter, Clarity, Quality, Lighting, Input lag, Verify, Advanced, Tools, My setup | Same | The header and tabs stay at the top; no icons in buttons; Advanced uses the normal font |
| Profile bar, Apply, Apply & Play, Discard | Same | |
| Settings: theme, text size, reset window size, settings backup, updates, About, uninstall | Changed | Also "Copy from Surreal...", which reads the normal version's games and choices |

## Settings that are kept

| Setting | Status | Note |
|---|---|---|
| Theme, text size, last game | Same | |
| Window position | Left out | The window always opens in the middle |
| Added games and their names, chosen settings folders, engines found | Same | |
| Per game: profile, choices, Advanced lines, start-up options, in-game check, DeviceProfiles, console, lock files | Same | An unreadable profile number becomes Recommended |
| Per game: what was applied, what the game can do, stutter results, proof test, My setup and its previous copy | Same | |
| Ishimura Patch loader switched; where SCSKiller and UUU are | Same | UUU files over 64 MB are ignored |
| Settings backup folder | Changed | In `Data\backup.txt` |
| Update token of old versions | Left out | Never existed here |

## Questions and messages

| Dialog | Status | Note |
|---|---|---|
| In-game check too?, settings folder not seen yet, close the game first | Same | |
| Restore, restore a backup, clear Advanced lines, clear stutter results | Same | |
| My setup: save, save again, previous copy, add your lines, the three switches | Same | |
| Proof test questions and results | Same | |
| Shader cache rebuild and restore, Ishimura Patch switch, Control Flow Guard steps | Same | |
| Measure one minute, PresentMon and UE4SS downloads with Cancel | Same | |
| First run, settings backup, restore from a backup, updates, uninstall | Changed | The dialogs shared by EeK9X's other apps |
| A game the normal Surreal has changed | Changed | New: it asks you to press Restore there first and changes nothing |

## Command line

| Switch | Status | Note |
|---|---|---|
| `--list --add --name --entries --apply --profile --pick --custom --live --dp --lock --restore --restore-backup --stamp` | Same | |
| `--my-save --my-use --to --my-state --my-add --key --proof --find-config --selected --report --engine --caps --game` | Same | |
| `--ishimura-switch --rebuild-cache --undo --analyze --exe --skip --label --scs-command --upscalers --gamesettings --out` | Same | |
| `--data` | Changed | For the command line only |
| `--uninstall` | Same | |
| `--uninstall-silent --backup-to --restore-from --revert --update-check --update-install --restart --measure --csv` | Left out | Test helpers of the old version; the tests here press the real buttons |
| `--shot --dialog --scale --scroll --search --settings --size --tab --tech --textsize --theme` | Left out | For screenshots only |

An unknown switch says so and ends with code 2; it never opens the window.

## Files

| File | Status | Note |
|---|---|---|
| `Data\Surreal.ini`, `Data\Games\*`, `Data\Backups`, `Data\Cache`, `Data\Logs`, `Data\Reports`, `Data\Measure` | Same | |
| `Engine.ini`, `Game.ini`, `Input.ini`, `Scalability.ini`, `DeviceProfiles.ini` of a game | Same | |
| `boot.config`, `user.cfg`, `ishimurapatch.ini`, `winmm.dll` renamed to `dinput8.dll`, the RE Engine shader cache | Same | |
| `dwmapi.dll` and `ue4ss\` in the game's folder | Changed | Its list is `SurrealRust-installed.txt` |
| `%APPDATA%\Surreal-Rust Settings`, or in a folder you choose | Changed | Only if you ask for it |
