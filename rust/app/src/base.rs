//! Small helpers every part uses: texts, paths, files, settings files, Windows, the log.
//!
//! Paths are texts, as in the settings files. Comparisons ignore case because Windows does.

use std::fs;
use std::io::Write;
use std::path::Path;
use std::sync::atomic::{AtomicBool, Ordering::Relaxed};
use std::sync::{Mutex, MutexGuard, OnceLock, PoisonError};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use appkit::net::NetError;
use appkit::settings::Store;
use appkit::sys::{self, Wide, from_wide};
use windows::Win32::Foundation::{CloseHandle, FILETIME, HWND, SYSTEMTIME};
use windows::Win32::Globalization::{CP_ACP, MULTI_BYTE_TO_WIDE_CHAR_FLAGS, MultiByteToWideChar};
use windows::Win32::Graphics::Dxgi::{CreateDXGIFactory1, DXGI_ADAPTER_FLAG_SOFTWARE, IDXGIFactory1};
use windows::Win32::Storage::FileSystem::{
    FileTimeToLocalFileTime, GetFileVersionInfoSizeW, GetFileVersionInfoW, VS_FIXEDFILEINFO, VerQueryValueW,
};
use windows::Win32::System::Diagnostics::ToolHelp::{
    CreateToolhelp32Snapshot, PROCESSENTRY32W, Process32FirstW, Process32NextW, TH32CS_SNAPPROCESS,
};
use windows::Win32::System::Registry::{
    HKEY, HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE, KEY_READ, KEY_WOW64_32KEY, REG_EXPAND_SZ, REG_SZ, REG_VALUE_TYPE,
    RegCloseKey, RegEnumKeyExW, RegOpenKeyExW, RegQueryValueExW,
};
use windows::Win32::System::SystemInformation::GetLocalTime;
use windows::Win32::System::Time::FileTimeToSystemTime;
use windows::Win32::UI::Shell::{
    FOLDERID_Documents, FOLDERID_Downloads, FOLDERID_LocalAppData, FOLDERID_ProgramData, ShellExecuteW,
};
use windows::Win32::UI::WindowsAndMessaging::{GetSystemMetrics, SM_CXSCREEN, SM_CYSCREEN, SW_SHOWNORMAL};
use windows::core::{GUID, PCWSTR, PWSTR, w};

pub const VERSION: &str = env!("CARGO_PKG_VERSION");

// ---- names this version leaves in games; none may match one of the normal version ----

/// Start of the lines Surreal writes in a game's settings file.
pub const MARK_BEGIN: &str = "; >>> SurrealRust (managed: Apply replaces everything up to the end marker)";
pub const MARK_END: &str = "; <<< SurrealRust";
pub const PROOF_BEGIN: &str =
    "; >>> SurrealRust proof test (remove this block or turn the proof test off in Surreal (Rust preview))";
pub const PROOF_END: &str = "; <<< SurrealRust proof test";
/// In front of a user's line that conflicts with one of Surreal's.
pub const LINE_OFF: &str = ";SurrealRust-off: ";
/// In front of a user's line that "Game's own" switched off.
pub const MINE_OFF: &str = ";SurrealRust-mine-off: ";
/// Folder of the in-game check's mod.
pub const MOD: &str = "SurrealRustLive";
/// The same names of the normal version, only to recognize them.
pub const NORMAL_MARKS: [&str; 5] =
    ["; >>> Surreal (", "; <<< Surreal", "; >>> Surreal proof", ";Surreal-off: ", ";Surreal-mine-off: "];
pub const NORMAL_MOD: &str = "SurrealLive";

pub fn lock<T>(m: &Mutex<T>) -> MutexGuard<'_, T> {
    m.lock().unwrap_or_else(PoisonError::into_inner)
}

// ---- texts ----

