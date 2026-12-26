# Surreal in Rust: status

A rebuild of Surreal 1.8.7 on its own branch. The preview is on the [`rust-builds` branch](https://github.com/EeK9X/Surreal/tree/rust-builds). It never updates or replaces the normal version.

It does everything the normal version does; [PARITY.md](PARITY.md) has the comparison, with the few differences.

## Tested, all under Wine on Linux

- 128 tests of the program's parts, among them random and cut-off input for everything that reads a file
- The normal version's own tests for files, games, My setup, safety and the in-game mod, against the Rust version
- The window through real button presses: every page, five text sizes, both themes, a 4K screen at 300%, Apply, Restore, broken settings files, the settings copy, uninstall
- A `Data` folder shared with another program, and the preview unzipped into the normal version's folder: only the preview's own files are changed or deleted
- A full update from a local server, also with a wrong checksum
- The release exe, loaded the way Windows does it (`appkit/check-exe.py`)

Not tried yet: a real PC, real games and stores, the real UE4SS and PresentMon downloads.

## Compared with 1.8.6

Measured with the first preview, 1.8.6-rust.1. Same machine, Wine without a graphics card, nine games in the list. Only good for comparing the two.

| | 1.8.6 | Rust preview |
|---|---|---|
| Start to a drawn window, 100% / 300% (median of 9 or 10) | 0.89 / 1.59 s | 0.53 / 0.52 s |
| Own memory with the window open, 100% / 300% | 174 / 209 MB | 16 / 48 MB |
| Processor use when idle | 0% | 0% |
| Program / zip | 1.56 / 0.76 MB | 1.46 / 0.77 MB |

Most of the difference in time and memory is Direct3D, which 1.8.6 draws with and which Wine has to imitate here. On a real PC with a graphics card the gap will be much smaller.

## Build and test

From this folder, with Rust 1.100.1 and MinGW-w64: `sh appkit/kit.sh build`. Don't use Rust 1.101.0, its programs crash on Windows. Tests: `cargo test -p surreal` with Wine as the runner and `sh tests/run_all.sh <exe>`. The release: `sh package.sh "what is new"`, then put `target/dist` on `rust-builds`.

`appkit/` is a copy shared with other apps. Don't edit it here.
