# Threat model of the Rust version

What it protects, from whom, and what it doesn't. The normal version's [threat model](../docs/threat-model.md) holds here too; this page has what differs and where the protection sits in the code.

## What must be protected

- **Your files.** Only the files in the README's table are changed, after a backup, and all of them or none. Restore gives them back byte for byte.
- **Games the normal Surreal is working on.** This version sees its marks and changes nothing there. It reads the normal version's settings only when you ask, and never writes to its folder. Unzipped into that folder by mistake, it says so and doesn't start.
- **Other programs' files in the same folder.** Uninstall and updates delete only this version's own files.
- **Your game accounts.** Nothing is loaded into a game with anti-cheat.
- **Your PC.** A download runs only when its SHA-256 is the one expected.

## Where outside input comes in

| Input | What happens to it | Where |
|---|---|---|
| Update information and zip | HTTPS; size limits; SHA-256, the whole zip and the version in the new exe must be right before a file is replaced; the old version comes back when a swap fails | `appkit/src/update.rs`, `zip.rs`, `json.rs` |
| UE4SS and PresentMon | Expected SHA-256 built in. PresentMon is checked again and held open until it runs, with nothing else in its folder | `live.rs`, `measure.rs` |
| Store files, game folders, registry | Read with limits; names and ids are cleaned before they reach a link or a command line | `games.rs` |
| Game settings files | Kept as bytes; only changed lines are written | `apply.rs`, `engines.rs` |
| Lists in the game's folder of what was installed | Only names of the official package count; no paths out of the folder | `live.rs` |
| Advanced lines, reports, logs, frame-time files | Text only, with limits on size | `catalog.rs`, `report.rs`, `measure.rs` |

Rust's checks make a read or write outside a buffer end the program instead of doing damage. The parts that call Windows directly are marked `unsafe`, each with its reason. The readers above are tested with random and cut-off input.

## Administrator rights

None by itself. Windows asks for three buttons: the stutter check, SCSKiller's driver cache size and Open UUU. A game that needs them itself also asks.

## Not defended against

- A program already running under your account. It can change your games without Surreal.
- A game, mod or tool that is itself harmful, and the values you type under Advanced.
- A ban for edited settings files. Surreal keeps out of the game when it finds anti-cheat, but can't know every rule.
- Someone who takes over the GitHub account. The checksum finds damaged downloads; the exe isn't code-signed yet.