pub fn ieq(a: &str, b: &str) -> bool {
    a.len() == b.len() && a.eq_ignore_ascii_case(b) || lower(a) == lower(b)
}
/// Lower case letter by letter, so positions stay the same.
pub fn lower(s: &str) -> String {
    s.chars()
        .map(|c| {
            let mut l = c.to_lowercase();
            match (l.next(), l.next()) {
                (Some(x), None) if x.len_utf8() == c.len_utf8() => x,
                _ => c,
            }
        })
        .collect()
}
pub fn starts_with_i(s: &str, p: &str) -> bool {
    s.get(..p.len()).is_some_and(|x| ieq(x, p))
}
pub fn ends_with_i(s: &str, p: &str) -> bool {
    s.len() >= p.len() && s.get(s.len() - p.len()..).is_some_and(|x| ieq(x, p))
}
pub fn contains_i(hay: &str, needle: &str) -> bool {
    lower(hay).contains(&lower(needle))
}
/// Spaces, tabs, line ends and a byte order mark.
pub fn trim(s: &str) -> &str {
    s.trim_matches([' ', '\t', '\r', '\n', '\u{feff}'])
}
/// Lines without their ends (\n or \r\n). A text that ends with a line end gives one more, empty line.
pub fn split_lines(s: &str) -> Vec<String> {
    s.split('\n').map(|l| l.strip_suffix('\r').unwrap_or(l).to_string()).collect()
}
/// * and ?, ignoring case.
pub fn wild(pattern: &str, s: &str) -> bool {
    let (p, s): (Vec<char>, Vec<char>) = (lower(pattern).chars().collect(), lower(s).chars().collect());
    let (mut i, mut j, mut star) = (0, 0, None);
    while j < s.len() {
        if p.get(i) == Some(&'*') {
            star = Some((i, j));
            i += 1;
        } else if p.get(i).is_some_and(|&c| c == '?' || c == s[j]) {
            i += 1;
            j += 1;
        } else if let Some((si, sj)) = star {
            star = Some((si, sj + 1));
            i = si + 1;
            j = sj + 1;
        } else {
            return false;
        }
    }
    p[i..].iter().all(|&c| c == '*')
}
/// A setting's value as a number; true and false count as 1 and 0.
pub fn to_num(s: &str) -> Option<f64> {
    let t = trim(s);
    if ieq(t, "true") {
        return Some(1.0);
    }
    if ieq(t, "false") {
        return Some(0.0);
    }
    t.parse().ok().filter(|v: &f64| v.is_finite())
}
/// The number at the start of a text, 0 if there is none (like C's atoi).
pub fn atoi(s: &str) -> i32 {
    let t = s.trim_start();
    let end = t.char_indices().find(|&(i, c)| !(c.is_ascii_digit() || i == 0 && (c == '-' || c == '+')));
    t[..end.map_or(t.len(), |e| e.0)].parse().unwrap_or(0)
}

// ---- paths ----

pub fn with_slash(p: &str) -> String {
    if p.is_empty() || p.ends_with(['\\', '/']) { p.into() } else { format!("{p}\\") }
}
/// Without the slash at the end, except for a drive (C:\).
pub fn no_slash(p: &str) -> String {
    let mut p = p;
    while p.len() > 3 && p.ends_with(['\\', '/']) {
        p = &p[..p.len() - 1];
    }
    p.into()
}
/// Without a slash at the end; empty for a name alone.
pub fn parent_of(p: &str) -> String {
    let q = no_slash(p);
    q.rfind(['\\', '/']).map_or(String::new(), |i| q[..i].into())
}
pub fn file_part(p: &str) -> &str {
    p.rfind(['\\', '/']).map_or(p, |i| &p[i + 1..])
}
pub fn full_path(p: &str) -> String {
    std::path::absolute(p).map_or_else(|_| p.into(), |x| x.to_string_lossy().into_owned())
}
pub fn join(a: &str, b: &str) -> String {
    with_slash(a) + b
}

// ---- files ----

