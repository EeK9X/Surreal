//! Writes settings into a game's files and takes them out again; backups; the proof test. Port of src/apply.cpp.
//!
//! Where values go and why they win:
//! * Engine.ini [SystemSettings] in Saved\Config\<Platform> is the last config layer, and its priority beats the game's
//!   scalability presets and menu. Shipping builds read it; ConsoleVariables.ini isn't read.
//! * Plain keys that come later in a section replace earlier ones, so Surreal's block goes at the end of the last
//!   occurrence of each section, and conflicting earlier keys are commented out (back on when the block goes).
//! * DeviceProfiles.ini "+CVars" lines are applied at DeviceProfile priority, above SystemSettings: they beat games that
//!   set the same values in their own device profile. Scalability groups (sg.*) are left out so menus still work.
//! * Both files are set read-only, so a game that rewrites its config on exit can't drop the lines.
//!
//! Every change follows the same steps: work out all new files in memory, back up, write them all or none ([`commit`]).
use std::collections::HashMap;

use crate::base::*;
use crate::catalog::build_entries;
use crate::engines::*;
use crate::games::game_running;
use crate::live::*;
use crate::types::*;

pub use crate::mysetup::*;
pub use crate::report::*;

pub(crate) const FILES: [&str; 5] = ["Engine", "Game", "Input", "Scalability", "DeviceProfiles"];
const NO_CONFIG: &str = "Start the game once first, so Surreal knows where its settings are.";
pub(crate) const CLOSE_FIRST: &str = "Close the game first.";

// ---- a settings file, byte for byte ----

/// A line keeps the bytes it was read from, so a line nobody changes goes back exactly, whatever its encoding.
#[derive(Clone, Debug, Default)]
struct Line {
    text: String,
    raw: Vec<u8>,
    end: Vec<u8>,
}
#[derive(Clone, Debug, Default)]
pub(crate) struct Doc {
    lines: Vec<Line>,
    enc: Enc,
    /// UTF-16 with the bytes the other way round. Unreal reads it, so it is turned round here and back when written.
    swapped: bool,
    /// The file's own line end for new lines.
    end: Vec<u8>,
    /// Half a character at the end of a cut-off UTF-16 file.
    tail: Vec<u8>,
    pub existed: bool,
}

/// "[Name]" alone on a line.
pub(crate) fn header(line: &str) -> Option<&str> {
    trim(line).strip_prefix('[')?.strip_suffix(']').filter(|n| !n.is_empty())
}
fn is_comment(t: &str) -> bool {
    t.starts_with([';', '#'])
}
/// A line that means something only together with the section above it.
fn is_setting(line: &str) -> bool {
    let l = [LINE_OFF, MINE_OFF].iter().find(|p| starts_with_i(line, p)).and_then(|p| line.get(p.len()..));
    let t = trim(l.unwrap_or(line));
    !t.is_empty() && !is_comment(t) && header(t).is_none()
}
/// Old files in the PC's own code page: its byte for a letter, or UTF-8 when it has none.
pub(crate) fn ansi_bytes(text: &str) -> Vec<u8> {
    let byte = |c: char| (0x80..=0xFFu8).find(|&b| decode_text(&[b]).0.chars().eq([c]));
    let mut out = Vec::new();
    for c in text.chars() {
        match if c.is_ascii() { None } else { byte(c) } {
            Some(b) => out.push(b),
            _ => out.extend(c.to_string().bytes()),
        }
    }
    out
}
fn swap_pairs(b: &mut [u8]) {
    b.as_chunks_mut::<2>().0.iter_mut().for_each(|c| c.swap(0, 1));
}

