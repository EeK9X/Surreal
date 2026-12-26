//! The in-game check: UE4SS and Surreal's Lua mod. Port of src/live.cpp.
//!
//! UE4SS (MIT, by the UE4SS team) loads Surreal's small Lua mod into the game. The mod sets every console variable at
//! console priority (the highest the engine has), reads each one back, sets any the game changes again, looks at what
//! the game shipped with (ray tracing, Lumen, Nanite) and writes a report. Never offered for games with anti-cheat.
//!
//! What Surreal added to a game stands in a list in the game's `ue4ss` folder: only that is taken out again.
use std::path::Path;
use std::sync::Mutex;

use appkit::{fsx, sys, zip};

use crate::base::*;
use crate::games;
use crate::types::*;

const UE4SS_VER: &str = "v4.0.0";
const UE4SS_URL: &str = "https://github.com/UE4SS-RE/RE-UE4SS/releases/download/v4.0.0/UE4SS_v4.0.0.zip";
/// Of that zip.
const UE4SS_SHA: &str = "251ad0d1381a241750e036f5918cbf2b5d7ec58ebc608cb2dd09d459d0c81e45";
/// Lists the files Surreal added, in `ue4ss\`.
const LIST: &str = "SurrealRust-installed.txt";
/// The normal version's list, only to recognize it.
const NORMAL_LIST: &str = "Surreal-installed.txt";
/// In the list: Surreal made the ue4ss folder, so what UE4SS writes there later (logs, caches) goes with it.
const WHOLE: &str = "ue4ss\\*";
/// Loads UE4SS into the game.
const PROXY: &str = "dwmapi.dll";
const LUA: &str = include_str!("live.lua");

fn mod_dir(s: &LiveState) -> String {
    format!("{}Mods\\{MOD}\\", s.ue4ss_dir)
}
/// The folder Surreal's own UE4SS copy is in.
fn own_dir(g: &Game) -> String {
    g.bin_dir.clone() + "ue4ss\\"
}
/// Reports and logs a game writes: at most 64 MB, empty when there is none.
fn game_text(p: &str) -> String {
    fsx::read_limited(Path::new(p), 64 << 20).map_or(String::new(), |b| decode_text(&b).0)
}

pub fn live_state(g: &Game) -> LiveState {
    let mut s = LiveState::default();
    if g.bin_dir.is_empty() {
        return s;
    }
    let own = own_dir(g);
    let listed = is_file(&(own.clone() + LIST)) && !exists(&(own.clone() + NORMAL_LIST));
    if is_file(&(own.clone() + "UE4SS.dll")) {
        s.ue4ss_dir = own;
        s.ours = listed;
    } else if is_file(&(g.bin_dir.clone() + "UE4SS.dll")) {
        s.ue4ss_dir = g.bin_dir.clone();
    } else {
        // Antivirus programs take UE4SS.dll out sometimes: the rest is still Surreal's to remove.
        s.ours = listed;
        return s;
    }
    s.ue4ss = true;
    s.installed = is_file(&(mod_dir(&s) + "Scripts\\main.lua"));
    s
}
/// The normal Surreal put its mod or its UE4SS copy in this game: then this version leaves it alone.
fn refuse_normal(g: &Game) -> Result<(), String> {
    let there = |d: &str| exists(&format!("{d}Mods\\{NORMAL_MOD}")) || exists(&format!("{d}{NORMAL_LIST}"));
    if !g.bin_dir.is_empty() && (there(&own_dir(g)) || there(&g.bin_dir)) {
        return Err("The normal Surreal's in-game check is in this game. Turn it off there first.".into());
    }
    Ok(())
}

/// From UE4SS.log: why it didn't start, empty if it did. Reads it again only when the log changed.
pub fn live_problem(s: &LiveState) -> String {
    static LAST: Mutex<(String, u64, u64, String)> = Mutex::new((String::new(), 0, 0, String::new()));
    let p = s.ue4ss_dir.clone() + "UE4SS.log";
    if s.ue4ss_dir.is_empty() || !is_file(&p) {
        return String::new();
    }
    let (when, size) = (file_time(&p), file_size(&p));
    let mut last = lock(&LAST);
    if (&last.0, last.1, last.2) == (&p, when, size) {
        return last.3.clone();
    }
    let signs = ["Fatal Error", "Failed to find", "could not be found", "AOB scan failed"];
    let text = game_text(&p);
    let found: String =
        text.lines().find(|l| signs.iter().any(|x| l.contains(x))).map_or("", trim).chars().take(300).collect();
    *last = (p, when, size, found.clone());
    found
}
pub fn live_report_path(g: &Game) -> String {
    let s = live_state(g);
    if s.ue4ss { mod_dir(&s) + "report.txt" } else { String::new() }
}
pub fn read_live_caps(g: &Game, c: &mut Caps) -> bool {
    let p = live_report_path(g);
    if !caps_from_report(&game_text(&p), c) {
        return false;
    }
    c.source = "the in-game check".into();
    c.when = file_time(&p);
    true
}
pub(crate) fn caps_from_report(text: &str, c: &mut Caps) -> bool {
    let mut any = false;
    for l in text.lines() {
        let f: Vec<&str> = l.split('\t').collect();
        let (name, value, ours) = match f[..] {
            ["B", x, ..] => {
                c.readback = Some(x == "1");
                any = true;
                continue;
            }
            ["C", name, value, ref rest @ ..] => (lower(name), value, rest.first() == Some(&"ours")),
            _ => continue,
        };
        let Some(v) = to_num(value) else { continue };
        any = true;
        // Where Surreal set the value itself, it says nothing about the game.
        match &*name {
            "r.raytracing" => c.rt = Some(v != 0.0),
            "r.nanite.projectenabled" => c.nanite = Some(v != 0.0),
            "r.dynamicglobalilluminationmethod" if !ours => c.lumen_gi = Some(v == 1.0),
            "r.reflectionmethod" if !ours => c.lumen_refl = Some(v == 1.0),
            "r.lumen.hardwareraytracing" if !ours => c.hw_lumen = Some(v != 0.0),
            "r.shadow.virtual.enable" if !ours => c.vsm = Some(v != 0.0),
            _ => {}
        }
    }
    any
}

