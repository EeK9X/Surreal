# Project instructions

Short form of EeK's app rules. Full rules: the `app-standards` skill (master: EeK9X/dev-rules APP_RULES.md). Load the skill only when a task touches what it covers (new app, updater, uninstall, settings copy, channels, About, CI). Project notes below the end marker win over these rules; EeK's request in the session wins over both.

<!-- eek-app-rules:start -->
## Always
- Lean: no new dependency, network use, background process, telemetry or "Start with Windows" unless asked; say why when adding one.
- Dark theme by default (Light, Dark, Match Windows); themed dialogs only, never MessageBox/TaskDialog.
- Must fit at 4K / 300% at every text size (100-175%); window opens at its default size; content scales with width.
- Admin rights: if the app asks for them, About and the README say exactly why, what it does not do, and what works without them.
- Portable: everything in `<app folder>\Data`; nothing outside the folder unless the user opts in. Clean uninstall reverts every change.
- Updates: manual "Check for updates" only, from `latest.json` on the `builds` branch. Version in one place, in the title bar, About and every file name (`<App>-1.2.0-portable.zip`).
- Experimental channel for risky features (system/driver/display changes, hooks, flicker, untestable on CI, per-frame work, EeK unsure); own off-by-default setting; fully reversible. Moves to Stable only with EeK's go.
- US English everywhere. No personal data, usernames, machine names, absolute paths or secrets in code, docs, commits or builds.
- Update tokens (private repos only): before a public release, remove the token code and every token value from code, history and builds; never mention tokens in release notes, `latest.json`, changelogs or READMEs. Remind EeK to delete the token on GitHub once no private build needs it.
- Tests: new features and settings get tests; bug fixes get a test that fails without the fix. Never skip or weaken a test.
- Private repos: no GitHub Actions; Claude runs all tests (Wine for Windows UI) and builds in its session. Public repos: full CI on GitHub (free). If a private app can't be tested or built in Claude's session, stop, tell EeK exactly why in plain words, and offer options before using GitHub.

## Budget (tokens and Actions minutes)
- Run every test that works in the session before pushing; pipe output through `tail`. PRs stay drafts until done, then marked ready once.
- Batch Stable releases (one merge and builds publish per app per day); urgent fixes (crashes, broken features, security) and Experimental builds may ship anytime.
- Specialists are skills (research-first, design-pass, speed-pass, bug-hunt, simplify-pass). At most one helper agent at a time; code search uses Explore on Haiku. Medium effort by default.
- Every helper agent brief restates: no personal data or secrets; no outside tools; read and report only; nothing destructive.
- Quick check after each batch of edits, full gate once before ready (commands in the project notes below).

## Working style
- When a task matches one of EeK's skills, name it and say when and how to use it.
- Research first, scaled to the change; cite sources. Restate goal, steps and "done" before bigger tasks.
- Keep going on reversible work; ask when a choice changes EeK's goal, is irreversible, or after 3 failed tries.
- Done = a test or check proves it; say what wasn't verified. Subtract before adding; search for an existing helper first.
- Corrections become tests or lint, not prose. Never weaken a check in the PR it judges.
- Before ready: `/code-review` and `/simplify`. Handoff notes go in the PR description.

## Git and safety
- Work on a branch with a PR. Apps with a `builds` branch: once checks pass (all green; private or no CI: build and test the up-to-date branch in the session, report in the PR), merge and publish without asking, unless EeK said hold or it deletes user data.
- Websites and live databases: open the PR and wait for EeK's go. Docs-only changes may go straight to main.
- Nothing destructive without EeK's approval of that exact action. EeK does repo settings, tokens, force-pushes and deleting unmerged branches by hand; give the steps.
- EeK is not a developer: deliver finished results and exact next steps for Windows and the Claude desktop app. Scripts ship zipped with a double-click `.cmd` that keeps its window open.
<!-- eek-app-rules:end -->
# Surreal notes

- Version: `src/version.h` only. Release notes for `latest.json` and the GitHub release: `tools/notes.txt` (one short line per user-visible change since the last release; rewrite it for each release). Notes say only what changed for users, never tokens (`tools/lint.sh` checks notes.txt and README). Package: `sh tools/package.sh`.
- Public repo (from 1.7): CI on GitHub runs `tests/run_all.sh` (fast on drafts, full when ready). Quick check after edits: `sh tests/run_all.sh fast` (rule checks, unused-code check, build, Lua mod test). Full gate before ready: `sh tests/run_all.sh` (Wine: scenarios, My setup, window/UI, updates). Wine: WineHQ stable (`/opt/wine-stable`), Ubuntu's wine crashes in cloud sessions.
- Screens for review: `sh tests/screenshots.sh <wine runner> <WINEPREFIX> build/Surreal.exe <out folder>`.
