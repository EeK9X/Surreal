//! Unity, Frostbite and RE Engine games. Port of src/engines.cpp.
//!
//! - Unity: `<Game>_Data\boot.config` (key=value, read at startup) and the player's documented command-line options,
//!   which reach the game when Surreal starts it. Checked with the game's Player.log.
//! - Frostbite: user.cfg next to the game (lines "Name Value", read at startup by the Frostbite games that still
//!   honor it). Dead Space also gets Ishimura Patch's ishimurapatch.ini when that mod is installed.
//! - RE Engine and other games: no settings are written; Surreal measures stutter and points to tools.
//!
//! These files get no comment markers (how the engines read them isn't documented). Instead every changed line is
//! recorded in Data\Games\<id>.orig.txt with the original, so Apply can be undone exactly.
use std::collections::BTreeSet;
use std::fs::File;
use std::io::{Read, Seek, SeekFrom};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use appkit::sys;
use windows::Win32::Graphics::Gdi::{DEVMODEW, ENUM_CURRENT_SETTINGS, EnumDisplaySettingsW};
use windows::Win32::UI::Shell::FOLDERID_LocalAppDataLow;

use crate::base::*;
use crate::games::game_running;
use crate::types::*;
use crate::{apply, catalog, games};

const CLOSE_FIRST: &str = "Close the game first.";

/// Sidebar group: "Unity", "Frostbite", "RE Engine", "Other games".
pub fn engine_label(e: Engine) -> &'static str {
    match e {
        Engine::Unreal => "Unreal Engine",
        Engine::Unity => "Unity",
        Engine::Frostbite => "Frostbite",
        Engine::Re => "RE Engine",
        Engine::Other => "Other games",
    }
}

// ---- detection ----

/// Programs that come with a game but aren't the game.
fn helper_exe(name: &str) -> bool {
    const HELPERS: &str = "*Uninstall* unins* *Launcher* *Redist* dxsetup* *CrashHandler* *CrashReport* *Setup* EAAntiCheat* EasyAntiCheat* BEService* *Installer* \
        Cleanup* Touchup* *Benchmark* *Helper* *Updater* *Bootstrap* dotNetFx* *Config* *Settings* *Trial* *Server*";
    HELPERS.split(' ').any(|h| wild(h, name))
}
fn largest_exe(dir: &str) -> Option<String> {
    let mut best = (0, None);
    for n in list_files(dir, "*.exe") {
        let p = join(dir, &n);
        let size = file_size(&p);
        if size > best.0 && !helper_exe(&n) {
            best = (size, Some(p));
        }
    }
    best.1
}
/// The first bytes of a file that may still be open in the game, or with `from_end` the last ones.
fn read_part(p: &str, max: u64, from_end: bool) -> Vec<u8> {
    let read = || -> std::io::Result<Vec<u8>> {
        let mut f = File::open(p)?;
        if from_end {
            let size = f.metadata()?.len();
            f.seek(SeekFrom::Start(size.saturating_sub(max)))?;
        }
        let mut b = Vec::new();
        f.take(max).read_to_end(&mut b)?;
        Ok(b)
    };
    read().unwrap_or_default()
}
/// "2022.3.20f1", "5.6.7p4" or "6000.0.23f1" inside the first bytes of a Unity data file.
pub(crate) fn find_unity_version(b: &[u8]) -> Option<String> {
    let digits = |from: usize| b[from..].iter().take_while(|c| c.is_ascii_digit()).count();
    let version_at = |start: usize| -> Option<String> {
        let mut at = start;
        for end in [Some(b'.'), Some(b'.'), None] {
            let n = digits(at);
            let next = *b.get(at + n)?;
            if !(1..=4).contains(&n) || end.map_or(!b"abfpx".contains(&next), |e| next != e) {
                return None;
            }
            at += n + 1;
        }
        let n = digits(at);
        let v = std::str::from_utf8(b.get(start..at + n)?).ok()?;
        (n > 0 && matches!(atoi(v), 3..=5 | 2017..=2030 | 6000..=7100)).then(|| v.into())
    };
    (0..b.len())
        .filter(|&i| b[i].is_ascii_digit() && (i == 0 || !b[i - 1].is_ascii_digit() && b[i - 1] != b'.'))
        .find_map(version_at)
}
fn unity_version(g: &mut Game) {
    let found = ["globalgamemanagers", "data.unity3d", "mainData", "level0"]
        .iter()
        .find_map(|f| find_unity_version(&read_part(&(g.data_dir.clone() + f), 4096, false)))
        .or_else(|| {
            let v = file_version(&(g.bin_dir.clone() + "UnityPlayer.dll"));
            (atoi(&v) > 0).then(|| v.rsplit_once('.').map_or(v.clone(), |x| x.0.into()))
        });
    if let Some(v) = found {
        g.eng_text = v;
    }
    if let Some((major, rest)) = g.eng_text.split_once('.') {
        g.eng_ver = atoi(major).saturating_mul(100).saturating_add(atoi(rest));
    }
}
fn unity_in(g: &mut Game, dir: &str) -> bool {
    for d in list_dirs(dir, "*_Data") {
        let name = d.get(..d.len().saturating_sub(5)).unwrap_or("");
        let exe = join(dir, &format!("{name}.exe"));
        // A dedicated server next to the game isn't the game.
        if !is_file(&exe) || contains_i(name, "server") {
            continue;
        }
        let data = with_slash(&join(dir, &d));
        let has_file = |f: &&str| is_file(&(data.clone() + f));
        if !is_file(&join(dir, "UnityPlayer.dll"))
            && !["globalgamemanagers", "data.unity3d", "mainData"].iter().any(has_file)
            && !["Managed", "il2cpp_data"].iter().any(|f| is_dir(&(data.clone() + f)))
        {
            continue;
        }
        g.engine = Engine::Unity;
        g.exe = exe;
        g.bin_dir = with_slash(dir);
        g.data_dir = data;
        g.il2cpp = is_file(&join(dir, "GameAssembly.dll"));
        unity_version(g);
        return true;
    }
    false
}
fn frostbite_in(dir: &str) -> bool {
    ["Data", "Patch"].iter().map(|d| join(dir, d)).any(|d| {
        is_file(&join(&d, "initfs_Win32"))
            || is_file(&join(&d, "layout.toc")) && (is_dir(&join(&d, "Win32")) || is_file(&join(&d, "cas.cat")))
    })
}
fn find_engine(g: &mut Game, root: &str) -> bool {
    let root = no_slash(root);
    if !is_dir(&root) {
        return false;
    }
    g.install_dir = with_slash(&root);
    let mut dirs = vec![root.clone()];
    dirs.extend(
        list_dirs(&root, "*")
            .iter()
            .filter(|d| {
                !d.starts_with('.')
                    && !["_CommonRedist", "Redist", "__Installer", "EasyAntiCheat"].iter().any(|x| ieq(x, d))
                    && !wild("*_Data", d)
            })
            .map(|d| join(&root, d)),
    );
    if dirs.iter().any(|d| unity_in(g, d)) {
        return true;
    }
    for d in &dirs {
        let engine = if frostbite_in(d) {
            Engine::Frostbite
        } else if is_file(&join(d, "re_chunk_000.pak")) {
            Engine::Re
        } else {
            continue;
        };
        let Some(exe) = largest_exe(d) else { continue };
        g.engine = engine;
        g.exe = exe;
        g.bin_dir = with_slash(d);
        return true;
    }
    false
}
/// Unity, Frostbite or RE Engine in this folder.
pub fn detect_other_engine(g: &mut Game, root: &str) -> bool {
    let found = find_engine(g, root);
    if found {
        other_engine_fill(g);
    }
    found
}
/// config_dir and friends for a non-Unreal game.
pub fn other_engine_fill(g: &mut Game) {
    if g.bin_dir.is_empty() {
        g.bin_dir = with_slash(&parent_of(&g.exe));
    }
    for s in [&mut g.project, &mut g.platform, &mut g.saved_dir, &mut g.ver_source] {
        s.clear();
    }
    (g.ue_major, g.ue_minor, g.ver_guessed) = (0, 0, false);
    g.config_dir = if g.engine == Engine::Unity { g.data_dir.clone() } else { g.install_dir.clone() };
    g.config_confirmed = true;
    g.anticheat = games::detect_anticheat(&g.install_dir, &g.bin_dir);
}