impl Doc {
    /// An empty one when the file isn't there. An error when it is there and can't be read: writing would lose it.
    pub fn load(path: &str) -> Result<Doc, String> {
        Ok(read_existing(path)?.map_or_else(|| Doc::parse(b""), |raw| Doc { existed: true, ..Doc::parse(&raw) }))
    }
    pub fn parse(raw: &[u8]) -> Doc {
        let mut raw = raw.to_vec();
        let swapped = raw.starts_with(&[0xFE, 0xFF]);
        if swapped {
            swap_pairs(&mut raw);
        }
        let enc = decode_text(&raw).1;
        let mut d = Doc { enc, swapped, ..Doc::default() };
        let mut body = raw.get(d.bom().len()..).unwrap_or_default();
        let unit = if enc == Enc::Utf16 { 2 } else { 1 };
        if body.len() % unit == 1
            && let Some((last, rest)) = body.split_last()
        {
            (d.tail, body) = (vec![*last], rest);
        }
        let is = |u: &[u8], c: u8| u[0] == c && u[1..].iter().all(|&x| x == 0);
        let mut start = 0;
        let mut at = 0;
        let mut units = body.chunks_exact(unit).peekable();
        while let Some(u) = units.next() {
            let line_end = at;
            at += unit;
            if is(u, b'\r') && units.next_if(|n| is(n, b'\n')).is_some() {
                at += unit;
            } else if !is(u, b'\r') && !is(u, b'\n') {
                continue;
            }
            d.lines.push(d.line(&body[start..line_end], &body[line_end..at]));
            start = at;
        }
        if start < body.len() {
            d.lines.push(d.line(&body[start..], &[]));
        }
        // Not a lone \r while there are others: with a \n after it, the two would become one line end.
        let ends = || d.lines.iter().map(|l| &l.end).filter(|e| !e.is_empty());
        let end = ends().find(|e| !is(e, b'\r')).or_else(|| ends().next()).cloned();
        d.end = end.unwrap_or_else(|| d.encode("\r\n"));
        d
    }
    pub fn bytes(&self) -> Vec<u8> {
        let mut out = self.bom().to_vec();
        for l in &self.lines {
            out.extend(&l.raw);
            out.extend(&l.end);
        }
        out.extend(&self.tail);
        if self.swapped {
            swap_pairs(&mut out);
        }
        out
    }
    fn bom(&self) -> &'static [u8] {
        match self.enc {
            Enc::Utf16 => &[0xFF, 0xFE],
            Enc::Utf8Bom => &[0xEF, 0xBB, 0xBF],
            _ => &[],
        }
    }
    fn line(&self, raw: &[u8], end: &[u8]) -> Line {
        Line { text: decode_text(&[self.bom(), raw].concat()).0, raw: raw.into(), end: end.into() }
    }
    fn encode(&self, text: &str) -> Vec<u8> {
        match self.enc {
            Enc::Ansi => ansi_bytes(text),
            e => encode_text(text, e).split_off(self.bom().len()),
        }
    }
    pub fn texts(&self) -> impl Iterator<Item = &str> {
        self.lines.iter().map(|l| l.text.as_str())
    }
    /// Each line with the section it is in (empty: none yet).
    pub fn with_sections(&self) -> impl Iterator<Item = (&str, &str)> {
        let mut sec = "";
        self.texts().map(move |t| {
            sec = header(t).unwrap_or(sec);
            (sec, t)
        })
    }
    pub fn blank(&self) -> bool {
        self.texts().all(|t| trim(t).is_empty())
    }
    pub fn has(&self, mark: &str) -> bool {
        self.texts().any(|t| starts_with_i(trim(t), mark))
    }
    /// Changes the list of lines. A file without a line end at its end stays one, so taking lines out again gives back
    /// the same bytes.
    fn edit(&mut self, f: impl FnOnce(&mut Vec<Line>)) {
        let open = self.lines.last().is_some_and(|l| l.end.is_empty());
        f(&mut self.lines);
        for l in self.lines.iter_mut().filter(|l| l.end.is_empty()) {
            l.end.clone_from(&self.end);
        }
        if open && let Some(l) = self.lines.last_mut() {
            l.end.clear();
        }
    }
    fn insert(&mut self, at: usize, texts: &[String]) {
        let new: Vec<Line> = texts.iter().map(|t| Line { text: t.clone(), raw: self.encode(t), end: vec![] }).collect();
        self.edit(|lines| _ = lines.splice(at..at, new));
    }
    /// Takes the blocks with these markers out. True: there was one.
    pub fn strip(&mut self, begin: &str, end: &str) -> bool {
        let n = self.lines.len();
        let text = |i: usize| self.lines.get(i).map_or("", |l| l.text.as_str());
        let begins = |i: usize, mark: &str| starts_with_i(trim(text(i)), mark);
        let ends = |i: usize| ieq(trim(text(i)), end);
        let mut keep = vec![true; n];
        let (mut found, mut i) = (false, 0);
        while i < n {
            if !begins(i, begin) {
                keep[i] = !ends(i);
                i += 1;
                continue;
            }
            found = true;
            let own_section = header(text(i + 1)).is_some();
            let close = (i + 1..n)
                .take_while(|&j| !begins(j, MARK_BEGIN) && !begins(j, PROOF_BEGIN))
                .find(|&j| ends(j))
                .map(|j| j + 1);
            // Without its end marker a block is only the lines Surreal can have written: settings without a gap.
            let after = close.unwrap_or_else(|| {
                let first = i + 1 + usize::from(own_section);
                let users = |j| starts_with_i(text(j), LINE_OFF) || starts_with_i(text(j), MINE_OFF);
                (first..n).find(|&j| users(j) || !is_setting(text(j))).unwrap_or(n)
            });
            keep[i..after].fill(false);
            // The user's lines after the block belong to its section: they keep the header.
            if own_section && (after..n).take_while(|&j| header(text(j)).is_none()).any(|j| is_setting(text(j))) {
                keep[i + 1] = true;
            }
            i = after;
        }
        let mut k = keep.into_iter();
        self.edit(|lines| lines.retain(|_| k.next().unwrap_or(true)));
        found
    }
    /// Takes a prefix off again. True: a line had it.
    pub fn switch_on(&mut self, prefix: &str) -> bool {
        let n = self.encode(prefix).len();
        let mut any = false;
        for l in self.lines.iter_mut().filter(|l| starts_with_i(&l.text, prefix)) {
            l.text.drain(..prefix.len());
            l.raw.drain(..n.min(l.raw.len()));
            any = true;
        }
        any
    }
    /// Puts the prefix in front of every line (section, text) that `hit` wants. True: there was one.
    pub fn switch_off(&mut self, prefix: &str, mut hit: impl FnMut(&str, &str) -> bool) -> bool {
        let hits: Vec<bool> = self.with_sections().map(|(sec, t)| hit(sec, t)).collect();
        let raw = self.encode(prefix);
        for (l, _) in self.lines.iter_mut().zip(&hits).filter(|x| *x.1) {
            l.text.insert_str(0, prefix);
            l.raw.splice(..0, raw.iter().copied());
        }
        hits.contains(&true)
    }
    /// The file as it is without Surreal, apart from [`MINE_OFF`]. True: it had a block with settings.
    pub fn without_surreal(&mut self) -> bool {
        let had = self.strip(MARK_BEGIN, MARK_END);
        self.strip(PROOF_BEGIN, PROOF_END);
        self.switch_on(LINE_OFF);
        had
    }
    /// Comments out the user's keys that Surreal now sets. A console variable counts in both of its sections.
    pub(crate) fn disable_conflicts(&mut self, entries: &[&Entry]) {
        let mut by_key: HashMap<String, Vec<&Entry>> = HashMap::new();
        for e in entries {
            by_key.entry(lower(&e.key)).or_default().push(e);
        }
        self.switch_off(LINE_OFF, |sec, t| {
            let t = trim(t);
            // Lines with + - ! . add to a list instead of replacing a value.
            if is_comment(t) || t.starts_with(['+', '-', '!', '.']) || header(t).is_some() {
                return false;
            }
            let Some((k, _)) = t.split_once('=') else { return false };
            let same = |e: &&Entry| ieq(&e.section, sec) || e.cvar && is_cvar_section(sec);
            by_key.get(&lower(trim(k))).is_some_and(|v| v.iter().any(same))
        });
    }
    pub(crate) fn insert_blocks(&mut self, entries: &[&Entry]) {
        let mut sections: Vec<(&str, Vec<String>)> = Vec::new();
        for e in entries {
            let line = format!("{}={}", e.key, e.value);
            match sections.iter_mut().find(|s| ieq(s.0, &e.section)) {
                Some(s) => s.1.push(line),
                None => sections.push((&e.section, vec![line])),
            }
        }
        // Sections the file has first: later the last one would run into a new block.
        let mut new = Vec::new();
        for (sec, lines) in sections {
            let Some(at) =
                self.texts().collect::<Vec<_>>().iter().rposition(|t| header(t).is_some_and(|h| ieq(h, sec)))
            else {
                new.push((sec, lines));
                continue;
            };
            let next = self.texts().skip(at + 1).position(|t| header(t).is_some()).unwrap_or(self.lines.len() - at - 1);
            let used = self.texts().skip(at + 1).take(next).collect::<Vec<_>>();
            let used = used.iter().rposition(|t| !trim(t).is_empty()).map_or(0, |i| i + 1);
            self.insert(at + 1 + used, &block(MARK_BEGIN, None, lines, MARK_END));
        }
        for (sec, lines) in new {
            self.insert(self.lines.len(), &block(MARK_BEGIN, Some(sec), lines, MARK_END));
        }
    }
    /// Always the last block, so it beats Surreal's own render scale.
    pub(crate) fn add_proof(&mut self, g: &Game, file: &str) {
        let (sec, line) = if file == "Engine" {
            ("SystemSettings".into(), "r.ScreenPercentage=25")
        } else {
            (profile_section(g), "+CVars=r.ScreenPercentage=25")
        };
        self.insert(self.lines.len(), &block(PROOF_BEGIN, Some(&sec), vec![line.into()], PROOF_END));
    }
}
fn block(begin: &str, section: Option<&str>, lines: Vec<String>, end: &str) -> Vec<String> {
    let mut v = vec![begin.to_string()];
    v.extend(section.map(|s| format!("[{s}]")));
    v.extend(lines);
    v.push(end.into());
    v
}
pub(crate) fn is_cvar_section(sec: &str) -> bool {
    ieq(sec, "SystemSettings") || ieq(sec, "ConsoleVariables")
}

