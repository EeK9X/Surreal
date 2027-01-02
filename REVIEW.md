# Review instructions

Important here means a change that could change a game's files without a backup first, leave a change that Restore or uninstall can't put back exactly, touch game files other than the settings files, shader cache and in-game check files listed in the guide's "What Surreal changes" table (DLLs, paks and game data are never touched), or offer the in-game check for a game with anti-cheat. Data loss, a broken update or uninstall, a crash, and personal data or secrets in code or builds are always Important.

- A claim about behavior needs a file and line as evidence, not a guess from names.
- If a bug is part of a pattern, say so and list every place.
- An existing test that was changed or deleted needs a reason in the PR description; flag it if there is none or the test got weaker.
- Check the `CLAUDE.md` rules a test can't: every download (UE4SS, PresentMon, updates) is checked against a published or official checksum and happens only on a user action; no new network use, background process or "Start with Windows"; nothing written outside the app's `Data` folder except the game files above and the opt-in settings backup; every new change to a game is added to the "What Surreal changes" table in `docs/GUIDE.md` and to Restore and uninstall; risky features sit behind their own off-by-default Experimental setting; the version lives only in `src/version.h`; text sizes and the 300% fit; About and the README say why administrator rights are asked for.
- Skip what the tests and `tools/lint.sh` already check (US English, no MessageBox/TaskDialog, no personal paths, no token mentions, no new skip markers), generated files and build output.
- Style and naming are Nits. Report at most five.