pub fn exists(p: &str) -> bool {
    !p.is_empty() && fs::symlink_metadata(p).is_ok()
}
pub fn is_dir(p: &str) -> bool {
    !p.is_empty() && Path::new(p).is_dir()
}
pub fn is_file(p: &str) -> bool {
    !p.is_empty() && Path::new(p).is_file()
}
pub fn mkdirs(dir: &str) -> bool {
    dir.is_empty() || fs::create_dir_all(dir).is_ok()
}
/// None when it isn't there, can't be read, or is larger than 1 GB.
pub fn read_file(p: &str) -> Option<Vec<u8>> {
    if p.is_empty() || fs::metadata(p).ok()?.len() > 1 << 30 {
        return None;
    }
    fs::read(p).ok()
}
/// None: it isn't there. An error when it is there but can't be read, also after a short wait: programs that sync or
/// scan files hold them for a moment.
pub fn read_or_missing(p: &str) -> Result<Option<Vec<u8>>, ()> {
    for wait in [0, 20, 80, 200] {
        std::thread::sleep(std::time::Duration::from_millis(wait));
        match (read_file(p), fs::symlink_metadata(p)) {
            (Some(b), _) => return Ok(Some(b)),
            (None, Err(e)) if matches!(e.kind(), std::io::ErrorKind::NotFound | std::io::ErrorKind::NotADirectory) => {
                return Ok(None);
            }
            _ if is_dir(p) => return Err(()),
            _ => {}
        }
    }
    Err(())
}
/// Writes a new file next to it, then swaps: the old one stays whole if anything fails. Takes a read-only mark off.
pub fn write_file(p: &str, data: &[u8]) -> bool {
    mkdirs(&parent_of(p));
    let tmp = format!("{p}.surreal-tmp");
    let write = || -> std::io::Result<()> {
        let mut f = fs::File::create(&tmp)?;
        f.write_all(data)?;
        f.sync_all()?;
        drop(f);
        set_readonly(p, false);
        fs::rename(&tmp, p)
    };
    let ok = write().is_ok();
    if !ok && is_file(&tmp) {
        _ = fs::remove_file(&tmp);
    }
    ok
}
pub fn copy_file(src: &str, dst: &str) -> bool {
    mkdirs(&parent_of(dst));
    set_readonly(dst, false);
    fs::copy(src, dst).is_ok()
}
/// Moves within a drive or to another one. Never replaces an existing file.
pub fn move_file(src: &str, dst: &str) -> bool {
    if exists(dst) {
        return false;
    }
    fs::rename(src, dst).is_ok()
        || copy_file(src, dst)
            && (delete_file(src) || {
                _ = delete_file(dst);
                false
            })
}
/// Also read-only ones. True when it is gone.
pub fn delete_file(p: &str) -> bool {
    if !exists(p) {
        return true;
    }
    set_readonly(p, false);
    // A file that another program holds open can stay until that program closes it.
    fs::remove_file(p).is_ok() && !exists(p)
}
/// Never follows links. True when it is gone.
pub fn delete_tree(dir: &str) -> bool {
    let Ok(m) = fs::symlink_metadata(dir) else { return true };
    if !m.is_dir() {
        // A link to a folder is removed, not what it points to.
        return delete_file(dir) || fs::remove_dir(dir).is_ok();
    }
    let mut ok = true;
    for e in fs::read_dir(dir).into_iter().flatten().flatten() {
        ok &= delete_tree(&e.path().to_string_lossy());
    }
    fs::remove_dir(dir).is_ok() && ok
}
pub fn file_size(p: &str) -> u64 {
    fs::metadata(p).map_or(0, |m| m.len())
}
/// Last write as Windows counts (100 ns since 1601), 0 if it isn't there.
pub fn file_time(p: &str) -> u64 {
    use std::os::windows::fs::MetadataExt;
    fs::metadata(p).map_or(0, |m| m.last_write_time())
}
pub fn is_readonly(p: &str) -> bool {
    fs::metadata(p).is_ok_and(|m| m.permissions().readonly())
}
/// False when it isn't there or Windows refused.
pub fn set_readonly(p: &str, ro: bool) -> bool {
    let Ok(m) = fs::metadata(p) else { return false };
    let mut now = m.permissions();
    if now.readonly() == ro {
        return true;
    }
    now.set_readonly(ro);
    fs::set_permissions(p, now).is_ok()
}
/// Names in a folder that fit the pattern, sorted. "*.ini" and the like.
pub fn list_files(dir: &str, pattern: &str) -> Vec<String> {
    list(dir, pattern, false)
}
pub fn list_dirs(dir: &str, pattern: &str) -> Vec<String> {
    list(dir, pattern, true)
}
fn list(dir: &str, pattern: &str, dirs: bool) -> Vec<String> {
    let mut v: Vec<String> = fs::read_dir(dir)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| {
            // Links to folders count as folders (Windows says so in the listing itself, no extra look at the disk).
            use std::os::windows::fs::MetadataExt;
            e.metadata().is_ok_and(|m| (m.file_attributes() & 0x10 != 0) == dirs)
        })
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .filter(|n| pattern == "*" || wild(pattern, n))
        .collect();
    v.sort_by_cached_key(|n| lower(n));
    v
}

// ---- time ----