/// Main display, Hz (60 if unknown).
pub fn refresh_rate() -> i32 {
    let t = env("SURREAL_TEST_HZ");
    if !t.is_empty() {
        return atoi(&t);
    }
    let mut dm = DEVMODEW { dmSize: size_of::<DEVMODEW>() as u16, ..Default::default() };
    // SAFETY: the struct says its size.
    let ok = unsafe { EnumDisplaySettingsW(None, ENUM_CURRENT_SETTINGS, &mut dm) }.as_bool();
    // 0 and 1 stand for "the hardware's default".
    if ok && dm.dmDisplayFrequency > 1 { dm.dmDisplayFrequency as i32 } else { 60 }
}

pub fn launch_args_for(s: &Selection, entries: &[Entry]) -> String {
    let mut a: Vec<&str> = Vec::new();
    for e in entries.iter().filter(|e| ieq(&e.file, "Args")) {
        a.extend([e.key.as_str(), &e.value]);
    }
    a.push(&s.launch_args);
    a.retain(|x| !x.is_empty());
    a.join(" ")
}

/// A file next to the game's program; empty when the folder isn't known.
fn beside(g: &Game, name: &str) -> String {
    let d = if g.bin_dir.is_empty() { &g.install_dir } else { &g.bin_dir };
    if d.is_empty() { String::new() } else { join(d, name) }
}

// ---- Ishimura Patch ----

const NO_RECORD: &str =
    "Couldn't write in Surreal's Data folder, so nothing was changed. Is the drive full or read-only?";

fn has_patch(g: &Game) -> bool {
    g.engine == Engine::Frostbite && is_file(&beside(g, "ishimurapatch.asi"))
}
pub fn ishimura_state(g: &Game) -> Ishimura {
    if !has_patch(g) {
        return Ishimura::default();
    }
    let there = |f: &str| Some(beside(g, f)).filter(|p| is_file(p)).unwrap_or_default();
    let mut s = Ishimura {
        installed: true,
        asi: beside(g, "ishimurapatch.asi"),
        ini: there("ishimurapatch.ini"),
        loader: ["winmm.dll", "dinput8.dll"].into_iter().find(|f| is_file(&beside(g, f))).unwrap_or("").into(),
        log: there("ishimurapatch.log"),
        ..Ishimura::default()
    };
    if !s.log.is_empty() {
        s.log_time = file_time(&s.log);
        s.ran = s.log_time >= file_time(&s.asi);
        // The newest part is enough to count hitches.
        let raw = read_part(&s.log, 4 << 20, true).to_ascii_uppercase();
        s.hitches = raw.split(|&c| c == b'\n').filter(|l| l.windows(5).any(|w| w == b"HITCH")).count() as i32;
    }
    s
}
pub fn ishimura_game(g: &Game) -> bool {
    g.engine == Engine::Frostbite && ieq(file_part(&g.exe), "Dead Space.exe")
}
/// Checked again after 2 s, for the catalog.
pub fn ishimura_installed_cached(g: &Game) -> bool {
    static LAST: Mutex<Option<(String, Instant, bool)>> = Mutex::new(None);
    let mut last = lock(&LAST);
    match &*last {
        Some((id, at, v)) if *id == g.id && at.elapsed() < Duration::from_secs(2) => *v,
        _ => {
            let v = has_patch(g);
            *last = Some((g.id.clone(), Instant::now(), v));
            v
        }
    }
}
/// winmm.dll <-> dinput8.dll
pub fn ishimura_switch_loader(g: &Game) -> Result<(), String> {
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    let switched = ini_read(&game_file(g, ".ini"), "Ishimura", "Switched") == "1";
    if !switched && let Some(why) = apply::normal_version_here(g) {
        return Err(why);
    }
    switch_loader(g, switched)
}
fn switch_loader(g: &Game, switched: bool) -> Result<(), String> {
    let s = ishimura_state(g);
    if !s.installed {
        return Err("Ishimura Patch isn't installed.".into());
    }
    let (own, ea) = (beside(g, "winmm.dll"), beside(g, "dinput8.dll"));
    let remember = |on: bool| ini_write(&game_file(g, ".ini"), "Ishimura", "Switched", on.then_some("1"));
    if s.loader == "winmm.dll" && !exists(&ea) {
        // Written down first: without it Surreal would never switch back.
        if !remember(true) {
            return Err(NO_RECORD.into());
        }
        if !move_file(&own, &ea) {
            remember(switched);
            return Err("Couldn't rename winmm.dll. Is the game folder read-only?".into());
        }
        log_line(&format!("Ishimura Patch: winmm.dll renamed to dinput8.dll in {}", parent_of(&own)));
        return Ok(());
    }
    if switched && s.loader == "dinput8.dll" {
        if !move_file(&ea, &own) {
            return Err("Couldn't rename dinput8.dll back.".into());
        }
        remember(false);
        log_line(&format!("Ishimura Patch: dinput8.dll renamed back to winmm.dll in {}", parent_of(&own)));
        return Ok(());
    }
    Err(if s.loader.is_empty() {
        "Ishimura Patch's loader (winmm.dll) isn't in the game folder. Install the patch again from its page.".into()
    } else {
        format!("The patch already uses {}, and Surreal didn't rename it, so it leaves it alone.", s.loader)
    })
}

// ---- RE Engine ----

const CACHES: [&str; 2] = ["shader.cache2", "shader.cache"];

pub fn reframework_installed(g: &Game) -> bool {
    is_dir(&beside(g, "reframework")) || is_file(&beside(g, "dinput8.dll")) && is_file(&beside(g, "re2_fw_config.txt"))
}
/// shader.cache2 / shader.cache in the game folder, empty if none.
pub fn re_shader_cache(g: &Game) -> String {
    CACHES.iter().map(|f| beside(g, f)).find(|p| is_file(p)).unwrap_or_default()
}
/// Moves it into Surreal's backups.
pub fn re_rebuild_shader_cache(g: &Game) -> Result<(), String> {
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    let src = re_shader_cache(g);
    if src.is_empty() {
        return Err("The game hasn't made a shader cache yet.".into());
    }
    set_cache_aside(&src, &apply::backups_dir(g))
}
fn set_cache_aside(src: &str, backups: &str) -> Result<(), String> {
    let (dir, new) = (join(backups, "ShaderCache"), join(backups, "ShaderCache.new"));
    // One that couldn't be filed last time is the newest copy.
    if CACHES.iter().any(|c| is_file(&join(&new, c))) && !(delete_tree(&dir) && move_file(&new, &dir)) {
        return Err(NO_RECORD.into());
    }
    // Move the cache in first; the copy from an earlier rebuild is replaced only once that worked.
    delete_tree(&new);
    if !write_file(&join(&new, "where.txt"), src.as_bytes()) {
        return Err(NO_RECORD.into());
    }
    if !move_file(src, &join(&new, file_part(src))) {
        delete_tree(&new);
        return Err(format!("Couldn't move {src}. Is it in use?"));
    }
    delete_tree(&dir);
    if !move_file(&new, &dir) {
        return Err(format!("Moved the cache, but couldn't file it in Surreal's backups: it's in {new}"));
    }
    log_line(&format!("Shader cache moved to backups: {src}"));
    Ok(())
}
/// Puts the moved one back (restore_cache_flow in src/app.cpp, without the messages).
pub fn re_restore_shader_cache(g: &Game) -> Result<(), String> {
    let dir = join(&apply::backups_dir(g), "ShaderCache");
    put_cache_back(g, &dir, game_running)
}
fn put_cache_back(g: &Game, dir: &str, running: fn(&Game) -> bool) -> Result<(), String> {
    const FAILED: &str = "Couldn't put it back. Is the game folder read-only?";
    let place = read_text(&join(dir, "where.txt"));
    let name = CACHES.into_iter().find(|n| ieq(n, file_part(trim(&place))));
    let Some((saved, dst)) = name.map(|n| (join(dir, n), beside(g, n))).filter(|(s, d)| is_file(s) && !d.is_empty())
    else {
        return Err("Surreal has no saved shader cache for this game.".into());
    };
    if running(g) {
        return Err(CLOSE_FIRST.into());
    }
    // Set the rebuilt cache aside first, so a failed move loses nothing.
    let aside = dst.clone() + ".surrealrust-new";
    let had = is_file(&dst);
    if had && !(delete_file(&aside) && move_file(&dst, &aside)) {
        return Err(FAILED.into());
    }
    if !move_file(&saved, &dst) {
        if had {
            move_file(&aside, &dst);
        }
        return Err(FAILED.into());
    }
    if had {
        delete_file(&aside);
    }
    delete_tree(dir);
    Ok(())
}