// ---- writing ----

/// None: it isn't there. An error when it is there but can't be read.
pub(crate) fn read_existing(path: &str) -> Result<Option<Vec<u8>>, String> {
    if path.is_empty() {
        return Ok(None);
    }
    if file_size(path) > 32 << 20 {
        return Err(format!("{path} is too large for a settings file, so Surreal leaves it alone."));
    }
    read_or_missing(path).map_err(|()| format!("Couldn't read {path}. Is it open in another program?"))
}

/// What a file should be afterwards. None: gone.
pub(crate) struct Change {
    pub path: String,
    pub new: Option<Vec<u8>>,
    pub readonly: bool,
}
impl Change {
    pub fn new(path: String, new: Option<Vec<u8>>) -> Change {
        let readonly = is_readonly(&path);
        Change { path, new, readonly }
    }
    /// Surreal's notes about the game ([`load_record`]). First in a list: what is in the game's files is then always on record.
    pub fn record(g: &Game, rec: &Ini) -> Change {
        Change::new(game_file(g, ".ini"), Some(rec.text().into_bytes()))
    }
}
/// Data\Games\<id>.ini, which also holds the user's choices: an error when it can't be read, so they are never lost.
pub(crate) fn load_record(g: &Game) -> Result<Ini, String> {
    Ok(Ini::parse(&decode_text(&read_existing(&game_file(g, ".ini"))?.unwrap_or_default()).0))
}
fn put(path: &str, old: Option<&[u8]>, new: Option<&[u8]>, readonly: bool) -> bool {
    let ok = match new {
        _ if old == new => true,
        Some(b) => write_file(path, b),
        None => delete_file(path),
    };
    if new.is_some() {
        set_readonly(path, readonly);
    }
    ok
}
/// All of the changes or none: when one fails, the files before it get their old content back.
pub(crate) fn commit(changes: &[Change]) -> Result<(), String> {
    let mut before = Vec::new();
    for c in changes {
        before.push((read_existing(&c.path)?, is_readonly(&c.path)));
    }
    for (i, (c, (old, was_readonly))) in changes.iter().zip(&before).enumerate() {
        let nothing = old.is_none() && c.new.as_ref().is_some_and(Vec::is_empty);
        if nothing || put(&c.path, old.as_deref(), c.new.as_deref(), c.readonly) {
            continue;
        }
        let mut err = format!("Couldn't write {}. Is it open in another program?", c.path);
        set_readonly(&c.path, *was_readonly);
        for (c, (old, was_readonly)) in changes[..i].iter().zip(&before).rev() {
            if !put(&c.path, c.new.as_deref(), old.as_deref(), *was_readonly) {
                err += &format!("\n\n{} couldn't be put back. A copy is in Surreal's backups.", c.path);
            }
        }
        log_line(&err);
        return Err(err);
    }
    if !changes.is_empty() {
        settings_changed();
    }
    Ok(())
}

// ---- what is in the game now ----

/// `<config_dir>\<name>.ini`
pub fn config_file(g: &Game, name: &str) -> String {
    format!("{}{name}.ini", g.config_dir)
}
/// Name and path of every file Surreal may change.
pub fn backup_files(g: &Game) -> Vec<(String, String)> {
    if g.unreal() {
        // Without a folder the names alone would be files next to Surreal.
        let known = if g.config_dir.is_empty() { &[][..] } else { &FILES };
        return known.iter().map(|f| (format!("{f}.ini"), config_file(g, f))).collect();
    }
    let paths = ["Boot", "UserCfg", "Ishimura"].map(|f| other_file_path(g, f));
    paths.into_iter().filter(|p| !p.is_empty()).map(|p| (file_part(&p).into(), p)).collect()
}
fn unreal_file_has(g: &Game, mark: &str) -> bool {
    // A file that can't be read now counts as having them when Surreal applied something: uninstall must not forget it.
    let unknown = || !ini_read(&game_file(g, ".ini"), "Applied", "Signature").is_empty();
    !g.config_dir.is_empty()
        && FILES.iter().any(|f| Doc::load(&config_file(g, f)).map_or_else(|_| unknown(), |d| d.has(mark)))
}
pub fn has_surreal_blocks(g: &Game) -> bool {
    if g.unreal() { unreal_file_has(g, MARK_BEGIN) } else { other_has_changes(g) }
}
fn is_normal_line(line: &str) -> bool {
    let t = trim(line);
    // One of the normal marks is the start of this version's end markers.
    !starts_with_i(t, MARK_END) && NORMAL_MARKS.iter().any(|m| starts_with_i(t, m))
}
/// The normal Surreal has its lines or its in-game check in this game: a text for the user. Then this version
/// changes nothing there.
pub fn normal_version_here(g: &Game) -> Option<String> {
    normal_version_in(g, &backup_files(g))
}
fn normal_version_in(g: &Game, files: &[(String, String)]) -> Option<String> {
    let in_files = || files.iter().any(|(_, p)| Doc::load(p).is_ok_and(|d| d.texts().any(is_normal_line)));
    let in_mods = ["ue4ss\\Mods\\", "Mods\\"].iter().any(|m| exists(&format!("{}{m}{NORMAL_MOD}", g.bin_dir)));
    (!g.bin_dir.is_empty() && in_mods || in_files()).then(|| {
        "The normal Surreal has changed this game. Open the normal Surreal and press Restore for this game there first, then come back.".into()
    })
}
pub(crate) fn refuse_normal(g: &Game) -> Result<(), String> {
    normal_version_here(g).map_or(Ok(()), Err)
}

// ---- backups ----

/// Goes back with Unity and Frostbite files: they carry no markers, only this record says what Surreal changed.
const RECORD: &str = "changed-lines.txt";
const KEEP: usize = 15;