const TO_1601: u64 = 11_644_473_600;
pub fn now_ft() -> u64 {
    let d = SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or(Duration::ZERO);
    d.as_nanos() as u64 / 100 + TO_1601 * 10_000_000
}
pub fn local_time() -> SYSTEMTIME {
    // SAFETY: takes nothing, returns a value.
    unsafe { GetLocalTime() }
}
/// 2026-11-21 22:14:09
pub fn now_stamp() -> String {
    let t = local_time();
    format!("{:04}-{:02}-{:02} {:02}:{:02}:{:02}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond)
}
/// "21 Nov 22:14" in local time.
pub fn time_text(ft: u64) -> String {
    if ft == 0 {
        return "never".into();
    }
    let f = FILETIME { dwLowDateTime: ft as u32, dwHighDateTime: (ft >> 32) as u32 };
    let (mut l, mut t) = (FILETIME::default(), SYSTEMTIME::default());
    // SAFETY: three values on the stack.
    let ok = unsafe { FileTimeToLocalFileTime(&f, &mut l).is_ok() && FileTimeToSystemTime(&l, &mut t).is_ok() };
    const M: [&str; 12] = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
    match M.get(t.wMonth.wrapping_sub(1) as usize) {
        Some(m) if ok => format!("{m} {}, {:02}:{:02}", t.wDay, t.wHour, t.wMinute),
        _ => "never".into(),
    }
}

// ---- texts in files, with their encoding kept for writing back ----

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Enc {
    #[default]
    Utf8,
    Utf8Bom,
    Utf16,
    /// Old files in the PC's own code page. Written back as UTF-8, as the C++ version does.
    Ansi,
}
pub fn decode_text(raw: &[u8]) -> (String, Enc) {
    if let Some(b) = raw.strip_prefix(&[0xFF, 0xFE]) {
        let w: Vec<u16> = b.as_chunks::<2>().0.iter().map(|c| u16::from_le_bytes([c[0], c[1]])).collect();
        return (String::from_utf16_lossy(&w), Enc::Utf16);
    }
    if let Some(b) = raw.strip_prefix(&[0xEF, 0xBB, 0xBF]) {
        return (String::from_utf8_lossy(b).into_owned(), Enc::Utf8Bom);
    }
    match std::str::from_utf8(raw) {
        Ok(s) => (s.into(), Enc::Utf8),
        Err(_) => (ansi(raw), Enc::Ansi),
    }
}
fn ansi(raw: &[u8]) -> String {
    let none = MULTI_BYTE_TO_WIDE_CHAR_FLAGS(0);
    // SAFETY: the first call asks for the length, the second fills a buffer of that length.
    unsafe {
        let n = MultiByteToWideChar(CP_ACP, none, raw, None);
        let mut w = vec![0u16; n.max(0) as usize];
        let n = MultiByteToWideChar(CP_ACP, none, raw, Some(&mut w));
        String::from_utf16_lossy(&w[..(n.max(0) as usize).min(w.len())])
    }
}
pub fn encode_text(text: &str, enc: Enc) -> Vec<u8> {
    match enc {
        Enc::Utf16 => {
            let mut v = vec![0xFF, 0xFE];
            v.extend(text.encode_utf16().flat_map(u16::to_le_bytes));
            v
        }
        Enc::Utf8Bom => [&[0xEF, 0xBB, 0xBF], text.as_bytes()].concat(),
        Enc::Utf8 | Enc::Ansi => text.into(),
    }
}
/// The text of a file, empty when it isn't there.
pub fn read_text(p: &str) -> String {
    read_file(p).map_or(String::new(), |b| decode_text(&b).0)
}

// ---- Surreal's own folder ----

static DATA: OnceLock<String> = OnceLock::new();
/// `<app>\Data\`: the only place Surreal keeps its own files. Set once at the start; tests give each run its own.
pub fn data_dir() -> &'static str {
    DATA.get_or_init(|| with_slash(&join(&app_dir(), "Data")))
}
pub fn set_data_dir(dir: &str) {
    _ = DATA.set(with_slash(dir));
}
/// Folder of the exe, with a slash.
pub fn app_dir() -> String {
    with_slash(&parent_of(&sys::exe_path().to_string_lossy()))
}
pub fn app_ini() -> String {
    data_dir().to_string() + "Surreal.ini"
}
/// The game's id as a file name.
pub fn safe_id(id: &str) -> String {
    id.chars().map(|c| if c.is_alphanumeric() || c == '-' || c == '_' { c } else { '_' }).collect()
}
/// A file or folder Surreal named after a game's id. Another program can keep its own next to them.
pub fn game_named(name: &str) -> bool {
    ["steam_", "epic_", "gog_", "xbox_", "ea_", "manual_"].iter().any(|p| starts_with_i(name, p))
}
/// Data\Games\<id><ext>, such as ".ini".
pub fn game_file(g: &crate::types::Game, ext: &str) -> String {
    format!("{}Games\\{}{ext}", data_dir(), safe_id(&g.id))
}

/// Set when Surreal.ini or a file in Data\Games changed; the window then brings the settings copy up to date.
pub static CHANGED: AtomicBool = AtomicBool::new(false);
pub fn settings_changed() {
    CHANGED.store(true, Relaxed);
}

pub fn log_line(line: &str) {
    static ONE: Mutex<()> = Mutex::new(());
    let _one = lock(&ONE);
    let p = data_dir().to_string() + "Logs\\surreal.log";
    if !is_dir(data_dir()) || !mkdirs(&parent_of(&p)) {
        return;
    }
    if file_size(&p) > 2 << 20 {
        let old = p.clone() + ".old";
        if delete_file(&old) {
            _ = fs::rename(&p, old);
        }
    }
    if let Ok(mut f) = fs::OpenOptions::new().create(true).append(true).open(&p) {
        _ = write!(f, "{}  {line}\r\n", now_stamp());
    }
}

// ---- settings files ([Section] and Key=Value) ----

/// A settings file in memory. Change as much as needed, then [`Ini::save`] writes once. Other lines stay as they are.
#[derive(Clone, Debug, Default)]
pub struct Ini {
    path: String,
    lines: Vec<String>,
    enc: Enc,
    changed: bool,
    /// It is there but can't be read: never saved, so nothing in it is lost.
    unreadable: bool,
}