// ---- UE4SS itself ----

/// The files of a UE4SS package Surreal puts into a game: without the mods it doesn't need.
fn needed(rel: &str) -> bool {
    let r = lower(rel);
    let Some(rest) = r.strip_prefix("ue4ss\\") else { return r == PROXY };
    rest.strip_prefix("mods\\").is_none_or(|m| {
        ["mods.txt", "mods.json"].contains(&m) || m.starts_with("shared\\") || m.starts_with("consoleenablermod\\")
    })
}
/// What [`ensure_ue4ss`] keeps in `Data`.
pub fn ue4ss_files() -> Vec<String> {
    vec![format!("Cache\\UE4SS\\{UE4SS_VER}"), format!("Cache\\UE4SS\\{UE4SS_VER}.ok")]
}
/// The checked, unpacked UE4SS in Data\Cache; downloads it the first time.
fn ensure_ue4ss(progress: Progress) -> Result<String, String> {
    let cache = data_dir().to_string() + "Cache\\UE4SS\\";
    let dir = format!("{cache}{UE4SS_VER}\\");
    // Written after a checked zip was unpacked completely. Without it (an interrupted unpack) it's done again.
    let done = format!("{cache}{UE4SS_VER}.ok");
    if trim(&read_text(&done)) == UE4SS_SHA && is_file(&(dir.clone() + PROXY)) {
        return Ok(dir);
    }
    let limits = zip::Limits::default();
    let local = env("SURREAL_TEST_UE4SS_ZIP"); // tests: a zip already on disk, checked like a download
    let data = if is_file(&local) {
        fsx::read_limited(Path::new(&local), limits.zip_bytes).unwrap_or_default()
    } else {
        progress("Downloading helper", 0.0);
        http_get(UE4SS_URL, limits.zip_bytes, &|got, total| {
            if total > 0 {
                let mb = |n: u64| n as f64 / 1_048_576.0;
                let text = format!("Downloading helper  \u{b7}  {:.1} of {:.1} MB", mb(got), mb(total));
                progress(&text, got as f64 / total as f64);
            }
        })?
    };
    if sys::sha256(&data).as_deref() != Some(UE4SS_SHA) {
        return Err(
            "The UE4SS download didn't match the official file, so Surreal didn't use it. Try again later.".into()
        );
    }
    progress("Unpacking helper", 1.0);
    delete_file(&done);
    delete_tree(&no_slash(&dir));
    if let Err(e) = unpack(&data, limits, &dir) {
        delete_tree(&no_slash(&dir));
        return Err(format!("Couldn't unpack UE4SS. {e}"));
    }
    write_file(&done, UE4SS_SHA.as_bytes());
    Ok(dir)
}
fn unpack(data: &[u8], limits: zip::Limits, dir: &str) -> Result<(), String> {
    for e in zip::read(data, limits).map_err(|e| e.to_string())? {
        let rel = e.name.replace('/', "\\");
        if needed(&rel) && !write_file(&(dir.to_string() + &rel), &e.data) {
            return Err("Is the disk full?".into());
        }
    }
    let whole = [PROXY, "ue4ss\\UE4SS.dll"].iter().all(|f| is_file(&(dir.to_string() + f)));
    whole.then_some(()).ok_or("Files are missing.".into())
}
/// Every file under `dir`, relative to it. Doesn't look into linked folders.
fn tree(dir: &str, rel: &str, out: &mut Vec<String>) {
    let at = dir.to_string() + rel;
    for d in list_dirs(&at, "*") {
        if !fsx::is_link(Path::new(&(at.clone() + &d))) {
            tree(dir, &format!("{rel}{d}\\"), out);
        }
    }
    out.extend(list_files(&at, "*").into_iter().map(|f| rel.to_string() + &f));
}