// ---- the files Surreal changes ----

/// Boot, UserCfg, Ishimura -> full path, empty if none.
pub fn other_file_path(g: &Game, file: &str) -> String {
    if ieq(file, "Boot") && !g.data_dir.is_empty() {
        join(&g.data_dir, "boot.config")
    } else if ieq(file, "UserCfg") && g.engine == Engine::Frostbite {
        beside(g, "user.cfg")
    } else if ieq(file, "Ishimura") && has_patch(g) {
        beside(g, "ishimurapatch.ini")
    } else {
        String::new()
    }
}

/// A text file as lines. Except in UTF-16, a character stands for one byte of the file ([`TextFile::own`] turns text into
/// that), so lines keep their bytes in any encoding, in the record of changes too. Everything Surreal doesn't change (encoding, each line's own end, blank lines at the end, a
/// missing final line end) is kept, so undoing gives the file back byte for byte.
struct TextFile {
    path: String,
    /// Without the \n; a \r before it stays.
    lines: Vec<String>,
    enc: Enc,
    existed: bool,
    crlf: bool,
    final_nl: bool,
}
impl TextFile {
    /// An empty one when the file isn't there. One that is there but can't be read is an error, never "empty".
    fn load(path: &str) -> Result<TextFile, String> {
        let raw = apply::read_existing(path)?;
        let existed = raw.is_some();
        let raw = raw.unwrap_or_default();
        let (decoded, enc) = decode_text(&raw);
        // Cut-off or broken UTF-16 would not be written back as it was.
        if raw.starts_with(&[0xFE, 0xFF]) || enc == Enc::Utf16 && encode_text(&decoded, enc) != raw {
            return Err(format!("{path} is in a text format Surreal can't write, so it leaves the file alone."));
        }
        let text = if enc == Enc::Utf16 { decoded } else { as_chars(raw.strip_prefix(BOM).unwrap_or(&raw)) };
        // A lone \r at the very end counts too: a line added after it would make the two one line end.
        let crlf = text.contains("\r\n") || !text.contains('\n') || text.ends_with('\r');
        let final_nl = text.is_empty() || text.ends_with('\n');
        let mut lines: Vec<String> = text.split('\n').map(Into::into).collect();
        if final_nl {
            lines.pop();
        } else if crlf && let Some(l) = lines.last_mut() {
            l.push('\r'); // Off again in `save`, unless a line comes after it.
        }
        Ok(TextFile { path: path.into(), lines, enc, existed, crlf, final_nl })
    }
    fn save(&self) -> bool {
        let mut text = self.lines.join("\n");
        if !self.final_nl {
            if self.crlf && text.ends_with('\r') {
                text.pop();
            }
        } else if !self.lines.is_empty() {
            text.push('\n');
        }
        let ro = is_readonly(&self.path);
        let ok = is_dir(&parent_of(&self.path)) && write_file(&self.path, &self.bytes(&text));
        if ro {
            set_readonly(&self.path, true);
        }
        ok
    }
    fn bytes(&self, text: &str) -> Vec<u8> {
        let mut raw = if self.enc == Enc::Utf8Bom { BOM.to_vec() } else { Vec::new() };
        match self.enc {
            Enc::Utf16 => encode_text(text, Enc::Utf16),
            _ => {
                raw.extend(text.chars().map(|c| c as u8));
                raw
            }
        }
    }
    /// Text the way the lines hold it.
    fn own(&self, text: &str) -> String {
        match self.enc {
            Enc::Utf16 => text.into(),
            Enc::Ansi => as_chars(&apply::ansi_bytes(text)),
            _ => as_chars(text.as_bytes()),
        }
    }
    fn line(&self, text: &str) -> String {
        text.to_string() + if self.crlf { "\r" } else { "" }
    }
    /// The last line that holds this key: these files are read from top to bottom, so the game uses a later double.
    /// An empty section means the whole file.
    fn find(&self, file: &str, section: &str, key: &str) -> Option<usize> {
        let (mut inside, mut found) = (section.is_empty(), None);
        for (i, l) in self.lines.iter().enumerate() {
            if let Some(h) = header(l) {
                inside = section.is_empty() || ieq(h, section);
            } else if inside && line_key(file, l).is_some_and(|k| ieq(k, key)) {
                found = Some(i);
            }
        }
        found
    }
    /// Header and end of the last section with this name.
    fn section(&self, name: &str) -> Option<(usize, usize)> {
        let at = self.lines.iter().rposition(|l| header(l).is_some_and(|h| ieq(h, name)))?;
        let n = self.lines[at + 1..].iter().take_while(|l| header(l).is_none()).count();
        Some((at, at + 1 + n))
    }
    /// After the last line with text of the section. True: the section wasn't there and is new.
    fn insert(&mut self, section: &str, text: &str) -> bool {
        let (from, to, new) = match self.section(section).filter(|_| !section.is_empty()) {
            Some((from, to)) => (from, to, false),
            None => (0, self.lines.len(), !section.is_empty()),
        };
        let at = self.lines[from..to].iter().rposition(|l| !blank(l)).map_or(from, |i| from + i + 1);
        let mut add = vec![self.line(text)];
        if new {
            add.insert(0, self.line(&format!("[{section}]")));
            if at > 0 {
                add.insert(0, self.line(""));
            }
        }
        self.lines.splice(at..at, add);
        new
    }
    /// Takes out a section Surreal added, once nothing is left in it.
    fn drop_section(&mut self, name: &str) -> bool {
        let Some((at, end)) = self.section(name) else { return false };
        if !self.lines[at + 1..end].iter().all(|l| blank(l)) {
            return false;
        }
        let from = if at > 0 && blank(&self.lines[at - 1]) { at - 1 } else { at };
        self.lines.drain(from..=at);
        true
    }
}
const BOM: &[u8] = &[0xEF, 0xBB, 0xBF];
fn as_chars(raw: &[u8]) -> String {
    raw.iter().map(|&b| char::from(b)).collect()
}
fn blank(l: &str) -> bool {
    trim(l).is_empty()
}
fn header(l: &str) -> Option<&str> {
    trim(l).strip_prefix('[')?.split_once(']').map(|x| trim(x.0))
}
/// None for comments, headers and blank lines.
fn line_key<'a>(file: &str, l: &'a str) -> Option<&'a str> {
    let t = trim(l);
    if t.is_empty() || t.starts_with([';', '#', '[']) || t.starts_with("//") {
        return None;
    }
    let ends: &[char] = if ieq(file, "UserCfg") { &[' ', '\t', '='] } else { &['='] };
    t.split(ends).next().map(trim)
}
/// Why a file in the game folder couldn't be written, in words the player can act on.
fn write_failed(g: &Game, path: &str) -> String {
    let why = if g.store == Store::Xbox || contains_i(path, "\\WindowsApps\\") {
        "Xbox app games are locked by Windows, so Surreal can't change their files."
    } else if contains_i(path, "\\Program Files") {
        "Games under Program Files need administrator rights: close Surreal, right-click Surreal.exe, choose \"Run as administrator\" and try again."
    } else {
        "Is the file open in another program, or marked read-only?"
    };
    format!("Couldn't write {path}. {why}")
}

// ---- the record of changes ----

