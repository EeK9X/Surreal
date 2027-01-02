# What "works" means

One line per promise, with the test that checks it. A feature or fix adds a line here. All tests run on GitHub before a change is merged.

## Finding games and starting them

| It works when | Checked by |
|---|---|
| Steam, Epic, Xbox app and added games show with the right name, engine and version | `run_tests.py`, `test_games.py` |
| Text from a store's files can't add anything to a command line | `test_games.py`, `run_tests.py` |
| Start-up options reach the game as typed | `test_games.py` |

## Changing a game

| It works when | Checked by |
|---|---|
| Apply writes the chosen settings, and applying twice changes nothing | `run_tests.py` |
| A fix made for one game is offered only there, and wins over the general settings it replaces | `run_tests.py` |
| Restore gives every file back byte for byte, whatever its encoding and line ends | `run_tests.py`, `test_files.py` |
| Apply that can't read, back up or write a file leaves all files as they were | `test_files.py` |
| Your own lines and read-only files stay yours | `test_files.py`, `test_mysetup.py` |
| Switching between Off, Surreal's settings and My setup loses nothing, also when your choices can't be saved first | `test_mysetup.py` |
| Lines typed under Advanced are saved, and tried again when their file is in use | `test_ui.py` |
| A backup goes back completely | `test_safety.py` |
| Each engine's own files (boot.config, user.cfg, Ishimura Patch) go back the same way | `run_tests.py`, `test_files.py` |

## Presets, upscalers and HDR

| It works when | Checked by |
|---|---|
| Only upscalers built into the game are offered, with the numbers that game's version uses, and never two on at once | `test_presets.py` |
| An upscaler choice stays when switching presets, and presets never change it | `test_presets.py` |
| Least stutter fits the PC's graphics memory, processor, memory, screen and the game's own frame-rate limit | `test_presets.py` |
| A game's program that can't be read for a moment (an update) never drops the saved upscaler | `test_presets.py` |
| An upscaler picked in Surreal is offered to, and held by, the in-game check, so the game's menu can't win | `test_presets.py` |
| DLSSX runs only once it's been picked, only for the selected game, and its errors are shown | `test_presets.py` |
| Improvements never change the preset and stay when switching it | `test_presets.py` |
| Dead Island 2's logo videos are renamed only when asked, and always come back | `test_presets.py` |
| HDR stays on while the game is still starting, however long Windows takes | `test_presets.py`, `ui_play.c` |
| After HDR, Windows' color management is switched off and on again if it was on, and never left off | `test_presets.py` |
| The in-game check is never put into a game it crashes (Dead Island 2) | `test_presets.py` |
| HDR also turns on for screens that switch late, and a screen that never switches is reported | `test_presets.py` |
| A game that doesn't start, or one without the switch, leaves HDR as the last game needs it | `test_presets.py` |
| Windows HDR is turned on only with the switch on, and goes off again only if Surreal turned it on, also after Surreal was closed or uninstalled | `test_presets.py` |

## In-game check

| It works when | Checked by |
|---|---|
| Nothing is loaded into a game with anti-cheat, also when an update adds it later | `run_tests.py`, `test_safety.py` |
| Only the official UE4SS file is used | `test_safety.py` |
| Turning it off takes out what Surreal added and nothing else | `test_files.py`, `test_safety.py` |
| A crash of the helper inside the game is shown, with what to do | `run_tests.py` |
| The mod changes and reports settings inside the game | `test_lua_mod.py` |

## Stutter check

| It works when | Checked by |
|---|---|
| Only the official PresentMon runs, with nothing else in its folder | `test_safety.py` |
| Stutters and freezes are counted right | `run_tests.py` |

## Updates

| It works when | Checked by |
|---|---|
| A newer version is found, also at GitHub's hourly limit | `test_update.py` |
| Surreal asks GitHub by itself at most once a day, never when Check at startup is off, and says nothing when offline | `test_update.py` |
| The check at startup downloads nothing; only the button does, after a question | `test_update.py` |
| The button names the newer version, also after a restart, and nothing moves | `test_update.py`, `test_ui.py` |
| The button fits at every text size at 4K / 300% | `test_ui.py` |
| A download with the wrong name, version or SHA-256 is refused | `test_update.py` |
| A failed or interrupted update leaves the old version working | `test_update.py` |
| Settings survive an update, and other programs' files in the folder aren't touched | `test_update.py` |

## Settings backup and uninstall

| It works when | Checked by |
|---|---|
| The settings backup goes into its own folder, next to your files and never over them | `test_safety.py` |
| Uninstall puts every game back and deletes only Surreal's files, also when another program uses the same `Data` folder | `run_tests.py`, `test_safety.py`, `test_files.py` |
| Saved choices, stutter results and records that can't be read for a moment are never saved over or deleted | `test_files.py`, `test_ui.py` |
| Uninstall keeps its records when a game couldn't be put back, and finishes the next time | `test_safety.py` |

## The window

| It works when | Checked by |
|---|---|
| Tabs and the smaller tabs under them can be dragged or moved with a right-click, stay there after a restart, and go back to the usual order; Esc cancels a drag | `test_ui.py` |
| Every tab but Overview shows the preset in use, and Change preset there opens and picks them all | `test_ui.py` |
| SCSKiller is on the Stutter page, and under Tools only for games without that page | `test_ui.py`, `run_tests.py` |
| The window opens maximized, a second start leaves it maximized, the text size counts there too, restoring it gives the default size for each text size, and every screen draws | `test_ui.py`, `run_tests.py` |
| The title bar shows the sharp logo, name and version, and the sidebar starts with the search box | `test_ui.py`, `test_layout.py` |
| Every control starts right after its name, in one column, and no text is cut off or runs into something, on every tab and dialog at 70%, 100% and 150% text | `test_layout.py` |
| Learn more follows the six descriptions the guide says more about, and opens a part of the guide that is there | `test_layout.py`, `lint.sh` |
| Clicking a switch or its name flips it once, and no On or Off is written beside it | `test_ui.py` |
| Reflection quality and Distant lighting show only while Ray-traced lighting is on | `test_layout.py` |
| Credits in About is closed until clicked, then names what is inside Surreal.exe and opens the license texts that ship with it | `test_ui.py` |