/// Copies the unpacked UE4SS in `from` into a game that has none.
fn add_ue4ss(g: &Game, from: &str) -> Result<(), String> {
    let at = |rel: &str| g.bin_dir.clone() + rel;
    let own = own_dir(g);
    let mut files = Vec::new();
    tree(from, "", &mut files);
    // A file that is already there isn't Surreal's: it stays, now and later.
    files.retain(|f| needed(f) && !is_file(&at(f)));
    // The proxy, which loads the rest, goes in last.
    files.sort_by_key(|f| ieq(f, PROXY));
    // The user's own mods from last time may still be there.
    let whole = list_files(&own, "*").is_empty() && list_dirs(&own, "*").iter().all(|d| ieq(d, "Mods"));
    // The list goes in first, so whatever happens Surreal knows what to take out.
    let mut list = format!(
        "Installed by Surreal (Rust preview) {VERSION}. Surreal removes these files when you turn off the in-game check or uninstall Surreal.\n"
    );
    for f in whole.then_some(WHOLE).into_iter().chain(files.iter().map(String::as_str)) {
        list += &format!("{f}\n");
    }
    let ok = write_file(&(own.clone() + LIST), list.as_bytes())
        && files.iter().all(|f| copy_file(&(from.to_string() + f), &at(f)))
        && live_state(g).ours
        && live_state(g).ue4ss;
    if !ok {
        remove_ue4ss(g);
        return Err("Couldn't copy UE4SS into the game folder.".into());
    }
    let settings = own + "UE4SS-settings.ini";
    if files.iter().any(|f| ieq(f, "ue4ss\\UE4SS-settings.ini"))
        && let Some(raw) = read_file(&settings)
    {
        // No console windows, no hot reload.
        let (text, enc) = decode_text(&raw);
        write_file(&settings, &encode_text(&quiet(&text), enc));
    }
    Ok(())
}
fn quiet(settings: &str) -> String {
    let off = ["ConsoleEnabled", "GuiConsoleEnabled", "GuiConsoleVisible", "EnableHotReloadSystem"];
    let line = |l: &str| {
        let key = l.split_once('=').map_or("", |x| trim(x.0));
        let end = if l.ends_with('\r') { "\r" } else { "" };
        off.iter().find(|k| ieq(k, key)).map_or(l.to_string(), |k| format!("{k} = 0{end}"))
    };
    settings.split('\n').map(line).collect::<Vec<_>>().join("\n")
}

const MODS_TXT: &str = "ue4ss\\Mods\\mods.txt";
/// Takes out the UE4SS copy Surreal added. Mods the user put in it stay, with the list that turns them on.
/// False when a file is in use: then UE4SS.dll and the list stay, so the next try still knows the copy is Surreal's.
fn remove_ue4ss(g: &Game) -> bool {
    const DLL: &str = "ue4ss\\UE4SS.dll";
    let own = own_dir(g);
    let mods = own.clone() + "Mods\\";
    let list = read_text(&(own.clone() + LIST));
    let whole = list.lines().any(|l| l == WHOLE);
    // Only names Surreal can have written there: the list lies in the game's folder, where others can change it.
    let files: Vec<&str> =
        list.lines().filter(|l| needed(l) && zip::safe_name(&l.replace('\\', "/")).is_ok()).collect();
    let listed = |name: &str| files.iter().any(|f| ieq(f, name));

    for f in files.iter().filter(|f| !ieq(f, DLL) && !ieq(f, MODS_TXT)) {
        let p = g.bin_dir.clone() + f;
        // A folder with that name isn't Surreal's.
        if !is_dir(&p) && !delete_file(&p) {
            return false;
        }
        // Then the folders it leaves empty.
        let mut dir = parent_of(f);
        while dir.contains('\\') && fsx::remove_if_empty(Path::new(&(g.bin_dir.clone() + &dir))) {
            dir = parent_of(&dir);
        }
    }
    if !delete_tree(&(mods.clone() + MOD)) || listed(DLL) && !delete_file(&(g.bin_dir.clone() + DLL)) {
        return false;
    }
    let theirs = list_dirs(&mods, "*").len();
    let my_list = whole || listed(MODS_TXT);
    write_mods_txt(&mods, my_list, None);
    // Kept for the user's mods it turns on.
    let empty = read_text(&(mods.clone() + "mods.txt")).lines().all(|l| trim(l).is_empty() || trim(l).starts_with(';'));
    if my_list && (theirs == 0 || empty) {
        delete_file(&(g.bin_dir.clone() + MODS_TXT));
    }
    if theirs > 0 {
        log_line(&format!("In-game check removed from {}; {theirs} other mods kept in {mods}", g.name));
    }
    if whole {
        // With what UE4SS made at runtime (logs, caches).
        for f in list_files(&own, "*").iter().filter(|f| !ieq(f, LIST)) {
            delete_file(&(own.clone() + f));
        }
        for d in list_dirs(&own, "*").iter().filter(|d| theirs == 0 || !ieq(d, "Mods")) {
            delete_tree(&(own.clone() + d));
        }
    } else {
        delete_file(&(own.clone() + "UE4SS.log"));
        fsx::remove_if_empty(Path::new(&mods));
    }
    let gone = delete_file(&(own.clone() + LIST));
    fsx::remove_if_empty(Path::new(&own));
    gone
}