#[derive(Clone, Copy, Debug, PartialEq)]
enum Kind {
    /// Surreal added the line.
    Added,
    /// Surreal replaced the original line.
    Line,
    /// Surreal created the file.
    Created,
    /// Surreal added the section's header.
    Section,
}
/// One change, a line in Data\Games\<id>.orig.txt (or .proof.txt):
/// file, section, key, kind (A, L, C or S), original line, line Surreal wrote; tabs between them.
#[derive(Clone, Debug, PartialEq)]
pub(crate) struct Orig {
    file: String,
    section: String,
    key: String,
    kind: Kind,
    line: String,
    written: String,
}
const KINDS: [(&str, Kind); 4] = [("A", Kind::Added), ("L", Kind::Line), ("C", Kind::Created), ("S", Kind::Section)];
const ESCAPES: [(char, char); 4] = [('\\', '\\'), ('\t', 't'), ('\r', 'r'), ('\n', 'n')];

fn esc(s: &str) -> String {
    let mut o = String::new();
    for c in s.chars() {
        match ESCAPES.iter().find(|e| e.0 == c) {
            Some(e) => o.extend(['\\', e.1]),
            None => o.push(c),
        }
    }
    o
}
fn unesc(s: &str) -> String {
    let (mut o, mut it) = (String::new(), s.chars());
    while let Some(c) = it.next() {
        let next = if c == '\\' { it.next() } else { None };
        o.push(next.map_or(c, |n| ESCAPES.iter().find(|e| e.1 == n).map_or(n, |e| e.0)));
    }
    o
}
pub(crate) fn parse_orig(l: &str) -> Option<Orig> {
    let f: Vec<&str> = l.split('\t').collect();
    let [file, section, key, kind, line, written] = f[..] else { return None };
    let kind = KINDS.iter().find(|k| k.0 == kind)?.1;
    let [file, section, key, line, written] = [file, section, key, line, written].map(unesc);
    Some(Orig { file, section, key, kind, line, written })
}
/// An error when the record is there but can't be read: without it nothing could be undone.
pub(crate) fn load_orig(p: &str) -> Result<Vec<Orig>, String> {
    let raw = apply::read_existing(p)?.unwrap_or_default();
    Ok(split_lines(&decode_text(&raw).0).iter().filter_map(|l| parse_orig(l)).collect())
}
fn has_record(p: &str) -> bool {
    load_orig(p).map_or(true, |v| !v.is_empty())
}
fn save_orig(p: &str, v: &[Orig]) -> bool {
    if v.is_empty() {
        return delete_file(p);
    }
    let mut o = String::new();
    for x in v {
        let kind = KINDS.iter().find(|k| k.1 == x.kind).map_or("", |k| k.0);
        o += &[&esc(&x.file), &esc(&x.section), &esc(&x.key), kind, &esc(&x.line), &esc(&x.written)].join("\t");
        o += "\r\n";
    }
    write_file(p, &encode_text(&o, Enc::Utf8Bom))
}
fn orig_path(g: &Game) -> String {
    game_file(g, ".orig.txt")
}
fn proof_path(g: &Game) -> String {
    game_file(g, ".proof.txt")
}
/// Still the line Surreal wrote? (A game update or the player may have changed it since.)
fn still_ours(o: &Orig, line: &str) -> bool {
    trim(line) == trim(&o.written)
}
/// Each file once, in the order they come.
fn files_of<'a>(all: impl Iterator<Item = &'a str>) -> Vec<&'a str> {
    let mut v: Vec<&str> = Vec::new();
    for f in all {
        if !v.iter().any(|x| ieq(x, f)) {
            v.push(f);
        }
    }
    v
}

/// Undoes the recorded changes in every file. The files it touched.
pub(crate) fn revert(g: &Game, rec: &[Orig]) -> Result<Vec<String>, String> {
    let mut touched = Vec::new();
    for f in files_of(rec.iter().map(|o| o.file.as_str())) {
        // Ishimura Patch's settings can still be there after the patch itself is gone.
        let path = if ieq(f, "Ishimura") { beside(g, "ishimurapatch.ini") } else { other_file_path(g, f) };
        if path.is_empty() {
            continue;
        }
        let mut t = TextFile::load(&path)?;
        if !t.existed {
            continue;
        }
        let (mut created, mut changed) = (false, false);
        // Newest change first, so a key changed twice ends up with its first original line.
        for o in rec.iter().rev().filter(|o| ieq(&o.file, f)) {
            // Only where the line is still Surreal's: anything else is the game's own by now.
            let at = t.find(f, &o.section, &o.key).filter(|&i| still_ours(o, &t.lines[i]));
            match (o.kind, at) {
                (Kind::Created, _) => created = true,
                (Kind::Section, _) => changed |= t.drop_section(&o.section),
                (Kind::Added, Some(i)) => {
                    t.lines.remove(i);
                    changed = true;
                }
                (Kind::Line, Some(i)) => {
                    let end = if t.lines[i].ends_with('\r') { "\r" } else { "" };
                    t.lines[i] = o.line.clone() + end;
                    changed = true;
                }
                (_, None) => {}
            }
        }
        let gone = created && t.lines.iter().all(|l| blank(l));
        if !gone && !changed {
            continue;
        }
        if !(if gone { delete_file(&path) } else { t.save() }) {
            return Err(write_failed(g, &path));
        }
        touched.push(path);
    }
    Ok(touched)
}
/// Writes the entries (Boot, UserCfg, Ishimura) and records what each line was before. The files it wrote.
pub(crate) fn write_entries(g: &Game, es: &[&Entry], record: &str) -> Result<Vec<String>, String> {
    let (mut rec, mut files) = (Vec::new(), Vec::new());
    for f in files_of(es.iter().map(|e| e.file.as_str())) {
        let path = other_file_path(g, f);
        if path.is_empty() {
            continue;
        }
        let mut t = TextFile::load(&path)?;
        let mut note = |section: &str, key: &str, kind, line: &str, written: &str| {
            rec.push(Orig {
                file: f.into(),
                section: section.into(),
                key: key.into(),
                kind,
                line: line.into(),
                written: written.into(),
            });
        };
        if !t.existed {
            note("", "", Kind::Created, "", "");
        }
        for e in es.iter().filter(|e| ieq(&e.file, f)) {
            let section = &if ieq(f, "Ishimura") { t.own(&e.section) } else { String::new() };
            let (key, value) = (&t.own(&e.key), t.own(&e.value));
            let text = format!("{key}{}{value}", if ieq(f, "UserCfg") { " " } else { "=" });
            if let Some(i) = t.find(f, section, key) {
                let (old, end) = t.lines[i].strip_suffix('\r').map_or((t.lines[i].as_str(), ""), |l| (l, "\r"));
                note(section, key, Kind::Line, old, &text);
                t.lines[i] = text + end;
            } else {
                if t.insert(section, &text) {
                    note(section, "", Kind::Section, "", "");
                }
                note(section, key, Kind::Added, "", &text);
            }
        }
        files.push(t);
    }
    // The record goes first: whatever happens while the files are written, it can be undone.
    if !save_orig(record, &rec) {
        return Err(NO_RECORD.into());
    }
    for t in &files {
        if !t.save() {
            if revert(g, &rec).is_ok() {
                save_orig(record, &[]);
            }
            return Err(write_failed(g, &t.path));
        }
    }
    Ok(files.into_iter().map(|t| t.path).collect())
}
/// Takes Surreal's earlier lines out and writes the new ones. `backup` runs in between, when the files are the game's
/// own, so restoring a backup never leaves lines without a record. After an error the files and the record are as before.
fn replace_entries(
    g: &Game,
    es: &[&Entry],
    backup: &dyn Fn() -> Result<String, String>,
) -> Result<Vec<String>, String> {
    let record = orig_path(g);
    let mut before = Vec::new();
    for p in [record.clone(), beside(g, "ishimurapatch.ini")]
        .into_iter()
        .chain(["Boot", "UserCfg"].map(|f| other_file_path(g, f)))
        .filter(|p| !p.is_empty())
    {
        let raw = apply::read_existing(&p)?;
        before.push(apply::Change::new(p, raw));
    }
    let replace = || {
        let mut touched = revert(g, &load_orig(&record)?)?;
        if !save_orig(&record, &[]) {
            return Err(NO_RECORD.to_string());
        }
        backup()?;
        touched.extend(write_entries(g, es, &record)?);
        Ok(touched)
    };
    let touched = replace().map_err(|e| match apply::commit(&before) {
        Ok(()) => e,
        Err(more) => format!("{e}\n\n{more}"),
    })?;
    Ok(files_of(touched.iter().map(String::as_str)).into_iter().map(Into::into).collect())
}