fn header(line: &str) -> Option<&str> {
    let l = trim(line).strip_prefix('[')?;
    l.split_once(']').map(|x| trim(x.0))
}
/// Quotes around a value are taken off, as Windows does.
fn unquoted(v: &str) -> &str {
    ['"', '\''].into_iter().find_map(|q| v.strip_prefix(q)?.strip_suffix(q)).unwrap_or(v)
}
fn pair(line: &str) -> Option<(&str, &str)> {
    let l = trim(line);
    if l.starts_with([';', '[']) {
        return None;
    }
    let (k, v) = l.split_once('=')?;
    Some((trim(k), trim(v)))
}

impl Ini {
    /// An empty one when the file isn't there.
    pub fn load(path: &str) -> Ini {
        let raw = if path.is_empty() { Ok(None) } else { read_or_missing(path) };
        let unreadable = raw.is_err();
        let (text, enc) = raw.ok().flatten().map(|b| decode_text(&b)).unwrap_or_default();
        Ini { path: path.into(), enc, unreadable, ..Ini::parse(&text) }
    }
    /// It is there, but another program holds it or the disk fails.
    pub fn is_unreadable(&self) -> bool {
        self.unreadable
    }
    pub fn parse(text: &str) -> Ini {
        let mut lines = split_lines(text);
        if lines.last().is_some_and(String::is_empty) {
            lines.pop();
        }
        Ini { lines, ..Ini::default() }
    }
    pub fn text(&self) -> String {
        self.lines.iter().map(|l| format!("{l}\r\n")).collect()
    }
    /// Writes the file when something changed. False: it couldn't.
    pub fn save(&mut self) -> bool {
        if !self.changed {
            return true;
        }
        if self.unreadable {
            log_line(&format!("Couldn't read {}, so it stays as it is", self.path));
            return false;
        }
        let ok = write_file(&self.path, &encode_text(&self.text(), self.enc));
        self.changed = !ok;
        ok
    }
    /// Line numbers of a section's content: the first one with that name, as Windows reads it.
    fn section(&self, sec: &str) -> Option<std::ops::Range<usize>> {
        let at = self.lines.iter().position(|l| header(l).is_some_and(|h| ieq(h, sec)))? + 1;
        let n = self.lines[at..].iter().position(|l| header(l).is_some()).unwrap_or(self.lines.len() - at);
        Some(at..at + n)
    }
    pub fn has_section(&self, sec: &str) -> bool {
        self.section(sec).is_some()
    }
    /// None: the key isn't there.
    pub fn find(&self, sec: &str, key: &str) -> Option<&str> {
        let r = self.section(sec)?;
        self.lines[r].iter().filter_map(|l| pair(l)).find(|(k, _)| ieq(k, key)).map(|p| unquoted(p.1))
    }
    /// Empty when it isn't there.
    pub fn get(&self, sec: &str, key: &str) -> &str {
        self.find(sec, key).unwrap_or("")
    }
    pub fn get_or<'a>(&'a self, sec: &str, key: &str, default: &'a str) -> &'a str {
        self.find(sec, key).unwrap_or(default)
    }
    /// "1" is yes; `default` when it isn't there.
    pub fn yes(&self, sec: &str, key: &str, default: bool) -> bool {
        self.find(sec, key).map_or(default, |v| v == "1")
    }
    pub fn int(&self, sec: &str, key: &str) -> i32 {
        atoi(self.get(sec, key))
    }
    pub fn u64(&self, sec: &str, key: &str) -> u64 {
        self.get(sec, key).parse().unwrap_or(0)
    }
    /// Keys in their order, each once.
    pub fn keys(&self, sec: &str) -> Vec<String> {
        self.pairs(sec).into_iter().map(|p| p.0).collect()
    }
    pub fn pairs(&self, sec: &str) -> Vec<(String, String)> {
        let mut out: Vec<(String, String)> = Vec::new();
        for (k, v) in self.section(sec).into_iter().flat_map(|r| self.lines[r].iter()).filter_map(|l| pair(l)) {
            if !k.is_empty() && !out.iter().any(|o| ieq(&o.0, k)) {
                out.push((k.into(), unquoted(v).into()));
            }
        }
        out
    }
    /// None deletes the key. A line end in a value becomes a space.
    pub fn set(&mut self, sec: &str, key: &str, value: Option<&str>) {
        let line = value.map(|v| {
            let v = v.replace(['\r', '\n'], " ");
            // Kept as it is when read back: spaces or quotes at the ends would be lost.
            let q = v != trim(&v)
                || v.len() > 1 && (v.starts_with('"') && v.ends_with('"') || v.starts_with('\'') && v.ends_with('\''));
            if q { format!("{key}=\"{v}\"") } else { format!("{key}={v}") }
        });
        let at = self.section(sec).and_then(|r| {
            self.lines[r.clone()].iter().position(|l| pair(l).is_some_and(|p| ieq(p.0, key))).map(|i| r.start + i)
        });
        match (at, line) {
            (Some(i), Some(l)) if self.lines[i] == l => {}
            (Some(i), Some(l)) => (self.lines[i], self.changed) = (l, true),
            (Some(i), None) => {
                self.lines.remove(i);
                self.changed = true;
            }
            (None, None) => {}
            (None, Some(l)) => {
                let r = self.section(sec).unwrap_or_else(|| {
                    self.lines.push(format!("[{sec}]"));
                    self.lines.len()..self.lines.len()
                });
                // After the last line with text, so blank lines before the next section stay where they are.
                let end = self.lines[r.clone()]
                    .iter()
                    .rposition(|l| !trim(l).is_empty())
                    .map_or(r.start, |i| r.start + i + 1);
                self.lines.insert(end, l);
                self.changed = true;
            }
        }
    }
    pub fn set_yes(&mut self, sec: &str, key: &str, on: bool) {
        self.set(sec, key, Some(if on { "1" } else { "0" }));
    }
    /// The section holds exactly these pairs afterwards.
    pub fn set_section(&mut self, sec: &str, pairs: &[(String, String)]) {
        for k in self.keys(sec) {
            if !pairs.iter().any(|p| ieq(&p.0, &k)) {
                self.set(sec, &k, None);
            }
        }
        for (k, v) in pairs {
            self.set(sec, k, Some(v));
        }
    }
}