// ---- Surreal's mod ----

/// Switches Surreal's mod on in UE4SS's list of mods, or takes it out (`console`: None). Other lines stay.
/// `ours`: Surreal's own UE4SS copy, which also gets the in-game console.
pub(crate) fn write_mods_txt(mods: &str, ours: bool, console: Option<bool>) -> bool {
    let p = mods.to_string() + "mods.txt";
    let Ok(raw) = read_or_missing(&p) else { return false };
    if !ours {
        // Someone else's list: only Surreal's own line is written or taken out, the rest stays byte for byte.
        let raw = raw.unwrap_or_default();
        return match with_mod(&raw, console.is_some()) {
            Some(new) if new == raw => true,
            Some(new) if new.is_empty() => delete_file(&p),
            Some(new) => write_file(&p, &new),
            None => false,
        };
    }
    let raw = raw.unwrap_or_default();
    let (text, enc) = decode_text(&raw);
    // Surreal's copy has only the mods it needs: lines for mods that aren't there go.
    let (keep, at) = other_mods(&text, |name| !ieq(name, CONSOLE_MOD) && is_dir(&(mods.to_string() + name)));
    let mut lines = keep;
    if let Some(console) = console {
        lines.insert(at, format!("{CONSOLE_MOD} : {}", u8::from(console)));
        lines.insert(at, format!("{MOD} : 1"));
    }
    let new = encode_text(&lines.iter().map(|l| format!("{l}\r\n")).collect::<String>(), enc);
    // Nothing to take out: the file stays as it is.
    let untouched = console.is_none() && lines == without_blank_end(split_lines(&text));
    untouched || new == raw || write_file(&p, &new)
}
const CONSOLE_MOD: &str = "ConsoleEnablerMod";
/// A list of mods with (`on`) or without Surreal's line, all other bytes as they were. None: UTF-16, which UE4SS doesn't
/// read either.
pub(crate) fn with_mod(raw: &[u8], on: bool) -> Option<Vec<u8>> {
    if raw.starts_with(&[0xFF, 0xFE]) || raw.starts_with(&[0xFE, 0xFF]) || raw.contains(&0) {
        return None;
    }
    let text = |l: &[u8]| String::from_utf8_lossy(l.strip_prefix(b"\xEF\xBB\xBF").unwrap_or(l)).into_owned();
    let is_mod = |l: &[u8]| ieq(trim(text(l).split(':').next().unwrap_or("")), MOD);
    let end_of = |l: &[u8]| l.len() - l.strip_suffix(b"\r\n").or(l.strip_suffix(b"\n")).unwrap_or(l).len();
    let mut lines: Vec<Vec<u8>> = raw.split_inclusive(|&b| b == b'\n').map(<[u8]>::to_vec).collect();
    while let Some(i) = lines.iter().position(|l| is_mod(l)) {
        let gone = lines.remove(i);
        // It was the last line and had no line end: that is how the line before it was, too.
        if i == lines.len()
            && end_of(&gone) == 0
            && let Some(l) = lines.last_mut()
        {
            l.truncate(l.len() - end_of(l));
        }
    }
    if on {
        // Before the built-in Keybinds line, which UE4SS wants last.
        let last = |l: &Vec<u8>| ["Keybinds", "; Built-in keybinds"].iter().any(|k| starts_with_i(trim(&text(l)), k));
        let at = lines.iter().position(last).unwrap_or(lines.len());
        let eol: &[u8] = if lines.first().is_some_and(|l| end_of(l) == 1) { b"\n" } else { b"\r\n" };
        let mut line = format!("{MOD} : 1").into_bytes();
        let end = at == lines.len();
        match lines.last_mut() {
            Some(l) if end && end_of(l) == 0 => l.extend(eol),
            _ => line.extend(eol),
        }
        lines.insert(at, line);
    }
    Some(lines.concat())
}
/// The lines that stay, and where Surreal's go: before the built-in Keybinds line, which UE4SS wants last.
pub(crate) fn other_mods(text: &str, stays: impl Fn(&str) -> bool) -> (Vec<String>, usize) {
    let name = |l: &str| trim(l.split(':').next().unwrap_or("")).to_string();
    let mut lines = split_lines(text);
    lines.retain(|l| {
        let n = name(l);
        !ieq(&n, MOD) && (n.is_empty() || n.starts_with(';') || stays(&n))
    });
    let lines = without_blank_end(lines);
    let last = |l: &String| ["Keybinds", "; Built-in keybinds"].iter().any(|k| starts_with_i(trim(l), k));
    let at = lines.iter().position(last).unwrap_or(lines.len());
    (lines, at)
}
fn without_blank_end(mut lines: Vec<String>) -> Vec<String> {
    while lines.last().is_some_and(|l| trim(l).is_empty()) {
        lines.pop();
    }
    lines
}