pub fn apply_other(g: &Game, s: &Selection, c: &Caps) -> Result<Applied, String> {
    if game_running(g) {
        return Err("Close the game first. Settings take effect at the next start.".into());
    }
    if let Some(why) = apply::normal_version_here(g) {
        return Err(why);
    }
    if other_proof_on(g) {
        other_proof_test(g, false)?;
    }
    let (es, problems) = catalog::build_entries(g, s, c);
    let mine: Vec<&Entry> = es.iter().filter(|e| !other_file_path(g, &e.file).is_empty()).collect();
    let files = replace_entries(g, &mine, &|| apply::make_backup(g))?;
    let (count, args) = count_settings(&es);
    let mut ini = Ini::load(&game_file(g, ".ini"));
    ini.set("Applied", "Signature", Some("1")); // Only whether it's there counts.
    ini.set("Applied", "When", Some(&now_ft().to_string()));
    ini.save();
    let summary = match (count, args) {
        (0, 0) => "The game's own settings are back".to_string(),
        (0, n) => format!("{} set", crate::state::counted(n, "start-up option")),
        (n, _) => format!("{} written", crate::state::counted(n, "setting")),
    };
    let note =
        if problems.is_empty() { String::new() } else { format!("Some of your own lines were skipped:\n{problems}") };
    log_line(&format!("Apply {}: {summary}", g.name));
    Ok(Applied { summary, note, count, args, files })
}
/// Settings, not lines (graphics jobs is two lines), and the start-up options, as nothing is written for those.
fn count_settings(es: &[Entry]) -> (usize, usize) {
    let (mut count, mut args, mut seen) = (0, 0, BTreeSet::new());
    for e in es {
        if e.tweak == "custom" || seen.insert(&e.tweak) {
            *(if ieq(&e.file, "Args") { &mut args } else { &mut count }) += 1;
        }
    }
    (count, args)
}
pub fn restore_other(g: &Game) -> Result<Applied, String> {
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    if other_proof_on(g) {
        other_proof_test(g, false)?;
    }
    // Without a backup it still goes on: only recorded lines change, and each gets its original back.
    let mut note = String::new();
    if let Err(e) = apply::make_backup(g) {
        log_line(&format!("Restore {}: no backup: {e}", g.name));
        note = "The backup before it couldn't be made.".into();
    }
    let record = orig_path(g);
    let files = revert(g, &load_orig(&record)?)?;
    save_orig(&record, &[]);
    ini_write(&game_file(g, ".ini"), "Applied", "Signature", None);
    log_line(&format!("Restore {}", g.name));
    Ok(Applied { summary: "The game's own settings are back".into(), note, files, ..Applied::default() })
}
pub fn other_has_changes(g: &Game) -> bool {
    has_record(&orig_path(g)) || other_proof_on(g)
}
/// The files still hold what Surreal wrote (a game update can replace boot.config or user.cfg).
pub fn other_intact(g: &Game) -> bool {
    let (Ok(mut rec), Ok(proof)) = (load_orig(&orig_path(g)), load_orig(&proof_path(g))) else { return true };
    rec.extend(proof);
    rec.retain(|o| matches!(o.kind, Kind::Added | Kind::Line));
    files_of(rec.iter().map(|o| o.file.as_str())).into_iter().all(|f| {
        let path = other_file_path(g, f);
        if path.is_empty() {
            return true;
        }
        let Ok(t) = TextFile::load(&path) else { return false };
        let mine: Vec<&Orig> = rec.iter().filter(|o| ieq(&o.file, f)).collect();
        mine.iter().enumerate().all(|(i, o)| {
            // A key written twice (the proof test after Apply): the later one counts.
            mine[i + 1..].iter().any(|x| ieq(&x.key, &o.key) && ieq(&x.section, &o.section))
                || t.find(f, &o.section, &o.key).is_some_and(|i| still_ours(o, &t.lines[i]))
        })
    })
}

// ---- proof test (Frostbite: the engine's own frame-rate counter) ----

pub fn other_proof_on(g: &Game) -> bool {
    g.engine == Engine::Frostbite && has_record(&proof_path(g))
}
pub fn other_proof_test(g: &Game, on: bool) -> Result<(), String> {
    if g.engine != Engine::Frostbite {
        return Err("The proof test is for Unreal and Frostbite games.".into());
    }
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    if on && let Some(why) = apply::normal_version_here(g) {
        return Err(why);
    }
    proof_off(g)?;
    if on {
        apply::make_backup(g)?;
        proof_write(g)?;
    }
    Ok(())
}
fn proof_off(g: &Game) -> Result<(), String> {
    revert(g, &load_orig(&proof_path(g))?)?;
    save_orig(&proof_path(g), &[]);
    Ok(())
}
fn proof_write(g: &Game) -> Result<(), String> {
    let e = Entry { file: "UserCfg".into(), key: "PerfOverlay.DrawFps".into(), value: "1".into(), ..Entry::default() };
    write_entries(g, &[&e], &proof_path(g)).map(|_| ())
}

// ---- Unity's Player.log ----

pub fn unity_log(g: &Game) -> UnityLog {
    static LAST: Mutex<Option<(String, u64, UnityLog)>> = Mutex::new(None);
    if g.engine != Engine::Unity || g.data_dir.is_empty() {
        return UnityLog::default();
    }
    let info = String::from_utf8_lossy(&read_part(&join(&g.data_dir, "app.info"), 4096, false)).into_owned();
    // Unity 2019 and later: LocalLow\<company>\<product>\Player.log. Older: output_log.txt there or in <Game>_Data.
    let mut places = vec![join(&g.data_dir, "output_log.txt")];
    let mut names = info.lines().map(trim);
    if let (Some(company), Some(product)) = (names.next(), names.next().filter(|p| !p.is_empty()))
        && let Some(low) = sys::known_folder(&FOLDERID_LocalAppDataLow)
    {
        let dir = join(&join(&low.to_string_lossy(), company), product);
        places.extend(["output_log.txt", "Player.log"].map(|f| join(&dir, f)));
    }
    let newest = places.into_iter().filter(|p| is_file(p)).map(|p| (file_time(&p), p)).max_by_key(|x| x.0);
    let Some((when, path)) = newest else { return UnityLog::default() };
    // Read again only when the log changed.
    let mut last = lock(&LAST);
    match &*last {
        Some((p, t, u)) if *p == path && *t == when => u.clone(),
        _ => {
            // The lines Surreal needs are near the top.
            let u = parse_unity_log(&read_part(&path, 256 << 10, false), when);
            *last = Some((path, when, u.clone()));
            u
        }
    }
}
pub(crate) fn parse_unity_log(raw: &[u8], when: u64) -> UnityLog {
    const VERSION: &str = "Initialize engine version:";
    let mut u = UnityLog::default();
    for l in String::from_utf8_lossy(raw).lines().map(trim) {
        if u.version.is_empty() && starts_with_i(l, VERSION) {
            u.version = l.get(VERSION.len()..).and_then(|v| v.split_whitespace().next()).unwrap_or("").into();
        } else if u.jobs.is_empty() && starts_with_i(l, "GfxDevice: creating device client") {
            u.jobs = if contains_i(l, "jobified=1") || contains_i(l, "Jobs") { "on" } else { "off" }.into();
        } else if u.api.is_empty() && starts_with_i(l, "Version:") {
            let apis = [
                ("Direct3D 12", "DirectX 12"),
                ("Direct3D 11", "DirectX 11"),
                ("Vulkan", "Vulkan"),
                ("OpenGL", "OpenGL"),
            ];
            u.api = apis.iter().find(|a| contains_i(l, a.0)).map_or("", |a| a.1).into();
        } else if u.api.is_empty() && (starts_with_i(l, "[Vulkan init]") || starts_with_i(l, "Vulkan API version")) {
            u.api = "Vulkan".into();
        }
    }
    u.have = !u.version.is_empty() || !u.api.is_empty();
    if !raw.is_empty() {
        u.when = when;
    }
    u
}

