# Threat model

What Surreal protects, from whom, and what it leaves out on purpose. Read it before changing updates, downloads, administrator rights, file actions or uninstall, and update it when those change.

## What must be protected

- **Your files.** Surreal changes only the files in the README's "Writes outside its folder" table, makes a backup first, and can put them back. If a backup or a write fails, nothing is changed. It deletes only what it made.
- **Your game accounts.** Nothing is ever loaded into a game that has anti-cheat.
- **Your settings.** Updates, uninstall and moving the settings backup must not lose them.
- **Your display.** Surreal changes Windows HDR only when you press the button for it or with the experimental switch on. For the switch it notes the change first, and turns off only what it turned on, also after a crash.
- **Your PC.** Nothing Surreal downloads may run unless it's the exact file it expects.

## Where outside input comes in

| Input | What Surreal does with it |
|---|---|
| Updates (`latest.json` and the zip on GitHub) | HTTPS only, and the SHA-256 checksum and version inside must match. If anything fails, the old version stays. The check at startup (at most once a day, can be turned off) only reads `latest.json`; a download needs a click. GitHub sees the internet address and Surreal's version, nothing else. |
| UE4SS and PresentMon downloads | Checked against a checksum built into Surreal. PresentMon runs as administrator, so it is checked again before every run, can't be swapped while it starts, and has its folder to itself. |
| Game folders and store files (names, paths, versions) | Read as plain data. Names are cleaned before they go into a command line. |
| Game settings files | Edited line by line; every other byte stays as it is. A file Surreal can't read, or couldn't write back exactly, is left alone. |
| Advanced lines you type | Checked for form, then written to that game's settings files and nowhere else. |
| DLSSX's answers | Read as text and shown, never run. |
| Reports from the in-game check and PresentMon | Read as text and shown, never run. |

## What is trusted

- Windows, and GitHub over HTTPS.
- This repository and the people who can publish from it.
- The one UE4SS release and the one PresentMon release Surreal is built to use.
- Programs you installed yourself and open through Surreal: SCSKiller, UUU, game launchers, and the copy of DLSSX you picked. Surreal never looks for DLSSX itself, because it runs it without a window.

## Administrator rights

Surreal runs without them. Three buttons ask Windows for permission: the stutter check (PresentMon reads frame timing), SCSKiller's driver cache size, and Open UUU (it reaches into a running game). Everything else works without them.

## Not defended against, and why

- **Someone or something already running on your PC under your account.** It can change your games, your settings and Surreal itself without needing Surreal.
- **A game or mod that is itself harmful.** Surreal finds and starts games; it doesn't scan them.
- **What your own lines do to a game.** Advanced accepts any setting, so a bad value can make a game look wrong or crash. Restore undoes it.
- **A ban for edited settings files.** Surreal can't know every online game's rules. It keeps out of the game itself when it finds anti-cheat, and settings files are plain text the game reads.
- **Reading Surreal's own files.** They hold game names, folders and your choices, no passwords, so they aren't encrypted.