/// One value from a settings file, empty when it isn't there. For several, load an [`Ini`].
pub fn ini_read(file: &str, sec: &str, key: &str) -> String {
    Ini::load(file).get(sec, key).into()
}
pub fn ini_write(file: &str, sec: &str, key: &str, value: Option<&str>) -> bool {
    let mut i = Ini::load(file);
    i.set(sec, key, value);
    i.save()
}

/// Surreal.ini goes through the shared careful writer once the window has it; without one (tests) it is a plain file.
pub static STORE: Mutex<Option<Store>> = Mutex::new(None);
pub fn app_get(sec: &str, key: &str) -> String {
    ini_read(&app_ini(), sec, key)
}
pub fn app_set(sec: &str, key: &str, value: Option<&str>) -> bool {
    app_edit(|i| i.set(sec, key, value))
}
/// Several changes, one write.
pub fn app_edit(f: impl FnOnce(&mut Ini)) -> bool {
    let mut store = lock(&STORE);
    let mut i = Ini::load(&app_ini());
    f(&mut i);
    if !i.changed {
        return true;
    }
    if i.unreadable {
        return false;
    }
    let ok = match store.as_mut() {
        Some(s) => {
            if !i.has_section("App") {
                i.set("App", "Theme", Some("dark"));
            }
            s.save(&i.text()).is_ok()
        }
        None => i.save(),
    };
    settings_changed();
    ok
}

// ---- Windows ----