pub fn other_report(g: &Game, wanted: &[Entry]) -> Report {
    let applied = Ini::load(&game_file(g, ".ini")).u64("Applied", "When");
    let u = unity_log(g);
    let mut r = Report { ini_intact: applied == 0 || other_intact(g), ..Report::default() };
    // Only a log from after Apply says anything about these settings.
    let fresh = u.have && u.when > applied;
    if fresh {
        r.have = true;
        r.source = "the game's log".into();
        r.when = u.when;
        r.engine = if u.version.is_empty() { String::new() } else { format!("Unity {}", u.version) };
    }
    r.rows = report_rows(g, wanted, fresh.then_some(&u));
    for row in &r.rows {
        *match row.stat {
            VStat::Confirmed => &mut r.confirmed,
            VStat::Overridden => &mut r.overridden,
            _ => &mut r.unchecked,
        } += 1;
    }
    r
}
fn report_rows(g: &Game, wanted: &[Entry], log: Option<&UnityLog>) -> Vec<VRow> {
    let judge = |row: &mut VRow, want: &str, got: &str, note: String| {
        let ok = want == got;
        (row.wanted, row.got) = (want.into(), got.into());
        (row.stat, row.note) = if ok { (VStat::Confirmed, String::new()) } else { (VStat::Overridden, note) };
    };
    let mut rows = Vec::new();
    for e in wanted {
        // Graphics jobs is two lines; one row stands for both.
        if e.tweak == "u_gfxjobs" && ieq(&e.key, "gfx-enable-native-gfx-jobs") {
            continue;
        }
        let note = if ieq(&e.file, "Args") {
            "A launch option: only when the game is started with Play in Surreal"
        } else if g.engine == Engine::Frostbite {
            "Frostbite doesn't report settings back. Run the proof test under Verify to see that the game reads the file."
        } else {
            "Not in the game's log"
        };
        let mut row = VRow {
            name: e.key.clone(),
            wanted: if e.value.is_empty() { "On".into() } else { e.value.clone() },
            tweak: e.tweak.clone(),
            note: note.into(),
            ..VRow::default()
        };
        if let Some(u) = log {
            let api = match e.key.as_str() {
                "-force-d3d11" => "DirectX 11",
                "-force-d3d12" => "DirectX 12",
                "-force-vulkan" => "Vulkan",
                _ => "",
            };
            if e.tweak == "u_api" && !api.is_empty() && !u.api.is_empty() {
                let note = format!(
                    "The game started with {}. It may not include {api}, or it was started without Surreal's Play.",
                    u.api
                );
                judge(&mut row, api, &u.api, note);
            } else if e.tweak == "u_gfxjobs" && ieq(&e.key, "gfx-enable-gfx-jobs") && !u.jobs.is_empty() {
                let note =
                    "The game didn't turn graphics jobs on. Its Unity version or graphics API may not support them.";
                judge(&mut row, "On", if u.jobs == "on" { "On" } else { "Off" }, note.into());
            }
        }
        rows.push(row);
    }
    rows
}

#[cfg(test)]
mod tests {
    use super::*;

    const BOOT: &[u8] = b"gfx-enable-gfx-jobs=0\nwait-for-native-debugger=0\nhdr-display-enabled=0\n";
    const USER: &[u8] = b"RenderDevice.RenderAheadLimit 2\r\nPerfOverlay.DrawFps 0\r\n";
    const PATCH: &[u8] = b"[Fix]\r\nSuballocate=1\r\nToggleKey=F9\r\nRaiseCopyQueue=1\r\n\r\n[FrameRate]\r\nMaxFps=0\r\n\r\n[Advanced]\r\nLogging=2\r\nHitchMs=20\r\n";

    fn dir(name: &str) -> String {
        format!("{}Test\\{name}\\", data_dir())
    }
    fn put(p: &str, data: &[u8]) {
        assert!(write_file(p, data), "{p}");
    }
    fn e(file: &str, section: &str, key: &str, value: &str) -> Entry {
        Entry {
            file: file.into(),
            section: section.into(),
            key: key.into(),
            value: value.into(),
            tweak: "custom".into(),
            ..Entry::default()
        }
    }
    fn apply(g: &Game, es: &[Entry]) -> Result<Vec<String>, String> {
        replace_entries(g, &es.iter().collect::<Vec<_>>(), &|| Ok(String::new()))
    }
    fn undo(g: &Game) {
        revert(g, &load_orig(&orig_path(g)).unwrap()).unwrap();
        assert!(save_orig(&orig_path(g), &[]) && !other_has_changes(g));
    }
    fn unity() -> (Game, String) {
        let d = dir("Valley\\Valley_Data");
        let g = Game { id: "manual:u".into(), engine: Engine::Unity, data_dir: d.clone(), ..Game::new() };
        (g, d + "boot.config")
    }
    fn frostbite() -> (Game, String) {
        let d = dir("Dead Space");
        mkdirs(&d);
        let exe = d.clone() + "Dead Space.exe";
        let g = Game { id: "manual:f".into(), engine: Engine::Frostbite, bin_dir: d.clone(), exe, ..Game::new() };
        (g, d)
    }
    fn jobs() -> Vec<Entry> {
        vec![
            e("Boot", "", "gfx-enable-gfx-jobs", "1"),
            e("Boot", "", "gfx-enable-native-gfx-jobs", "1"),
            e("Boot", "", "job-worker-count", "6"),
            e("Args", "", "-force-d3d12", ""),
        ]
    }

    #[test]
    fn boot_config_comes_back_the_same() {
        let _t = test_data();
        let (g, p) = unity();
        put(&p, BOOT);
        let want = b"gfx-enable-gfx-jobs=1\nwait-for-native-debugger=0\nhdr-display-enabled=0\ngfx-enable-native-gfx-jobs=1\njob-worker-count=6\n";
        for _ in 0..2 {
            assert_eq!(apply(&g, &jobs()).unwrap(), std::slice::from_ref(&p));
            assert_eq!(read_file(&p).unwrap(), want);
            assert!(other_intact(&g) && other_has_changes(&g));
        }
        // A game update changes one of the lines: that one stays, the others go.
        put(&p, read_text(&p).replace("job-worker-count=6", "job-worker-count=3").as_bytes());
        assert!(!other_intact(&g));
        undo(&g);
        assert_eq!(read_file(&p).unwrap(), [BOOT, b"job-worker-count=3\n"].concat());
    }

    #[test]
    fn every_kind_of_file_comes_back_the_same() {
        let _t = test_data();
        let (g, p) = unity();
        let utf16 = encode_text("a=1\r\ngfx-enable-gfx-jobs=\u{e9}\r\n", Enc::Utf16);
        let files: [&[u8]; 12] = [
            b"",
            b"\n",
            b"\r\n\r\n",
            b"  ",
            b"a=1",
            b"a=1\r\nb=2",
            b"a=1\nb=2\n\n\n",
            b"a=1\r\nb=2\ngfx-enable-gfx-jobs=0\nc=3\r\n",
            b"gfx-enable-gfx-jobs=0\nx=0\ngfx-enable-gfx-jobs=0\ny=0",
            b"\xEF\xBB\xBFgfx-enable-gfx-jobs = 0 \r\n",
            b"# gfx-enable-gfx-jobs=5\n;Surreal-off: job-worker-count=2\nnot a pair\n",
            &utf16,
        ];
        for f in files {
            put(&p, f);
            apply(&g, &jobs()).unwrap();
            assert!(other_intact(&g) && read_text(&p).contains("job-worker-count=6"));
            undo(&g);
            assert_eq!(read_file(&p).unwrap(), f, "{f:?}");
        }
        // The last of two equal keys is the one the game uses.
        put(&p, files[8]);
        apply(&g, &jobs()[..1]).unwrap();
        assert_eq!(read_text(&p), "gfx-enable-gfx-jobs=0\nx=0\ngfx-enable-gfx-jobs=1\ny=0");
        undo(&g);
        // Read-only stays read-only, and a file that wasn't there goes again.
        put(&p, BOOT);
        set_readonly(&p, true);
        apply(&g, &jobs()).unwrap();
        assert!(is_readonly(&p));
        undo(&g);
        assert!(is_readonly(&p) && delete_file(&p));
        apply(&g, &jobs()).unwrap();
        assert!(is_file(&p));
        undo(&g);
        assert!(!exists(&p));
    }