/// What the mod reads: S is set and verified, V only verified.
pub(crate) fn list_text(entries: &[Entry]) -> String {
    let mut o = "# Surreal Live mode list. S = set and verify, V = verify only (read at startup).\n".to_string();
    for e in entries {
        let engine = ieq(&e.file, "Engine")
            && (ieq(&e.section, "SystemSettings") || ieq(&e.section, "ConsoleVariables"))
            && e.key.contains('.');
        if engine {
            let kind = if e.cvar && !e.startup { 'S' } else { 'V' };
            o += &format!("{kind}\t{}\t{}\n", e.key, e.value);
        }
    }
    o
}
pub fn live_write_list(g: &Game, s: &Selection, e: &[Entry]) -> Result<(), String> {
    refuse_normal(g)?;
    let st = live_state(g);
    if !st.installed {
        return Err("Live mode isn't installed in this game.".into());
    }
    let mods = st.ue4ss_dir.clone() + "Mods\\";
    if !write_file(&(mod_dir(&st) + "list.txt"), list_text(e).as_bytes())
        || !write_mods_txt(&mods, st.ours && my_list(g), Some(s.console))
    {
        return Err("Couldn't write Live mode's list in the game folder.".into());
    }
    Ok(())
}

/// The list of mods in Surreal's UE4SS copy came with it. A folder without UE4SS.dll can have one of the user's.
fn my_list(g: &Game) -> bool {
    read_text(&(own_dir(g) + LIST)).lines().any(|l| l == WHOLE || ieq(l, MODS_TXT))
}
fn dir_writable(dir: &str) -> bool {
    let p = join(dir, &format!("surreal-write-test-{}.tmp", std::process::id()));
    std::fs::File::create_new(&p).is_ok() && delete_file(&p)
}
/// Downloads (or reuses) UE4SS and installs it with Surreal's mod.
pub fn live_install(g: &Game, s: &Selection, e: &[Entry], progress: Progress) -> Result<(), String> {
    if !g.anticheat.is_empty() {
        return Err(format!("Live mode isn't available for games with anti-cheat ({}).", g.anticheat));
    }
    if games::game_running(g) {
        return Err("Close the game first.".into());
    }
    install(g, s, e, &|| {
        let from = ensure_ue4ss(progress)?;
        progress("Adding Surreal's mod to the game", 1.0);
        Ok(from)
    })
}
/// `package`: gets the folder with the unpacked UE4SS; asked only when the game has none.
fn install(g: &Game, s: &Selection, e: &[Entry], package: &dyn Fn() -> Result<String, String>) -> Result<(), String> {
    if g.bin_dir.is_empty() || !dir_writable(&g.bin_dir) {
        return Err(format!(
            "Surreal can't write to the game's folder ({}). Run Surreal as administrator for this game, or move the game out of a protected folder.",
            g.bin_dir
        ));
    }
    refuse_normal(g)?;
    let mut st = live_state(g);
    if !st.ue4ss {
        if st.ours && !remove_ue4ss(g) {
            return Err(IN_USE.into());
        }
        if exists(&(g.bin_dir.clone() + PROXY)) {
            return Err("Another mod already uses dwmapi.dll in this game's folder, so UE4SS can't load. Remove that mod first, or install UE4SS yourself.".into());
        }
        add_ue4ss(g, &package()?)?;
        st = live_state(g);
    }
    let md = mod_dir(&st);
    if !write_file(&(md.clone() + "Scripts\\main.lua"), LUA.replace("{MOD}", MOD).as_bytes())
        || !write_file(&(md + "enabled.txt"), b"")
    {
        return Err("Couldn't write Surreal's Live mode files into the game folder.".into());
    }
    live_write_list(g, s, e)
}