pub fn env(name: &str) -> String {
    std::env::var(name).unwrap_or_default()
}
fn known(id: &GUID) -> String {
    sys::known_folder(id).map_or(String::new(), |p| p.to_string_lossy().into_owned())
}
pub fn local_appdata() -> String {
    known(&FOLDERID_LocalAppData)
}
pub fn documents_dir() -> String {
    known(&FOLDERID_Documents)
}
pub fn downloads_dir() -> String {
    known(&FOLDERID_Downloads)
}
pub fn program_data() -> String {
    let p = known(&FOLDERID_ProgramData);
    if p.is_empty() { "C:\\ProgramData".into() } else { p }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Root {
    User,
    Machine,
}
struct Key(HKEY);
impl Key {
    /// `wow32`: where 32-bit programs keep their values.
    fn open(root: Root, key: &str, wow32: bool) -> Option<Key> {
        let r = if root == Root::User { HKEY_CURRENT_USER } else { HKEY_LOCAL_MACHINE };
        let access = if wow32 { KEY_READ | KEY_WOW64_32KEY } else { KEY_READ };
        let mut h = HKEY::default();
        // SAFETY: the text outlives the call; the key closes in drop.
        unsafe { RegOpenKeyExW(r, Wide::new(key).p(), None, access, &mut h) }.is_ok().then_some(Key(h))
    }
}
impl Drop for Key {
    fn drop(&mut self) {
        // SAFETY: opened above, closed once.
        unsafe { _ = RegCloseKey(self.0) };
    }
}
/// Empty when it isn't there or isn't a text.
pub fn reg_str(root: Root, key: &str, name: &str, wow32: bool) -> String {
    let Some(k) = Key::open(root, key, wow32) else { return String::new() };
    let mut buf = [0u16; 2048];
    let (mut size, mut kind) = (size_of_val(&buf) as u32, REG_VALUE_TYPE::default());
    // SAFETY: buffer and size belong together; Windows writes at most `size` bytes.
    let r = unsafe {
        RegQueryValueExW(
            k.0,
            Wide::new(name).p(),
            None,
            Some(&mut kind),
            Some(buf.as_mut_ptr().cast()),
            Some(&mut size),
        )
    };
    if r.is_err() || kind != REG_SZ && kind != REG_EXPAND_SZ {
        return String::new();
    }
    from_wide(&buf[..(size as usize / 2).min(buf.len())])
}
pub fn reg_subkeys(root: Root, key: &str, wow32: bool) -> Vec<String> {
    let mut out = Vec::new();
    let Some(k) = Key::open(root, key, wow32) else { return out };
    for i in 0.. {
        let mut buf = [0u16; 512];
        let mut n = buf.len() as u32;
        // SAFETY: buffer and length belong together.
        if unsafe { RegEnumKeyExW(k.0, i, Some(PWSTR(buf.as_mut_ptr())), &mut n, None, None, None, None) }.is_err() {
            break;
        }
        out.push(from_wide(&buf[..n as usize]));
    }
    out
}

/// Memory in MB and name of the main graphics card. Asked once.
pub fn gpu() -> &'static (u64, String) {
    static GPU: OnceLock<(u64, String)> = OnceLock::new();
    GPU.get_or_init(|| {
        // Tests: SURREAL_TEST_GPU="<MB>|<name>" stands in for the graphics card.
        let fake = env("SURREAL_TEST_GPU");
        if !fake.is_empty() {
            let (mb, name) = fake.split_once('|').unwrap_or((&fake, ""));
            return (mb.parse().unwrap_or(0), name.into());
        }
        let mut best = (0, String::new());
        // SAFETY: plain COM calls on objects this function owns.
        unsafe {
            let Ok(f) = CreateDXGIFactory1::<IDXGIFactory1>() else { return best };
            for i in 0.. {
                let Ok(d) = f.EnumAdapters1(i).and_then(|a| a.GetDesc1()) else { break };
                let mb = d.DedicatedVideoMemory as u64 >> 20;
                if d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE.0 as u32 == 0 && mb > best.0 {
                    best = (mb, from_wide(&d.Description));
                }
            }
        }
        best
    })
}
/// "310.2.1.0", empty if the file has none.
pub fn file_version(path: &str) -> String {
    let p = Wide::new(path);
    // SAFETY: the buffer is as large as Windows asked for, and the returned struct lies inside it.
    unsafe {
        let n = GetFileVersionInfoSizeW(p.p(), None);
        if n == 0 {
            return String::new();
        }
        // 8-byte units so the struct inside is aligned.
        let mut b = vec![0u64; n as usize / 8 + 1];
        if GetFileVersionInfoW(p.p(), None, n, b.as_mut_ptr().cast()).is_err() {
            return String::new();
        }
        let (mut at, mut len) = (std::ptr::null_mut(), 0u32);
        if !VerQueryValueW(b.as_ptr().cast(), w!("\\"), &mut at, &mut len).as_bool()
            || at.is_null()
            || (len as usize) < size_of::<VS_FIXEDFILEINFO>()
        {
            return String::new();
        }
        let v = at.cast::<VS_FIXEDFILEINFO>().read_unaligned();
        let (ms, ls) = (v.dwFileVersionMS, v.dwFileVersionLS);
        format!("{}.{}.{}.{}", ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF)
    }
}
pub fn ultrawide_display() -> bool {
    // SAFETY: takes numbers only.
    let (w, h) = unsafe { (GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)) };
    h > 0 && f64::from(w) / f64::from(h) > 2.0
}
fn shell(verb: PCWSTR, target: &str, args: &str, dir: &str) -> bool {
    let (t, a, d) = (Wide::new(target), Wide::new(args), Wide::new(dir));
    let or_none = |s: &str, w: &Wide| if s.is_empty() { PCWSTR::null() } else { w.p() };
    // SAFETY: all texts outlive the call.
    let r = unsafe { ShellExecuteW(None, verb, t.p(), or_none(args, &a), or_none(dir, &d), SW_SHOWNORMAL) };
    r.0 as usize > 32
}
/// Asks Windows for administrator rights. False: declined or failed.
pub fn run_elevated(exe: &str, args: &str, dir: &str) -> bool {
    shell(w!("runas"), exe, args, dir)
}
pub fn open_shell(target: &str, args: &str) -> bool {
    shell(w!("open"), target, args, "")
}
/// First process with this program name.
pub fn find_process(exe_name: &str) -> Option<u32> {
    if exe_name.is_empty() {
        return None;
    }
    // SAFETY: the struct says its size, and the snapshot is closed once.
    unsafe {
        let s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0).ok()?;
        let mut e = PROCESSENTRY32W { dwSize: size_of::<PROCESSENTRY32W>() as u32, ..Default::default() };
        let mut found = None;
        let mut more = Process32FirstW(s, &mut e).is_ok();
        while more && found.is_none() {
            if ieq(&from_wide(&e.szExeFile), exe_name) {
                found = Some(e.th32ProcessID);
            }
            more = Process32NextW(s, &mut e).is_ok();
        }
        _ = CloseHandle(s);
        found
    }
}
pub fn copy_to_clipboard(owner: Option<HWND>, text: &str) {
    sys::copy_to_clipboard(owner.unwrap_or_default(), text);
}