    #[test]
    fn frostbite_and_the_proof_test() {
        let _t = test_data();
        let (g, d) = frostbite();
        let p = d + "user.cfg";
        put(&p, USER);
        let es = [
            e("UserCfg", "", "RenderDevice.RenderAheadLimit", "3"),
            e("UserCfg", "", "GameTime.MaxVariableFps", "141"),
        ];
        apply(&g, &es).unwrap();
        let applied = "RenderDevice.RenderAheadLimit 3\r\nPerfOverlay.DrawFps 0\r\nGameTime.MaxVariableFps 141\r\n";
        assert_eq!(read_text(&p), applied);
        proof_write(&g).unwrap();
        assert_eq!(read_text(&p), applied.replace("DrawFps 0", "DrawFps 1"));
        assert!(other_proof_on(&g) && other_intact(&g));
        proof_off(&g).unwrap();
        assert!(!other_proof_on(&g));
        assert_eq!(read_text(&p), applied);
        undo(&g);
        assert_eq!(read_file(&p).unwrap(), USER);
    }

    #[test]
    fn ishimura_patch_settings() {
        let _t = test_data();
        let (g, d) = frostbite();
        let (ini, user) = (d.clone() + "ishimurapatch.ini", d.clone() + "user.cfg");
        put(&ini, PATCH);
        let es = [
            e("Ishimura", "Fix", "Suballocate", "0"),
            e("Ishimura", "FrameRate", "MaxFps", "141"),
            e("Ishimura", "Advanced", "New", "1"),
            e("Ishimura", "Other", "A", "1"),
            e("Ishimura", "Other", "B", "2"),
            e("UserCfg", "", "RenderDevice.RenderAheadLimit", "3"),
        ];
        assert!(other_file_path(&g, "Ishimura").is_empty() && !ishimura_state(&g).installed);
        put(&(d.clone() + "ishimurapatch.asi"), b"MZ");
        apply(&g, &es).unwrap();
        let want =
            String::from_utf8_lossy(PATCH).replace("Suballocate=1", "Suballocate=0").replace("MaxFps=0", "MaxFps=141")
                + "New=1\r\n\r\n[Other]\r\nA=1\r\nB=2\r\n";
        assert_eq!(read_text(&ini), want);
        assert_eq!(read_text(&user), "RenderDevice.RenderAheadLimit 3\r\n");
        // The patch is gone, its settings are still there.
        assert!(delete_file(&(d.clone() + "ishimurapatch.asi")));
        undo(&g);
        assert_eq!(read_file(&ini).unwrap(), PATCH);
        assert!(!exists(&user));
        // A settings file Surreal made goes away whole, unless something was added to it.
        put(&(d.clone() + "ishimurapatch.asi"), b"MZ");
        for extra in ["", "[Mine]\r\nC=3\r\n"] {
            assert!(delete_file(&ini));
            apply(&g, &es).unwrap();
            put(&ini, (read_text(&ini) + extra).as_bytes());
            undo(&g);
            assert_eq!(read_text(&ini), extra);
        }
    }

    #[test]
    fn nothing_changes_when_something_fails() {
        let _t = test_data();
        let (g, p) = unity();
        // There, but not readable as a file.
        mkdirs(&p);
        assert!(apply(&g, &jobs()).unwrap_err().starts_with("Couldn't read ") && is_dir(&p));
        delete_tree(&p);
        put(&p, BOOT);
        // No place for the record.
        mkdirs(&orig_path(&g));
        assert!(apply(&g, &jobs()).is_err());
        delete_tree(&orig_path(&g));
        assert_eq!(read_file(&p).unwrap(), BOOT);
        // The backup failed.
        let es = jobs();
        assert!(replace_entries(&g, &[&es[0]], &|| Err("no".into())).is_err());
        assert_eq!(read_file(&p).unwrap(), BOOT);
        // The game's file can't be written.
        mkdirs(&(p.clone() + ".surreal-tmp"));
        let err = apply(&g, &jobs()).unwrap_err();
        assert!(err.starts_with(&format!("Couldn't write {p}. Is the file open")), "{err}");
        assert_eq!((read_file(&p).unwrap().as_slice(), other_has_changes(&g)), (BOOT, false));
        delete_tree(&(p.clone() + ".surreal-tmp"));
        // The game is gone: no folder is made for it.
        delete_tree(&no_slash(&g.data_dir));
        assert!(apply(&g, &jobs()).is_err() && !exists(&no_slash(&g.data_dir)));
        assert!(write_failed(&Game { store: Store::Xbox, ..g }, "x").contains("Xbox app games"));
    }

    #[test]
    fn records_survive_odd_text_and_damage() {
        let _t = test_data();
        let (g, p) = unity();
        put(&p, b"k\\t\ty=a\tb\\\r\n");
        let es = [e("Boot", "", "k\\t\ty", "1\t2"), e("Boot", "", "new\tkey", "\u{e9}")];
        apply(&g, &es).unwrap();
        assert!(other_intact(&g));
        undo(&g);
        assert_eq!(read_file(&p).unwrap(), b"k\\t\ty=a\tb\\\r\n");
        for s in ["a\\", "\\\\", "\\q", "", "\t\r\n\\t"] {
            assert_eq!(unesc(&esc(s)), s);
        }
        apply(&g, &es).unwrap();
        let raw = read_file(&orig_path(&g)).unwrap();
        let now = read_file(&p).unwrap();
        for cut in 0..raw.len() {
            put(&orig_path(&g), &raw[..cut]);
            put(&p, &now);
            revert(&g, &load_orig(&orig_path(&g)).unwrap()).unwrap();
        }
        // A line that isn't Surreal's own is never taken out.
        put(&orig_path(&g), b"Boot\t\tk\tA\nBoot\t\tk\tA\t\tother\n\xFF\n\t\t\t\t\t\nBoot\t\t\tX\t\t\n");
        put(&p, b"k=1\n");
        assert_eq!(revert(&g, &load_orig(&orig_path(&g)).unwrap()), Ok(vec![]));
    }

    #[test]
    fn detection() {
        let _t = test_data();
        let d = dir("Games");
        put(&(d.clone() + "Valley\\Valley.exe"), &[0; 5000]);
        put(&(d.clone() + "Valley\\UnityCrashHandler64.exe"), &[0; 9000]);
        put(&(d.clone() + "Valley\\GameAssembly.dll"), b"MZ");
        put(&(d.clone() + "Valley\\ValleyServer.exe"), b"MZ");
        put(&(d.clone() + "Valley\\ValleyServer_Data\\globalgamemanagers"), b"1");
        put(
            &(d.clone() + "Valley\\Valley_Data\\globalgamemanagers"),
            &[&[0; 20][..], b"\x16\0\0\0", &[0; 24], b"2022.3.20f1\0", &[0; 200]].concat(),
        );
        let mut g = Game::new();
        assert!(find_engine(&mut g, &(d.clone() + "Valley")));
        assert_eq!((g.engine, g.eng_text.as_str(), g.eng_ver, g.il2cpp), (Engine::Unity, "2022.3.20f1", 202203, true));
        assert_eq!(g.exe, d.clone() + "Valley\\Valley.exe");
        assert_eq!(g.data_dir, d.clone() + "Valley\\Valley_Data\\");

        put(&(d.clone() + "BF\\bin\\bf1.exe"), &[0; 6000]);
        put(&(d.clone() + "BF\\bin\\Setup.exe"), &[0; 9000]);
        put(&(d.clone() + "BF\\bin\\Data\\layout.toc"), b"x");
        let mut g = Game::new();
        assert!(!find_engine(&mut g, &(d.clone() + "BF")));
        put(&(d.clone() + "BF\\bin\\Data\\cas.cat"), b"x");
        assert!(find_engine(&mut g, &(d.clone() + "BF\\")) && g.engine == Engine::Frostbite);
        assert_eq!((g.bin_dir.clone(), file_part(&g.exe)), (d.clone() + "BF\\bin\\", "bf1.exe"));

        put(&(d.clone() + "RE\\re4.exe"), b"MZ");
        put(&(d.clone() + "RE\\re_chunk_000.pak"), b"x");
        let mut g = Game::new();
        assert!(find_engine(&mut g, &(d.clone() + "RE")) && g.engine == Engine::Re);
        assert!(!find_engine(&mut g, &(d + "None")) && !find_engine(&mut g, ""));
    }