const IN_USE: &str = "Some UE4SS files couldn't be removed. Close the game and try again.";
pub fn live_remove(g: &Game) -> Result<(), String> {
    let st = live_state(g);
    if !st.ue4ss && !st.ours {
        return Ok(());
    }
    if games::game_running(g) {
        return Err("Close the game first.".into());
    }
    remove(g, &st)
}
fn remove(g: &Game, st: &LiveState) -> Result<(), String> {
    if st.ours && !remove_ue4ss(g) {
        return Err(IN_USE.into());
    }
    // Someone else's UE4SS (perhaps put in after Surreal's): remove only Surreal's mod.
    let st = live_state(g);
    if !st.ue4ss {
        return Ok(());
    }
    let gone = delete_tree(&no_slash(&mod_dir(&st)));
    let listed = write_mods_txt(&(st.ue4ss_dir + "Mods\\"), false, None);
    (gone && listed).then_some(()).ok_or("Couldn't remove Surreal's Live mode files.".into())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn put(p: &str, data: &str) {
        assert!(write_file(p, data.as_bytes()), "{p}");
    }
    fn game() -> Game {
        let dir = data_dir().to_string() + "Game\\Binaries\\Win64\\";
        put(&(dir.clone() + "game.exe"), "MZ");
        Game { id: "manual:1".into(), name: "Test".into(), bin_dir: dir, ..Game::new() }
    }
    /// A made-up UE4SS package with the layout of the real one.
    fn package() -> Result<String, String> {
        let d = data_dir().to_string() + "Package\\";
        put(&(d.clone() + PROXY), "MZ proxy");
        put(&(d.clone() + "README.md"), "x");
        put(&(d.clone() + "ue4ss\\UE4SS.dll"), "MZ ue4ss");
        put(
            &(d.clone() + "ue4ss\\UE4SS-settings.ini"),
            "[General]\r\nEnableHotReloadSystem = 1\r\n[Debug]\r\nConsoleEnabled = 1\r\nOther = 1\r\n",
        );
        let mods = d.clone() + "ue4ss\\Mods\\";
        put(
            &(mods.clone() + "mods.txt"),
            "CheatManagerEnablerMod : 1\r\nConsoleEnablerMod : 1\r\n\r\n; Built-in keybinds, do not move up!\r\nKeybinds : 1\r\n",
        );
        for m in
            ["shared\\UEHelpers\\UEHelpers.lua", "ConsoleEnablerMod\\Scripts\\main.lua", "Keybinds\\Scripts\\main.lua"]
        {
            put(&(mods.clone() + m), "-- fake");
        }
        Ok(d)
    }
    fn files(g: &Game) -> Vec<String> {
        let mut v = Vec::new();
        tree(&g.bin_dir, "", &mut v);
        v.sort();
        v
    }
    fn entries() -> Vec<Entry> {
        let e = |file: &str, section: &str, key: &str, startup| Entry {
            file: file.into(),
            section: section.into(),
            key: key.into(),
            value: "1".into(),
            cvar: file == "Engine",
            startup,
            ..Entry::default()
        };
        vec![
            e("Engine", "SystemSettings", "r.A", false),
            e("Engine", "ConsoleVariables", "RHI.B", true),
            e("Input", "/Script/Engine.InputSettings", "bSmooth", true),
            e("DeviceProfiles", "SystemSettings", "r.C", false),
        ]
    }
    fn on(g: &Game) -> Result<(), String> {
        install(g, &Selection::default(), &entries(), &package)
    }
    fn off(g: &Game) -> Result<(), String> {
        remove(g, &live_state(g))
    }

    #[test]
    fn goes_in_and_out_without_a_trace() {
        let _t = test_data();
        let g = game();
        on(&g).unwrap();
        let s = live_state(&g);
        assert!(s.installed && s.ue4ss && s.ours);
        let u = s.ue4ss_dir.clone();
        assert_eq!(
            read_text(&(mod_dir(&s) + "list.txt")).lines().skip(1).collect::<Vec<_>>(),
            ["S\tr.A\t1", "V\tRHI.B\t1"]
        );
        assert!(read_text(&(mod_dir(&s) + "Scripts\\main.lua")).contains(&format!("Mods\\\\{MOD}\\\\")));
        assert_eq!(
            read_text(&(u.clone() + "Mods\\mods.txt")),
            format!("\r\n{MOD} : 1\r\nConsoleEnablerMod : 0\r\n; Built-in keybinds, do not move up!\r\n")
        );
        let ini = read_text(&(u.clone() + "UE4SS-settings.ini"));
        assert!(
            ini.contains("EnableHotReloadSystem = 0\r\n")
                && ini.contains("\r\nConsoleEnabled = 0")
                && ini.contains("Other = 1")
        );
        assert!(!is_dir(&(u.clone() + "Mods\\Keybinds")) && !exists(&(g.bin_dir.clone() + "README.md")));
        put(&(u.clone() + "UE4SS.log"), "log");
        put(&(u + "cache\\x.bin"), "x");
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe"]);
        assert!(!exists(&own_dir(&g)));
        off(&g).unwrap();
    }

    #[test]
    fn the_users_mods_stay_and_work_again() {
        let _t = test_data();
        let g = game();
        on(&g).unwrap();
        let txt = own_dir(&g) + "Mods\\mods.txt";
        put(&(own_dir(&g) + "Mods\\TheirMod\\Scripts\\main.lua"), "x");
        put(&txt, &(read_text(&txt) + "TheirMod : 1\r\n"));
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe", "ue4ss\\Mods\\TheirMod\\Scripts\\main.lua", "ue4ss\\Mods\\mods.txt"]);
        assert!(!read_text(&txt).contains(MOD));
        on(&g).unwrap();
        let t = read_text(&txt);
        assert!(t.contains("TheirMod : 1") && t.contains(&format!("{MOD} : 1")));
    }

    #[test]
    fn someone_elses_ue4ss_keeps_its_files() {
        let _t = test_data();
        for flat in [false, true] {
            let g = game();
            let u = if flat { g.bin_dir.clone() } else { own_dir(&g) };
            put(&(g.bin_dir.clone() + PROXY), "theirs");
            put(&(u.clone() + "UE4SS.dll"), "theirs");
            put(&(u.clone() + "Mods\\mods.txt"), "TheirMod : 1\nKeybinds : 1\n\n");
            let before = files(&g);
            install(&g, &Selection::default(), &entries(), &|| Err("not needed".into())).unwrap();
            let s = live_state(&g);
            assert!(s.installed && !s.ours);
            assert_eq!(
                read_text(&(u.clone() + "Mods\\mods.txt")),
                format!("TheirMod : 1\n{MOD} : 1\nKeybinds : 1\n\n")
            );
            off(&g).unwrap();
            assert_eq!(files(&g), before);
            assert_eq!(read_text(&(u.clone() + "Mods\\mods.txt")), "TheirMod : 1\nKeybinds : 1\n\n");
            // A second time there is nothing to take out: not even line ends change.
            put(&(u.clone() + "Mods\\mods.txt"), "TheirMod : 1\n\n");
            off(&g).unwrap();
            assert_eq!(read_text(&(u + "Mods\\mods.txt")), "TheirMod : 1\n\n");
            delete_tree(&no_slash(&g.bin_dir));
        }
    }

    #[test]
    fn someone_elses_list_comes_back_byte_for_byte() {
        for t in [
            "",
            "A : 1",
            "A : 1\r\n",
            "A : 1\n\n",
            "A : 1\nKeybinds : 1",
            "Keybinds : 1",
            "\u{FEFF}; K\u{E4}se\r\nA : 0",
        ] {
            let on = with_mod(t.as_bytes(), true).unwrap();
            let line = format!("{MOD} : 1");
            assert_eq!(String::from_utf8(on.clone()).unwrap().lines().filter(|l| *l == line).count(), 1, "{t:?}");
            assert_eq!(with_mod(&on, true).unwrap(), on, "{t:?}");
            assert_eq!(with_mod(&on, false).unwrap(), t.as_bytes(), "{t:?}");
        }
        assert_eq!(with_mod(b"\xFF\xFEA\0", true), None);
    }

    #[test]
    fn leaves_the_normal_version_alone() {
        let _t = test_data();
        for (dll, list) in [(true, true), (true, false), (false, true)] {
            let g = game();
            let own = own_dir(&g);
            if dll {
                put(&(own.clone() + "UE4SS.dll"), "MZ");
            }
            if list {
                put(&(own.clone() + NORMAL_LIST), "x");
            } else {
                put(&format!("{own}Mods\\{NORMAL_MOD}\\Scripts\\main.lua"), "x");
            }
            let before = files(&g);
            let s = live_state(&g);
            assert!(!s.installed && !s.ours);
            assert!(on(&g).unwrap_err().starts_with("The normal Surreal"));
            assert!(live_write_list(&g, &Selection::default(), &[]).unwrap_err().starts_with("The normal Surreal"));
            off(&g).unwrap();
            assert_eq!(files(&g), before);
            delete_tree(&no_slash(&g.bin_dir));
        }
    }

    #[test]
    fn a_copy_that_fails_is_taken_out_and_theirs_stays() {
        let _t = test_data();
        let g = game();
        // A folder in the way of a file, and a file of the user's.
        put(&(own_dir(&g) + "UE4SS-settings.ini\\x"), "x");
        put(&(own_dir(&g) + "notes.txt"), "mine");
        let before = files(&g);
        assert_eq!(on(&g).unwrap_err(), "Couldn't copy UE4SS into the game folder.");
        assert_eq!(files(&g), before);

        delete_tree(&(own_dir(&g) + "UE4SS-settings.ini"));
        on(&g).unwrap();
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe", "ue4ss\\notes.txt"]);

        put(&(g.bin_dir.clone() + PROXY), "another mod");
        assert!(on(&g).unwrap_err().starts_with("Another mod already uses"));
        assert_eq!(read_text(&(g.bin_dir.clone() + PROXY)), "another mod");
    }

    #[test]
    fn repairs_a_copy_that_lost_its_dll() {
        let _t = test_data();
        let g = game();
        on(&g).unwrap();
        delete_file(&(own_dir(&g) + "UE4SS.dll"));
        let s = live_state(&g);
        assert!(s.ours && !s.ue4ss && !s.installed);
        on(&g).unwrap();
        assert!(live_state(&g).installed);
        delete_file(&(own_dir(&g) + "UE4SS.dll"));
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe"]);
    }

    #[test]
    fn a_changed_list_cant_reach_other_files() {
        let _t = test_data();
        let g = game();
        on(&g).unwrap();
        let outside = data_dir().to_string() + "Game\\keep.txt";
        put(&outside, "x");
        let list = own_dir(&g) + LIST;
        let bad =
            "game.exe\n..\\..\\keep.txt\nue4ss\\..\\game.exe\nue4ss\\..\\..\\..\\keep.txt\nC:\\x\n\\\\a\\b\nue4ss\\\n";
        put(&list, &(read_text(&list) + bad));
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe"]);
        assert!(is_file(&outside));
    }

    #[test]
    fn a_file_in_use_keeps_the_list() {
        use std::os::windows::fs::OpenOptionsExt;
        let _t = test_data();
        let g = game();
        on(&g).unwrap();
        let held = std::fs::OpenOptions::new().read(true).share_mode(1).open(own_dir(&g) + "UE4SS.dll").unwrap();
        assert_eq!(off(&g).unwrap_err(), IN_USE);
        assert!(live_state(&g).ours && live_state(&g).ue4ss);
        drop(held);
        off(&g).unwrap();
        assert_eq!(files(&g), ["game.exe"]);
    }

    #[test]
    fn only_what_the_check_needs_is_copied() {
        for f in [
            "dwmapi.dll",
            "ue4ss\\UE4SS.dll",
            "UE4SS\\Mods\\mods.txt",
            "ue4ss\\Mods\\shared\\a\\b.lua",
            "ue4ss\\LICENSE",
        ] {
            assert!(needed(f), "{f}");
        }
        for f in ["README.md", "", "ue4ss", "ue4ss\\Mods\\BPModLoaderMod\\Scripts\\main.lua", "x\\dwmapi.dll"] {
            assert!(!needed(f), "{f}");
        }
    }

    #[test]
    fn unpacks_only_whole_packages() {
        let _t = test_data();
        let d = data_dir().to_string() + "Out\\";
        let limits = zip::Limits::default();
        let good = zip::build_stored(&[("dwmapi.dll", b"a"), ("ue4ss/UE4SS.dll", b"b"), ("ue4ss/Mods/X/x.lua", b"c")]);
        unpack(&good, limits, &d).unwrap();
        let mut v = Vec::new();
        tree(&d, "", &mut v);
        assert_eq!(v, ["ue4ss\\UE4SS.dll", "dwmapi.dll"]);
        assert!(unpack(&good[..good.len() - 30], limits, &d).is_err());
        delete_tree(&no_slash(&d));
        assert!(unpack(&zip::build_stored(&[("dwmapi.dll", b"a")]), limits, &d).is_err());
        assert!(unpack(&zip::build_stored(&[("../dwmapi.dll", b"a")]), limits, &d).is_err());
    }

    #[test]
    fn uses_an_unpacked_copy_only_with_its_note() {
        let _t = test_data();
        let cache = data_dir().to_string() + "Cache\\UE4SS\\";
        put(&(cache.clone() + "v4.0.0\\dwmapi.dll"), "MZ");
        put(&(cache.clone() + "v4.0.0.ok"), UE4SS_SHA);
        assert_eq!(ensure_ue4ss(&|_, _| {}).unwrap(), cache.clone() + "v4.0.0\\");
        delete_file(&(cache.clone() + "v4.0.0.ok"));
        let fake = data_dir().to_string() + "fake.zip";
        assert!(write_file(&fake, &zip::build_stored(&[("dwmapi.dll", b"MZ"), ("ue4ss/UE4SS.dll", b"MZ")])));
        // SAFETY: only this test, under the lock, uses the variable.
        unsafe { std::env::set_var("SURREAL_TEST_UE4SS_ZIP", &fake) };
        let r = ensure_ue4ss(&|_, _| {});
        // SAFETY: as above.
        unsafe { std::env::remove_var("SURREAL_TEST_UE4SS_ZIP") };
        assert!(r.unwrap_err().contains("didn't match the official file"));
        assert!(!exists(&(cache + "v4.0.0.ok")));
    }

    #[test]
    fn learns_from_the_report() {
        let mut c = Caps::default();
        let t = "T\t1\r\nE\t5.3\r\nB\t1\r\nC\tr.RayTracing\t1\t\r\nC\tr.DynamicGlobalIlluminationMethod\t2\t\r\n\
                 C\tr.Lumen.HardwareRayTracing\t1\tours\r\nC\tr.Nanite.ProjectEnabled\t0\nC\tr.ReflectionMethod\tx\nC\tr.Sha";
        assert!(caps_from_report(t, &mut c));
        let want = Caps {
            readback: Some(true),
            rt: Some(true),
            lumen_gi: Some(false),
            nanite: Some(false),
            ..Caps::default()
        };
        assert_eq!(c, want);
        assert!(!caps_from_report("", &mut c) && !caps_from_report("C\nB\nC\ta\n\u{fffd}", &mut c));
    }

    #[test]
    fn tells_why_ue4ss_did_not_start() {
        let _t = test_data();
        let s = LiveState { ue4ss_dir: data_dir().into(), ..LiveState::default() };
        assert_eq!(live_problem(&s), "");
        put(&(s.ue4ss_dir.clone() + "UE4SS.log"), "ok\r\n [x] AOB scan failed \r\nFatal Error\r\n");
        assert_eq!(live_problem(&s), "[x] AOB scan failed");
        assert_eq!(live_problem(&s), "[x] AOB scan failed");
        put(&(s.ue4ss_dir.clone() + "UE4SS.log"), "all fine");
        assert_eq!(live_problem(&s), "");
    }
}