// ---- downloads ----

/// Stops the download that runs.
pub static CANCEL: AtomicBool = AtomicBool::new(false);
pub fn canceled() -> bool {
    CANCEL.load(Relaxed)
}
/// A file over HTTPS in memory. `progress`: bytes so far and the full size (0: not said). Call it from a worker thread.
pub fn http_get(url: &str, max: usize, progress: &dyn Fn(u64, u64)) -> Result<Vec<u8>, String> {
    let agent = format!("Surreal/{VERSION}");
    let mut tell = |n: usize, all: Option<usize>| progress(n as u64, all.unwrap_or(0) as u64);
    appkit::net::get(&agent, url, "", max, &CANCEL, &mut tell).map_err(|e| match e {
        NetError::Stopped => "Canceled.".into(),
        NetError::Status(s) => format!("The server answered with error {s}."),
        NetError::TooLarge => "The download is larger than it should be.".into(),
        _ => "Couldn't reach the internet. Check your connection and try again.".into(),
    })
}

/// Tests: one folder for the whole run, used as Data, and a lock because tests run side by side.
#[cfg(test)]
pub fn test_data() -> MutexGuard<'static, ()> {
    static ONE: Mutex<()> = Mutex::new(());
    let g = lock(&ONE);
    let dir = std::env::temp_dir().join(format!("surreal-rust-test-{}", std::process::id()));
    set_data_dir(&dir.to_string_lossy());
    delete_tree(&no_slash(data_dir()));
    mkdirs(data_dir());
    g
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn text_helpers() {
        assert!(wild("*win64-shipping.exe", "Game-Win64-Shipping.exe") && wild("a?c*", "abc") && !wild("a?c", "ac"));
        assert!(wild("*", "") && !wild("?", ""));
        assert_eq!((atoi("12abc"), atoi("-3"), atoi("x"), atoi("99999999999")), (12, -3, 0, 0));
        assert_eq!((to_num(" True "), to_num("0.5"), to_num("abc")), (Some(1.0), Some(0.5), None));
        assert_eq!(parent_of("C:\\a\\b\\"), "C:\\a");
        assert!(starts_with_i("Ärger", "är") && ends_with_i("X.INI", ".ini") && !starts_with_i("é", "e"));
    }

    #[test]
    fn ini_keeps_other_lines() {
        let mut i = Ini::parse("; hi\r\n[A]\r\nx=1\r\n\r\n[B]\r\ny = \"2\"\r\n");
        assert_eq!((i.get("a", "X"), i.get("B", "y"), i.find("B", "z")), ("1", "2", None));
        i.set("A", "new", Some("3"));
        i.set("A", "x", None);
        i.set("C", "q", Some("a\nb"));
        assert_eq!(i.text(), "; hi\r\n[A]\r\nnew=3\r\n\r\n[B]\r\ny = \"2\"\r\n[C]\r\nq=a b\r\n");
        i.set_section("B", &[("k".into(), " v ".into())]);
        assert_eq!((i.keys("B"), i.get("B", "k")), (vec!["k".to_string()], " v "));
        // Whole values: ; and # start no comment, and quotes come back as they went in, also through another file.
        for v in ["-a=1;b #c", ";x", "#x", "\"-a b\"", "\"-a\" \"-b\"", "'", "a=b"] {
            i.set("V", "v", Some(v));
            let mut other = Ini::parse("");
            other.set_section("V", &Ini::parse(&i.text()).pairs("V"));
            assert_eq!((i.get("V", "v"), Ini::parse(&other.text()).get("V", "v")), (v, v));
        }
    }

    #[test]
    fn encodings_come_back_the_same() {
        for (raw, enc) in
            [(&b"\xFF\xFEa\0\xe9\0"[..], Enc::Utf16), (b"\xEF\xBB\xBFx", Enc::Utf8Bom), (b"plain", Enc::Utf8)]
        {
            let (t, e) = decode_text(raw);
            assert_eq!((e, encode_text(&t, e)), (enc, raw.to_vec()));
        }
        assert_eq!(decode_text(b"caf\xe9").1, Enc::Ansi);
    }

    #[test]
    fn a_failed_write_keeps_the_old_file() {
        let _t = test_data();
        let p = data_dir().to_string() + "a.ini";
        assert!(write_file(&p, b"old") && set_readonly(&p, true));
        mkdirs(&(p.clone() + ".surreal-tmp"));
        assert!(!write_file(&p, b"new") && read_file(&p).as_deref() == Some(b"old"));
        delete_tree(&(p.clone() + ".surreal-tmp"));
        assert!(write_file(&p, b"new") && !is_readonly(&p));
    }
}