    #[test]
    fn unity_versions() {
        for (s, want) in [
            ("\0\x162018.4.36f1\0", Some("2018.4.36f1")),
            ("x5.6.7p4", Some("5.6.7p4")),
            ("6000.0.23f1 ", Some("6000.0.23f1")),
            ("1.2.3f1 2021.1.0b12", Some("2021.1.0b12")),
            ("2022.3.20", None),
            ("2022.3.20f", None),
            ("9.2022.3.20f1", None),
            ("12022.3.20f1", None),
            ("2022.", None),
            ("", None),
        ] {
            assert_eq!(find_unity_version(s.as_bytes()).as_deref(), want, "{s}");
        }
    }

    #[test]
    fn unity_logs_and_reports() {
        let _t = test_data();
        let new = b"Mono path[0] = 'x'\nInitialize engine version: 2022.3.20f1 (61c2feb0970d)\nGfxDevice: creating device client; threaded=1; jobified=1\nDirect3D:\n    Version:  Direct3D 12 [level 12.1]\n    Renderer: NVIDIA\n";
        let old = b"Initialize engine version: 2018.4.36f1 (6cd387d23174)\r\nGfxDevice: creating device client; threaded=1\r\nDirect3D:\r\n    Version:  Direct3D 11.0 [level 11.1]\r\n";
        let text = |u: &UnityLog| format!("{}|{}|{}|{}", u.have, u.version, u.api, u.jobs);
        let u = parse_unity_log(new, 5);
        assert_eq!((text(&u).as_str(), u.when), ("true|2022.3.20f1|DirectX 12|on", 5));
        assert_eq!(text(&parse_unity_log(b"Vulkan API version 1.3\n", 1)), "true||Vulkan|");
        assert_eq!(text(&parse_unity_log(b"Initialize engine version:", 1)), "false|||");
        for cut in 0..new.len() {
            _ = parse_unity_log(&[&new[..cut], b"\xFF\xC3"].concat(), 1);
        }

        let (g, p) = unity();
        assert!(!unity_log(&g).have);
        put(&(g.data_dir.clone() + "output_log.txt"), old);
        assert_eq!(text(&unity_log(&g)), "true|2018.4.36f1|DirectX 11|off");

        put(&p, BOOT);
        let mut es = jobs();
        (es[0].tweak, es[1].tweak, es[3].tweak) = ("u_gfxjobs".into(), "u_gfxjobs".into(), "u_api".into());
        assert_eq!(count_settings(&es), (2, 1));
        let r = other_report(&g, &es);
        assert_eq!((r.have, r.confirmed, r.overridden, r.unchecked, r.ini_intact), (true, 0, 2, 1, true));
        assert_eq!((r.engine.as_str(), r.rows.len()), ("Unity 2018.4.36f1", 3));
        assert_eq!((r.rows[2].wanted.as_str(), r.rows[2].got.as_str()), ("DirectX 12", "DirectX 11"));
        let ok = report_rows(&g, &es, Some(&u));
        assert_eq!(ok.iter().filter(|r| r.stat == VStat::Confirmed && r.note.is_empty()).count(), 2);
        // Applied after the log was written: it says nothing about these settings.
        ini_write(&game_file(&g, ".ini"), "Applied", "When", Some(&(now_ft() + 10_000_000).to_string()));
        let r = other_report(&g, &es);
        assert_eq!((r.have, r.unchecked), (false, 3));
    }

    #[test]
    fn start_options() {
        let es = [e("Boot", "", "a", "1"), e("Args", "", "-window-mode", "borderless"), e("Args", "", "-x", "")];
        let s = Selection { launch_args: "-dx11".into(), ..Selection::default() };
        assert_eq!(launch_args_for(&s, &es), "-window-mode borderless -x -dx11");
        assert_eq!(launch_args_for(&Selection::default(), &[]), "");
    }

    #[test]
    fn ishimura_log_and_loader() {
        let _t = test_data();
        let (g, d) = frostbite();
        assert!(switch_loader(&g, false).is_err());
        put(&(d.clone() + "ishimurapatch.asi"), b"MZ");
        assert!(switch_loader(&g, false).unwrap_err().contains("isn't in the game folder"));
        put(&(d.clone() + "winmm.dll"), b"MZ");
        let log = b"[info] Ishimura Patch loaded\n[HITCH] 34.2 ms\n[info] x\n[HITCH] 25.0 ms\nhitch 61.0 ms\n\xFF";
        put(&(d.clone() + "ishimurapatch.log"), log);
        let s = ishimura_state(&g);
        assert_eq!((s.loader.as_str(), s.hitches, s.ran, s.ini.as_str()), ("winmm.dll", 3, true, ""));
        assert!(ishimura_game(&g) && ishimura_installed_cached(&g));

        let switched = || ini_read(&game_file(&g, ".ini"), "Ishimura", "Switched") == "1";
        switch_loader(&g, false).unwrap();
        assert!(switched() && ishimura_state(&g).loader == "dinput8.dll");
        assert!(switch_loader(&g, false).unwrap_err().contains("leaves it alone"));
        switch_loader(&g, true).unwrap();
        assert!(!switched() && ishimura_state(&g).loader == "winmm.dll");
        // Another mod's dinput8.dll is never replaced.
        put(&(d.clone() + "dinput8.dll"), b"other");
        assert!(switch_loader(&g, false).is_err() && !switched());
        assert_eq!(read_file(&(d + "dinput8.dll")).unwrap(), b"other");
    }

    #[test]
    fn shader_cache_there_and_back() {
        let _t = test_data();
        let d = dir("RE4");
        let g = Game { engine: Engine::Re, bin_dir: d.clone(), ..Game::new() };
        let (backups, cache) = (dir("Backups"), d.clone() + "shader.cache2");
        let saved = join(&backups, "ShaderCache");
        let back = |g: &Game| put_cache_back(g, &saved, |_| false);
        assert!(re_shader_cache(&g).is_empty() && back(&g).unwrap_err().contains("no saved shader cache"));
        for v in [&b"one"[..], b"two"] {
            put(&cache, v);
            assert_eq!(re_shader_cache(&g), cache);
            set_cache_aside(&cache, &backups).unwrap();
            assert!(!exists(&cache));
        }
        put(&cache, b"rebuilt");
        assert_eq!(put_cache_back(&g, &saved, |_| true).unwrap_err(), CLOSE_FIRST);
        back(&g).unwrap();
        assert_eq!(read_file(&cache).unwrap(), b"two");
        assert!(!exists(&saved) && list_files(&d, "*").len() == 1);
        // A damaged note never makes Surreal write somewhere else.
        put(&join(&saved, "evil.dll"), b"x");
        put(&join(&saved, "where.txt"), b"C:\\Windows\\evil.dll");
        assert!(back(&g).is_err() && exists(&join(&saved, "evil.dll")));
        mkdirs(&(d + "reframework"));
        assert!(reframework_installed(&g) && !reframework_installed(&Game::new()));
    }
}