pub fn backups_dir(g: &Game) -> String {
    format!("{}Backups\\{}\\", data_dir(), safe_id(&g.id))
}
/// 20261121-221409, or with -2, -3... for more in the same second: (time, number).
fn stamp_parts(name: &str) -> Option<(&str, i32)> {
    let (day, rest) = name.split_once('-')?;
    let (time, n) = rest.split_once('-').unwrap_or((rest, "1"));
    let digits = |s: &str, n: usize| s.len() == n && s.bytes().all(|b| b.is_ascii_digit());
    (digits(day, 8) && digits(time, 6) && digits(n, n.len()) && atoi(n) > 0).then(|| (&name[..15], atoi(n)))
}
/// Newest first.
pub fn list_backups(g: &Game) -> Vec<String> {
    let mut v = list_dirs(&backups_dir(g), "2*");
    v.retain(|n| stamp_parts(n).is_some());
    v.sort_by(|a, b| stamp_parts(b).cmp(&stamp_parts(a)));
    v
}
/// Copies every file Surreal may change into Data\Backups\<id>\<stamp>. The stamp, empty when there was nothing.
pub fn make_backup(g: &Game) -> Result<String, String> {
    back_up(g, &backup_files(g))
}
fn back_up(g: &Game, files: &[(String, String)]) -> Result<String, String> {
    let mut found = Vec::new();
    for (name, path) in files {
        found.extend(read_existing(path)?.map(|raw| (name, path, raw)));
    }
    if found.is_empty() {
        return Ok(String::new());
    }
    let t = local_time();
    let first = match env("SURREAL_TEST_BACKUP_STAMP") {
        s if s.is_empty() => {
            format!("{:04}{:02}{:02}-{:02}{:02}{:02}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond)
        }
        s => s,
    };
    // A backup is never written over.
    let (root, mut stamp, mut n) = (backups_dir(g), first.clone(), 1);
    while exists(&(root.clone() + &stamp)) {
        n += 1;
        stamp = format!("{first}-{n}");
    }
    let dir = format!("{root}{stamp}\\");
    let places: String = found.iter().map(|f| format!("{}\r\n", f.1)).collect();
    let record = read_existing(&game_file(g, ".orig.txt"))?;
    let ok = found.iter().all(|(name, _, raw)| write_file(&(dir.clone() + name), raw))
        && write_file(&(dir.clone() + "where.txt"), places.as_bytes())
        && record.is_none_or(|r| write_file(&(dir.clone() + RECORD), &r));
    if !ok {
        delete_tree(&no_slash(&dir));
        return Err(format!("Couldn't make a backup in {root}, so nothing was changed. Is the disk full?"));
    }
    // The new one always stays, also when the PC's clock went back.
    for old in list_backups(g).iter().filter(|s| **s != stamp).skip(KEEP - 1) {
        delete_tree(&(root.clone() + old));
    }
    Ok(stamp)
}

/// Path and content of the files in a backup, and the record of changed lines.
type Saved = (Vec<(String, Vec<u8>)>, Option<Vec<u8>>);
fn read_backup(g: &Game, stamp: &str, files: &[(String, String)]) -> Result<Saved, String> {
    let mut back = Vec::new();
    let dir = format!("{}{stamp}\\", backups_dir(g));
    // Files from another settings folder don't belong in the one in use now.
    let here = |p: &str| ieq(&parent_of(p), &no_slash(&g.config_dir));
    if g.unreal()
        && let Some(p) = read_text(&(dir.clone() + "where.txt")).lines().map(trim).find(|p| !p.is_empty() && !here(p))
    {
        return Err(format!(
            "This backup is from another settings folder:\n{}\n\nChoose that folder on Tools first, then put the backup back.",
            parent_of(p)
        ));
    }
    if stamp_parts(stamp).is_some() {
        for (name, path) in files {
            back.extend(read_existing(&(dir.clone() + name))?.map(|raw| (path.clone(), raw)));
        }
    }
    if back.is_empty() {
        return Err("That backup is gone.".into());
    }
    Ok((back, read_existing(&(dir + RECORD))?))
}
fn write_backup(g: &Game, (files, record): Saved) -> Result<(), String> {
    let mut rec = load_record(g)?;
    let mut changes = Vec::new();
    changes.extend(record.map(|r| Change::new(game_file(g, ".orig.txt"), Some(r))));
    for (path, raw) in files {
        let mut d = Doc::parse(&raw);
        // A file that held only Surreal's lines is one it created.
        d.without_surreal();
        if g.unreal() && d.blank() && d.bytes() != raw {
            rec.set_yes("Created", file_part(&path).trim_end_matches(".ini"), true);
        }
        changes.push(Change::new(path, Some(raw)));
    }
    changes.insert(0, Change::record(g, &rec));
    commit(&changes).map_err(|e| e + "\n\nSurreal's settings are out of the game now; press Apply to put them back.")
}
pub fn restore_backup(g: &Game, stamp: &str) -> Result<(), String> {
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    refuse_normal(g)?;
    // Read first: the new backup below can push the oldest one out.
    let saved = read_backup(g, stamp, &backup_files(g))?;
    // Everything of Surreal's comes out, with files it created and the in-game check, so nothing is left that the
    // backup didn't have. This also backs up the files as they are now.
    let r = restore_game(g, true)?;
    write_backup(g, saved)?;
    log_line(&format!("Backup {stamp} put back for {}. {}", g.name, r.note));
    Ok(())
}

// ---- apply and restore ----

fn profile_section(g: &Game) -> String {
    let platform = if ieq(&g.platform, "WinGDK") { "WinGDK" } else { "Windows" };
    format!("{platform} DeviceProfile")
}
/// The same console variables once more for DeviceProfiles.ini, without the scalability groups.
fn add_device_profile(g: &Game, entries: &mut Vec<Entry>) {
    let copy = |e: &Entry| Entry {
        file: "DeviceProfiles".into(),
        section: profile_section(g),
        key: "+CVars".into(),
        value: format!("{}={}", e.key, e.value),
        cvar: false,
        ..e.clone()
    };
    let more: Vec<Entry> = entries.iter().filter(|e| e.cvar && !starts_with_i(&e.key, "sg.")).map(copy).collect();
    entries.extend(more);
}
/// The user (or another tool) set this file read-only: it stays so.
fn users_readonly(rec: &Ini, file: &str, path: &str, had_block: bool) -> bool {
    is_readonly(path)
        && match rec.get("Locked", file) {
            "1" => false,
            "" => !had_block,
            _ => true,
        }
}
/// Puts the entries into the game's files. The files they are in.
fn write_entries(g: &Game, lock_file: bool, entries: &[Entry]) -> Result<Vec<String>, String> {
    let mut rec = load_record(g)?;
    let (mut changes, mut files) = (Vec::new(), Vec::new());
    for f in FILES {
        let path = config_file(g, f);
        let mine: Vec<&Entry> = entries.iter().filter(|e| ieq(&e.file, f)).collect();
        let mut d = Doc::load(&path)?;
        if mine.is_empty() && !d.existed {
            continue;
        }
        let proof = d.has(PROOF_BEGIN);
        let had = d.without_surreal();
        if !mine.is_empty() {
            if f != "DeviceProfiles" {
                d.disable_conflicts(&mine);
            }
            d.insert_blocks(&mine);
            files.push(path.clone());
        }
        if proof {
            d.add_proof(g, f);
        }
        let users = users_readonly(&rec, f, &path, had);
        let lock = lock_file && g.config_confirmed && !mine.is_empty() && (f == "Engine" || f == "DeviceProfiles");
        if !d.existed {
            rec.set_yes("Created", f, true);
        }
        rec.set("Locked", f, (!mine.is_empty()).then_some(if lock && !users { "1" } else { "0" }));
        let new = unless_created(&d, &mut rec, f);
        changes.push(Change { path, new, readonly: lock || users });
    }
    // Signature: only whether it's there counts.
    rec.set("Applied", "Signature", Some("1"));
    rec.set("Applied", "When", Some(&now_ft().to_string()));
    rec.set_yes("Applied", "Engine", entries.iter().any(|e| ieq(&e.file, "Engine")));
    changes.insert(0, Change::record(g, &rec));
    make_backup(g)?;
    commit(&changes)?;
    Ok(files)
}
/// The file's new content; None when Surreal made the file and nothing is left in it.
fn unless_created(d: &Doc, rec: &mut Ini, file: &str) -> Option<Vec<u8>> {
    if !d.blank() || !rec.yes("Created", file, false) {
        return Some(d.bytes());
    }
    rec.set("Created", file, None);
    rec.set("Locked", file, None);
    None
}
/// Takes Surreal's lines out of the files. `mine_on`: the user's switched-off lines back on. The files that changed.
fn take_out(g: &Game, mine_on: bool) -> Result<Vec<String>, String> {
    let mut rec = load_record(g)?;
    let (mut changes, mut files) = (Vec::new(), Vec::new());
    for f in FILES {
        let path = config_file(g, f);
        let mut d = Doc::load(&path)?;
        if d.existed {
            let before = d.bytes();
            let had = d.without_surreal();
            if mine_on {
                d.switch_on(MINE_OFF);
            }
            let readonly = users_readonly(&rec, f, &path, had);
            let new = if before == d.bytes() { Some(before.clone()) } else { unless_created(&d, &mut rec, f) };
            if new.as_ref() != Some(&before) {
                files.push(path.clone());
            }
            changes.push(Change { path, new, readonly });
        }
        rec.set("Created", f, None);
        rec.set("Locked", f, None);
    }
    rec.set("Applied", "Signature", None);
    rec.set("Applied", "Engine", None);
    // Last: until every file is written, the old notes hold.
    changes.push(Change::record(g, &rec));
    make_backup(g)?;
    commit(&changes)?;
    Ok(files)
}
/// The settings folder changed since the last Apply (another one was picked, or the game moved it): takes Surreal's
/// lines out of the old one.
pub(crate) fn leave_old_folder(g: &Game) -> Result<(), String> {
    let dir = with_slash(&ini_read(&game_file(g, ".ini"), "Game", "ConfigDir"));
    if dir.is_empty() || ieq(&dir, &with_slash(&g.config_dir)) {
        return Ok(());
    }
    let old = Game { config_dir: dir, ..g.clone() };
    if [MARK_BEGIN, PROOF_BEGIN, MINE_OFF].iter().any(|m| unreal_file_has(&old, trim(m))) {
        take_out(&old, true)?;
        log_line(&format!("Settings folder changed: {} left as the game had it", old.config_dir));
    }
    // What Surreal created or locked there says nothing about the files in the new one.
    let mut rec = load_record(g)?;
    for f in FILES {
        rec.set("Created", f, None);
        rec.set("Locked", f, None);
    }
    rec.set("Game", "ConfigDir", Some(&g.config_dir));
    commit(&[Change::record(g, &rec)])
}

pub fn apply_game(g: &Game, s: &Selection, c: &Caps) -> Result<Applied, String> {
    refuse_normal(g)?;
    if !g.unreal() {
        return apply_other(g, s, c);
    }
    if g.config_dir.is_empty() {
        return Err(
            "Surreal doesn't know where this game keeps its settings yet. Start the game once, then come back.".into(),
        );
    }
    if game_running(g) {
        return Err("Close the game first. It can rewrite its config files when it exits, and settings take effect at the next start.".into());
    }
    leave_old_folder(g)?;
    let (mut entries, skipped) = build_entries(g, s, c);
    let count = entries.iter().filter(|e| !ieq(&e.file, "DeviceProfiles")).count();
    if s.device_profile {
        add_device_profile(g, &mut entries);
    }
    let files = write_entries(g, s.lock_file, &entries)?;
    // The app installs the in-game check first, with progress; here it gets its list. A game update can add anti-cheat
    // later: then the check comes out, whatever the setting says.
    let ls = live_state(g);
    let on = s.live && g.anticheat.is_empty();
    let live = match on {
        true if ls.installed => live_write_list(g, s, &entries),
        false if ls.installed || ls.ours => live_remove(g),
        _ => Ok(()),
    };
    let mut notes: Vec<String> = live.err().into_iter().collect();
    if !skipped.is_empty() {
        notes.push(format!("Some Advanced lines were skipped:\n{skipped}"));
    }
    let note = notes.join("\n\n");
    let summary = match count {
        0 => "The game's own settings are back".into(),
        n => format!("{} written", crate::state::counted(n, "setting")),
    };
    let more = if note.is_empty() { String::new() } else { format!(" ({note})") };
    log_line(&format!("Apply {}: {summary}{more}", g.name));
    Ok(Applied { summary, note, count, args: 0, files })
}
/// Removes Surreal's blocks and, with `remove_live`, the in-game check.
pub fn restore_game(g: &Game, remove_live: bool) -> Result<Applied, String> {
    if !g.unreal() {
        return restore_other(g);
    }
    if g.config_dir.is_empty() {
        return Ok(Applied::default());
    }
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    leave_old_folder(g)?;
    let files = take_out(g, remove_live)?;
    let mut note = String::new();
    if remove_live {
        let ls = live_state(g);
        if ls.installed || ls.ours {
            note = live_remove(g).err().unwrap_or_default();
        }
    }
    log_line(&format!("Restore {}", g.name));
    Ok(Applied { summary: "The game's own settings are back".into(), note, files, ..Applied::default() })
}

// ---- proof test: 25% render scale for one start ----

pub fn proof_test_on(g: &Game) -> bool {
    if g.unreal() { unreal_file_has(g, PROOF_BEGIN) } else { other_proof_on(g) }
}
/// 25% render scale for one start.
pub fn proof_test(g: &Game, on: bool) -> Result<(), String> {
    if on {
        refuse_normal(g)?;
    }
    if !g.unreal() {
        return other_proof_test(g, on);
    }
    if g.config_dir.is_empty() {
        return Err(NO_CONFIG.into());
    }
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    write_proof(g, on)
}
fn write_proof(g: &Game, on: bool) -> Result<(), String> {
    let mut rec = load_record(g)?;
    let mut changes = Vec::new();
    for f in ["Engine", "DeviceProfiles"] {
        let path = config_file(g, f);
        let mut d = Doc::load(&path)?;
        if !d.existed && (!on || f == "DeviceProfiles") {
            continue;
        }
        let had = d.strip(PROOF_BEGIN, PROOF_END);
        if !on && !had {
            continue;
        }
        if on {
            d.add_proof(g, f);
        }
        if !d.existed {
            rec.set_yes("Created", f, true);
        }
        let new = unless_created(&d, &mut rec, f);
        changes.push(Change::new(path, new));
    }
    if changes.is_empty() {
        return Ok(());
    }
    changes.insert(0, Change::record(g, &rec));
    make_backup(g)?;
    commit(&changes)
}

#[cfg(test)]
pub(crate) mod tests {
    use super::*;

    /// A game with its settings in the test folder.
    pub fn game() -> Game {
        let dir = |d: &str| format!("{}Game\\{d}\\", data_dir());
        mkdirs(&dir("Config"));
        Game {
            id: "manual:1".into(),
            name: "Test".into(),
            config_dir: dir("Config"),
            bin_dir: dir("Bin"),
            saved_dir: dir("Saved"),
            config_confirmed: true,
            ..Game::new()
        }
    }
    pub fn entry(file: &str, section: &str, key: &str, value: &str) -> Entry {
        let cvar = is_cvar_section(section);
        let [file, section, key, value] = [file, section, key, value].map(String::from);
        Entry { file, section, key, value, cvar, ..Entry::default() }
    }
    pub fn put_file(g: &Game, name: &str, raw: &[u8]) {
        assert!(write_file(&config_file(g, name), raw));
    }
    pub fn raw(g: &Game, name: &str) -> Option<Vec<u8>> {
        read_file(&config_file(g, name))
    }
    fn some_entries() -> Vec<Entry> {
        let mut v = vec![
            entry("Engine", "SystemSettings", "r.FilmGrain", "0"),
            entry("Engine", "/Script/Engine.RendererSettings", "r.X", "2"),
            entry("Engine", "SystemSettings", "sg.ShadowQuality", "3"),
            entry("Input", "/Script/Engine.InputSettings", "bEnableMouseSmoothing", "False"),
        ];
        add_device_profile(&Game::new(), &mut v);
        v
    }
    fn full(d: &mut Doc, entries: &[Entry]) {
        let mine: Vec<&Entry> = entries.iter().filter(|e| e.file == "Engine").collect();
        d.disable_conflicts(&mine);
        d.insert_blocks(&mine);
    }
    /// The same "random" numbers in every run.
    struct Random(u64);
    impl Random {
        fn below(&mut self, n: usize) -> usize {
            self.0 = self.0.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
            (self.0 >> 33) as usize % n
        }
    }

    #[test]
    fn blocks_go_to_the_end_of_the_last_section_and_out_again() {
        let raw = "[SystemSettings]\nr.A=1\n\n[/Script/Engine.RendererSettings]\nr.B=1\n[systemsettings]\nr.FilmGrain=1 ; mine\n\n\n[Last]\nx=y";
        let mut d = Doc::parse(raw.as_bytes());
        full(&mut d, &some_entries());
        let b = |lines: &str| format!("{MARK_BEGIN}\n{lines}{MARK_END}\n");
        let want = format!(
            "[SystemSettings]\nr.A=1\n\n[/Script/Engine.RendererSettings]\nr.B=1\n{}[systemsettings]\n{LINE_OFF}r.FilmGrain=1 ; mine\n{}\n\n[Last]\nx=y",
            b("r.X=2\n"),
            b("r.FilmGrain=0\nsg.ShadowQuality=3\n")
        );
        assert_eq!(String::from_utf8(d.bytes()).unwrap(), want);
        assert!(d.without_surreal());
        assert_eq!(d.bytes(), raw.as_bytes());
    }

    #[test]
    fn a_new_section_does_not_swallow_the_last_one() {
        // The first section is new, the second is the last one in the file.
        let raw = b"[/Script/Engine.RendererSettings]\r\nr.Mine=1\r\n";
        let mut d = Doc::parse(raw);
        full(&mut d, &some_entries());
        d.add_proof(&Game::new(), "Engine");
        let text = String::from_utf8(d.bytes()).unwrap();
        assert!(
            text.starts_with(&format!("[/Script/Engine.RendererSettings]\r\nr.Mine=1\r\n{MARK_BEGIN}\r\nr.X=2\r\n"))
        );
        assert!(
            text.ends_with(&format!("{PROOF_BEGIN}\r\n[SystemSettings]\r\nr.ScreenPercentage=25\r\n{PROOF_END}\r\n"))
        );
        assert!(d.without_surreal() && d.bytes() == raw);
    }

    #[test]
    fn random_files_come_back_byte_for_byte() {
        const PARTS: [&[u8]; 22] = [
            b"[SystemSettings]",
            b"[/Script/Engine.RendererSettings]",
            b"[Other]",
            b"[ConsoleVariables]",
            b"r.FilmGrain=1",
            b"  r.X = 5 ",
            b"+Paths=a",
            b"; note",
            b"no value",
            b"caf\xe9=1",
            b"caf\xc3\xa9=1",
            b"\n",
            b"\n",
            b"\r\n",
            b"\r\n",
            b"\r\n",
            b"\r",
            b"\0",
            b" ",
            b"[",
            b"\xff\xfe",
            b"=",
        ];
        let mut r = Random(7);
        for round in 0..1000 {
            let mut raw: Vec<u8> = [&b""[..], b"\xEF\xBB\xBF", b"\xFF\xFE", b"\xFE\xFF"][r.below(4)].into();
            let wide = raw.len() == 2;
            for _ in 0..r.below(25) {
                let part = PARTS[r.below(PARTS.len())];
                if wide {
                    let big = raw[0] == 0xFE;
                    raw.extend(part.iter().flat_map(|&b| if big { [0, b] } else { [b, 0] }));
                } else {
                    raw.extend(part);
                }
            }
            raw.truncate(raw.len() - r.below(4).min(raw.len()));
            let mut d = Doc::parse(&raw);
            assert_eq!(d.bytes(), raw, "read and written, round {round}");
            full(&mut d, &some_entries());
            if round % 2 == 0 {
                d.add_proof(&Game::new(), "Engine");
            }
            // As the next start reads it.
            let mut d = Doc::parse(&d.bytes());
            assert!(d.has(MARK_BEGIN) && d.without_surreal());
            assert_eq!(d.bytes(), raw, "put in and taken out, round {round}");
            // Cut off or damaged anywhere: no crash, and never more than what was there.
            full(&mut d, &some_entries());
            let mut broken = d.bytes();
            broken.truncate(r.below(broken.len()));
            let mut b = Doc::parse(&broken);
            b.without_surreal();
            assert!(b.bytes().len() <= broken.len());
        }
    }

    #[test]
    fn broken_blocks_lose_only_surreals_lines() {
        let after = |text: String| {
            let mut d = Doc::parse(text.as_bytes());
            d.without_surreal();
            String::from_utf8(d.bytes()).unwrap()
        };
        let (b, e) = (MARK_BEGIN, MARK_END);
        // No end marker: only up to the first gap, and not into the next block.
        let t = format!("[A]\nx=1\n{b}\nr.A=1\n\ny=2\n[B]\n{b}\nr.B=2\n{e}\nz=3\n");
        assert_eq!(after(t), "[A]\nx=1\n\ny=2\n[B]\nz=3\n");
        // Cut off in its own section.
        assert_eq!(after(format!("[A]\nx=1\n{b}\n[SystemSettings]\nr.A=1\nr.B=")), "[A]\nx=1");
        // The user's lines after the block keep their section.
        let t = format!("[A]\nx=1\n{b}\n[SystemSettings]\nr.A=1\n{e}\nr.Mine=2\n");
        assert_eq!(after(t), "[A]\nx=1\n[SystemSettings]\nr.Mine=2\n");
        // A lost start marker.
        assert_eq!(after(format!("[A]\nx=1\n{e}\ny=1\n")), "[A]\nx=1\ny=1\n");
    }

    #[test]
    fn new_lines_use_the_files_own_encoding() {
        let e = [entry("Engine", "A", "n", "caf\u{e9}")];
        for (raw, want) in [
            (&b"[A]\nk=\xe9\n"[..], &b"n=caf\xe9\n"[..]),
            (b"[A]\nk=\xc3\xa9\n", b"n=caf\xc3\xa9\n"),
            (b"\xFE\xFF\0[\0A\0]\0\n", b"\0n\0=\0c\0a\0f\0\xe9\0\n"),
        ] {
            let mut d = Doc::parse(raw);
            full(&mut d, &e);
            let b = d.bytes();
            // Where the PC's code page has no such letter, UTF-8 stands in.
            let there = |want: &[u8]| b.windows(want.len()).any(|w| w == want);
            let no_letter = raw.contains(&0xe9) && raw[0] == b'[' && decode_text(b"\xe9").0 != "\u{e9}";
            assert!(there(if no_letter { b"n=caf\xc3\xa9\n" } else { want }), "{b:?}");
        }
    }

    #[test]
    fn apply_and_restore_give_the_same_files() {
        let _t = test_data();
        let g = game();
        let engine = b"[SystemSettings]\nr.FilmGrain=1\n\n\n[X]\ncaf\xe9=1".to_vec();
        put_file(&g, "Engine", &engine);
        let files = write_entries(&g, true, &some_entries()).unwrap();
        assert_eq!(files, ["Engine", "Input", "DeviceProfiles"].map(|f| config_file(&g, f)));
        assert!(has_surreal_blocks(&g) && ini_block_intact(&g) && normal_version_here(&g).is_none());
        assert!(is_readonly(&files[0]) && !is_readonly(&files[1]) && is_readonly(&files[2]));
        let dp = String::from_utf8(raw(&g, "DeviceProfiles").unwrap()).unwrap();
        assert_eq!(dp, format!("{MARK_BEGIN}\r\n[Windows DeviceProfile]\r\n+CVars=r.FilmGrain=0\r\n{MARK_END}\r\n"));
        // Again: the same result.
        let first = raw(&g, "Engine");
        write_entries(&g, true, &some_entries()).unwrap();
        assert_eq!(raw(&g, "Engine"), first);
        // Fewer settings: files Surreal made go again.
        write_entries(&g, false, &some_entries()[..1]).unwrap();
        assert!(!is_readonly(&files[0]) && raw(&g, "DeviceProfiles").is_none() && raw(&g, "Input").is_none());
        write_entries(&g, true, &some_entries()).unwrap();
        take_out(&g, true).unwrap();
        assert_eq!(raw(&g, "Engine"), Some(engine));
        assert!(!is_readonly(&files[0]) && !has_surreal_blocks(&g));
        assert_eq!(list_files(&g.config_dir, "*"), ["Engine.ini"]);
    }

    #[test]
    fn a_users_read_only_file_stays_read_only() {
        let _t = test_data();
        let g = game();
        put_file(&g, "Engine", b"[A]\n");
        let p = config_file(&g, "Engine");
        set_readonly(&p, true);
        for lock in [true, false, true] {
            write_entries(&g, lock, &some_entries()).unwrap();
            assert!(is_readonly(&p));
        }
        write_proof(&g, true).unwrap();
        take_out(&g, true).unwrap();
        assert!(is_readonly(&p) && raw(&g, "Engine").unwrap() == b"[A]\n");
        // Surreal's own lock, when its notes are gone.
        set_readonly(&p, false);
        write_entries(&g, true, &some_entries()).unwrap();
        delete_file(&game_file(&g, ".ini"));
        take_out(&g, true).unwrap();
        assert!(!is_readonly(&p));
    }

    #[test]
    fn a_failed_write_undoes_the_ones_before_it() {
        let _t = test_data();
        let g = game();
        put_file(&g, "Engine", b"[A]\nx=1\n");
        put_file(&g, "Input", b"[I]\ny=1");
        assert!(write_file(&game_file(&g, ".ini"), b"[Selection]\r\nProfile=3\r\n"));
        // A folder where the new file is written first.
        let block = config_file(&g, "Input") + ".surreal-tmp";
        mkdirs(&block);
        let e = write_entries(&g, true, &some_entries()).unwrap_err();
        assert!(e.starts_with("Couldn't write ") && e.contains("Input.ini") && !e.contains("put back"));
        assert_eq!(raw(&g, "Engine").unwrap(), b"[A]\nx=1\n");
        assert_eq!(raw(&g, "Input").unwrap(), b"[I]\ny=1");
        assert_eq!(read_text(&game_file(&g, ".ini")), "[Selection]\r\nProfile=3\r\n");
        assert!(!is_readonly(&config_file(&g, "Engine")) && raw(&g, "DeviceProfiles").is_none());
        // The same while taking the lines out.
        delete_tree(&block);
        write_entries(&g, true, &some_entries()).unwrap();
        let with = raw(&g, "Engine");
        mkdirs(&block);
        assert!(take_out(&g, true).is_err());
        assert!(raw(&g, "Engine") == with && is_readonly(&config_file(&g, "Engine")) && has_surreal_blocks(&g));
        delete_tree(&block);
        take_out(&g, true).unwrap();
        assert_eq!(raw(&g, "Input").unwrap(), b"[I]\ny=1");
    }

    #[test]
    fn a_file_that_cannot_be_read_or_backed_up_stops_everything() {
        let _t = test_data();
        let g = game();
        put_file(&g, "Engine", b"[A]\n");
        mkdirs(&config_file(&g, "Input"));
        assert!(write_entries(&g, true, &some_entries()).unwrap_err().starts_with("Couldn't read "));
        assert!(make_backup(&g).is_err());
        delete_tree(&config_file(&g, "Input"));
        // A file where the backup folder should be.
        assert!(write_file(&no_slash(&backups_dir(&g)), b""));
        assert!(write_entries(&g, true, &some_entries()).unwrap_err().starts_with("Couldn't make a backup"));
        assert_eq!(raw(&g, "Engine").unwrap(), b"[A]\n");
    }

    #[test]
    fn proof_test_is_last_and_leaves_nothing() {
        let _t = test_data();
        let g = game();
        write_proof(&g, true).unwrap();
        assert!(proof_test_on(&g) && raw(&g, "DeviceProfiles").is_none());
        // Surreal's own render scale doesn't switch the test off, and it stays the last block.
        write_entries(&g, true, &[entry("Engine", "SystemSettings", "r.ScreenPercentage", "100")]).unwrap();
        let t = read_text(&config_file(&g, "Engine"));
        assert!(t.contains("\r\nr.ScreenPercentage=25\r\n") && t.ends_with(&format!("{PROOF_END}\r\n")));
        write_proof(&g, false).unwrap();
        assert!(!proof_test_on(&g) && has_surreal_blocks(&g) && is_readonly(&config_file(&g, "Engine")));
        take_out(&g, false).unwrap();
        assert!(raw(&g, "Engine").is_none());
        write_proof(&g, true).unwrap();
        write_proof(&g, false).unwrap();
        assert!(raw(&g, "Engine").is_none());
    }

    #[test]
    fn backups_go_back_and_old_ones_go() {
        let _t = test_data();
        let g = game();
        assert_eq!(make_backup(&g).unwrap(), "");
        put_file(&g, "Engine", b"[A]\nx=1\n");
        write_entries(&g, true, &some_entries()).unwrap();
        let all = |g: &Game| read_backup(g, &list_backups(g)[0], &backup_files(g));
        let with_lines = raw(&g, "DeviceProfiles");
        let stamp = make_backup(&g).unwrap();
        assert_eq!(list_backups(&g)[0], stamp);
        take_out(&g, true).unwrap();
        write_backup(&g, read_backup(&g, &stamp, &backup_files(&g)).unwrap()).unwrap();
        assert!(raw(&g, "DeviceProfiles") == with_lines && has_surreal_blocks(&g));
        take_out(&g, true).unwrap();
        assert!(raw(&g, "DeviceProfiles").is_none() && raw(&g, "Engine").unwrap() == b"[A]\nx=1\n");
        // Only Surreal's own folders are cleaned up, and never the newest.
        mkdirs(&(backups_dir(&g) + "2 my own copies"));
        for i in 0..20 {
            mkdirs(&format!("{}21{i:02}0101-000000", backups_dir(&g)));
        }
        let stamp = make_backup(&g).unwrap();
        assert!(list_backups(&g).len() == 15 && list_backups(&g).contains(&stamp));
        assert!(is_dir(&(backups_dir(&g) + "2 my own copies")));
        assert_eq!(all(&g).unwrap_err(), "That backup is gone.");
        for bad in ["", "..", "20010101-000000", "20010101-000000\\..\\x"] {
            assert!(read_backup(&g, bad, &backup_files(&g)).is_err());
        }
    }

    #[test]
    fn a_unity_backup_brings_its_record_back() {
        let _t = test_data();
        let g = Game { engine: Engine::Unity, ..game() };
        let boot = format!("{}boot.config", g.config_dir);
        let (files, record) = ([("boot.config".to_string(), boot.clone())], game_file(&g, ".orig.txt"));
        assert!(write_file(&boot, b"a=1\n") && write_file(&record, b"record"));
        let stamp = back_up(&g, &files).unwrap();
        assert!(write_file(&boot, b"") && delete_file(&record));
        write_backup(&g, read_backup(&g, &stamp, &files).unwrap()).unwrap();
        assert!(read_file(&boot).unwrap() == b"a=1\n" && read_file(&record).unwrap() == b"record");
    }

    #[test]
    fn stamps() {
        assert!(stamp_parts("20261121-221409-10") > stamp_parts("20261121-221409-2"));
        assert!(stamp_parts("20261121-221409-2") > stamp_parts("20261121-221409"));
        for bad in ["", "2", "20261121-22140", "20261121-221409-", "20261121-221409-x", "2026112\u{e9}-221409"] {
            assert_eq!(stamp_parts(bad), None);
        }
    }

    #[test]
    fn the_normal_version_is_recognized() {
        let _t = test_data();
        let g = game();
        let ours = [MARK_BEGIN, MARK_END, PROOF_BEGIN, PROOF_END, LINE_OFF, MINE_OFF].map(|m| format!("{m}r.X=1"));
        assert!(!ours.iter().any(|l| is_normal_line(l)));
        for m in NORMAL_MARKS {
            assert!(is_normal_line(&format!(" {m}x")));
            // Its lines are left alone.
            let text = format!("[A]\n{m}r.X=1\nr.X=2\n; <<< Surreal\n");
            put_file(&g, "Scalability", text.as_bytes());
            assert!(normal_version_here(&g).unwrap().contains("press Restore"));
            write_proof(&g, true).unwrap();
            take_out(&g, true).unwrap();
            assert_eq!(raw(&g, "Scalability").unwrap(), text.as_bytes());
        }
        put_file(&g, "Scalability", b"[A]\nx=; >>> Surreal (\n");
        assert!(normal_version_here(&g).is_none());
        for dir in ["ue4ss\\Mods\\", "Mods\\"] {
            let p = format!("{}{dir}{NORMAL_MOD}", g.bin_dir);
            mkdirs(&p);
            assert!(normal_version_in(&g, &[]).is_some());
            delete_tree(&p);
        }
        mkdirs(&format!("{}Mods\\{MOD}", g.bin_dir));
        assert!(normal_version_here(&g).is_none());
        // Any other game file.
        let boot = format!("{}boot.config", data_dir());
        assert!(write_file(&boot, b"a=1\n;Surreal-off: b=1\n"));
        assert!(normal_version_in(&g, &[("boot.config".into(), boot)]).is_some());
    }

    #[test]
    fn another_settings_folder_gets_the_lines_out_of_the_first() {
        let _t = test_data();
        let old = game();
        put_file(&old, "Engine", b"[SystemSettings]\nr.FilmGrain=1\n");
        write_entries(&old, true, &some_entries()).unwrap();
        ini_write(&game_file(&old, ".ini"), "Game", "ConfigDir", Some(&old.config_dir));
        let g = Game { config_dir: format!("{}Game\\Other\\", data_dir()), ..old.clone() };
        leave_old_folder(&g).unwrap();
        assert_eq!(list_files(&old.config_dir, "*"), ["Engine.ini"]);
        assert_eq!(raw(&old, "Engine").unwrap(), b"[SystemSettings]\nr.FilmGrain=1\n");
        assert_eq!(list_backups(&old).len(), 2);
        leave_old_folder(&g).unwrap();
        assert_eq!(list_backups(&old).len(), 2);
    }

    #[test]
    fn a_backup_goes_only_into_its_own_folder() {
        let _t = test_data();
        let old = game();
        put_file(&old, "Engine", b"[A]\nx=1\n");
        let stamp = make_backup(&old).unwrap();
        let g = Game { config_dir: format!("{}Game\\Other\\", data_dir()), ..old.clone() };
        put_file(&g, "Engine", b"[A]\nx=2\n");
        let e = restore_backup(&g, &stamp).unwrap_err();
        assert!(e.contains(&no_slash(&old.config_dir)), "{e}");
        assert_eq!(raw(&g, "Engine").unwrap(), b"[A]\nx=2\n");
        put_file(&old, "Engine", b"[A]\nx=3\n");
        restore_backup(&old, &stamp).unwrap();
        assert_eq!(raw(&old, "Engine").unwrap(), b"[A]\nx=1\n");
    }

    #[test]
    fn no_settings_folder_means_no_files() {
        let g = Game::new();
        assert!(backup_files(&g).is_empty() && !has_surreal_blocks(&g) && normal_version_here(&g).is_none());
        assert_eq!(make_backup(&g).unwrap(), "");
    }
}
