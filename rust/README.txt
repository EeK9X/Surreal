Surreal (Rust preview)

This is Surreal rebuilt from scratch in another programming language. It does what Surreal 1.8.6 does, but it's new code
that has only been tested on a simulated Windows, not on a real PC. If you just want your games fixed, get the normal Surreal:
https://github.com/EeK9X/Surreal

How to try it

1. Unzip it into its own folder, not into the normal Surreal's folder and not into Program Files.
2. Run Surreal-Rust.exe. It isn't code-signed, so Windows may warn you: click More info, then Run anyway.
   With Smart App Control on (Windows 11), Windows blocks it and there is no way around that.
3. Pick a game, choose a profile, press Apply.

Next to the normal Surreal

Both can be on the same PC. The preview keeps its own settings in the Data folder next to it. "Copy from Surreal" in
Settings reads your games and choices from the normal version and changes nothing there.
A game can only be changed by one of them at a time. If the normal Surreal has changed a game, press Restore there first.

What it changes on your PC

The same files as the normal Surreal, always with a backup first:
- the game's settings files, when you press Apply (Restore puts them back)
- the in-game check (UE4SS and a small mod) in the game's folder, only if you turn it on
- a copy of your settings in a folder you choose, only if you ask for it
Three things ask for administrator rights: the stutter check, SCSKiller's driver cache size and Open UUU. Everything else
works without them.

Updates

The preview asks GitHub once a day if there is a newer preview. It never installs one by itself. Turn the check off in
Settings. It never touches the normal Surreal or its updates.

How to remove it

Press Uninstall in Settings, or run Surreal-Rust.exe --uninstall. It puts every game back, then deletes itself.
Don't just delete the folder while games still have its settings: Restore needs the backups in Data.

Something wrong? Please say what you did and what happened: https://github.com/EeK9X/Surreal/issues

Source code: the rust branch of https://github.com/EeK9X/Surreal, under the GPL-3.0 (LICENSE.txt).
Third-party software: THIRD-PARTY.txt and THIRD-PARTY-NOTICES.txt.
Developed by EeK9X. Support: https://ko-fi.com/eek9x
