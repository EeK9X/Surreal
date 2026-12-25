//! My setup (Unreal games): the user's own lines, written by hand or by other tools.
//!
//! They are copied out of the game's settings files into Data\Games\<id>.mysetup.<File>.ini, with Surreal's blocks left
//! out. Saving only reads the game's files. "Game's own" switches those lines off with a comment prefix (kept in the
//! file); "My setup" writes the copy back byte for byte. Mod files (DLLs, paks) are never touched.
use std::collections::HashMap;

use crate::apply::*;
use crate::base::*;
use crate::catalog::{TWEAKS, build_entries, parse_lines, tweak, tweak_for_game};
use crate::games::game_running;
use crate::types::*;

const UNREAL_ONLY: &str = "My setup works with Unreal Engine games.";

fn copy_path(g: &Game, file: &str) -> String {
    game_file(g, &format!(".mysetup.{file}.ini"))
}
fn previous_path(g: &Game, file: &str) -> String {
    game_file(g, &format!(".mysetup-previous.{file}.ini"))
}
/// The user's file, without anything of Surreal's.
fn users_file(g: &Game, file: &str) -> Result<Doc, String> {
    let mut d = Doc::load(&config_file(g, file))?;
    d.without_surreal();
    d.switch_on(MINE_OFF);
    Ok(d)
}
/// An active key=value line. [Core.System] (paths the engine writes itself) is left out.
fn my_line(file: &str, sec: &str, line: &str) -> Option<MyLine> {
    let t = trim(line);
    if sec.is_empty() || ieq(sec, "Core.System") || t.starts_with([';', '#', '[']) || t.starts_with("//") {
        return None;
    }
    let (k, v) = t.split_once('=')?;
    let (key, value) = (trim(k).to_string(), trim(v).to_string());
    (!key.is_empty()).then(|| MyLine { file: file.into(), section: sec.into(), key, value })
}
fn my_lines<'a>(file: &'a str, d: &'a Doc) -> impl Iterator<Item = MyLine> + 'a {
    d.with_sections().filter_map(move |(sec, t)| my_line(file, sec, t))
}
fn sig(l: &MyLine) -> [String; 4] {
    [&l.file, &l.section, &l.key, &l.value].map(|s| lower(s))
}

pub fn mysetup_load(g: &Game) -> MySetup {
    let when = Ini::load(&game_file(g, ".ini")).u64("MySetup", "When");
    let mut m = MySetup { have: when != 0, when, ..MySetup::default() };
    for f in FILES.iter().filter(|_| m.have) {
        if let Ok(d) = Doc::load(&copy_path(g, f))
            && d.existed
        {
            m.files.push(f.to_string());
            m.lines.extend(my_lines(f, &d));
        }
    }
    m
}
/// The user's lines in the game's files now (Surreal's left out).
pub fn mysetup_lines_now(g: &Game) -> Vec<MyLine> {
    if !g.unreal() || g.config_dir.is_empty() {
        return Vec::new();
    }
    FILES.iter().flat_map(|f| users_file(g, f).map_or(Vec::new(), |d| my_lines(f, &d).collect())).collect()
}
/// Reads only; the previous copy is kept as .mysetup-previous. Number of lines.
pub fn mysetup_save(g: &Game) -> Result<usize, String> {
    if !g.unreal() {
        return Err(UNREAL_ONLY.into());
    }
    if g.config_dir.is_empty() {
        return Err("Start the game once so it creates its settings files.".into());
    }
    // Its lines would become part of the user's.
    refuse_normal(g)?;
    let (mut copies, mut previous) = (Vec::new(), Vec::new());
    let mut count = 0;
    for f in FILES {
        let d = users_file(g, f)?;
        count += my_lines(f, &d).count();
        let old = read_existing(&copy_path(g, f))?;
        copies.push(Change::new(copy_path(g, f), (!d.blank()).then(|| d.bytes())));
        previous.push(Change::new(previous_path(g, f), old));
    }
    let mut rec = load_record(g)?;
    let old = rec.get("MySetup", "When").to_string();
    // Saving the same again must not push out the previous copy.
    if !old.is_empty() && copies.iter().zip(&previous).any(|(c, p)| c.new != p.new) {
        rec.set("MySetup", "PreviousWhen", Some(&old));
    } else {
        previous.clear();
    }
    rec.set("MySetup", "When", Some(&now_ft().to_string()));
    previous.extend(copies);
    previous.push(Change::record(g, &rec));
    commit(&previous)?;
    log_line(&format!("My setup saved for {}: {count} lines", g.name));
    Ok(count)
}
/// Swaps the saved copy with the previous one, so putting back can be undone the same way.
pub fn mysetup_put_back_previous(g: &Game) -> Result<(), String> {
    let mut rec = load_record(g)?;
    let [now, previous] = ["When", "PreviousWhen"].map(|k| rec.get("MySetup", k).to_string());
    if previous.is_empty() {
        return Err("There's no previous copy.".into());
    }
    let mut changes = Vec::new();
    for f in FILES {
        let (a, b) = (copy_path(g, f), previous_path(g, f));
        let (old_a, old_b) = (read_existing(&a)?, read_existing(&b)?);
        changes.extend([Change::new(a, old_b), Change::new(b, old_a)]);
    }
    rec.set("MySetup", "When", Some(&previous));
    rec.set("MySetup", "PreviousWhen", Some(&now).filter(|n| !n.is_empty()).map(String::as_str));
    changes.push(Change::record(g, &rec));
    commit(&changes)
}
pub fn mysetup_state(g: &Game, m: &MySetup) -> MyState {
    let mut s = MyState::default();
    if !g.unreal() || g.config_dir.is_empty() {
        return s;
    }
    for d in FILES.iter().filter_map(|f| Doc::load(&config_file(g, f)).ok()) {
        s.surreal |= d.has(MARK_BEGIN);
        s.mine_off |= d.texts().any(|t| starts_with_i(t, MINE_OFF));
    }
    if m.have {
        let sorted = |lines: &[MyLine]| {
            let mut v: Vec<_> = lines.iter().map(sig).collect();
            v.sort();
            v
        };
        s.matches = sorted(&m.lines) == sorted(&mysetup_lines_now(g));
    }
    s
}
/// Switched-off lines back on (restore, uninstall). True: there were some.
#[cfg(test)]
pub fn mysetup_turn_on(g: &Game) -> bool {
    if !g.unreal() || g.config_dir.is_empty() {
        return false;
    }
    let mut changes = Vec::new();
    for f in FILES {
        let path = config_file(g, f);
        if let Ok(mut d) = Doc::load(&path)
            && d.switch_on(MINE_OFF)
        {
            changes.push(Change::new(path, Some(d.bytes())));
        }
    }
    !changes.is_empty() && make_backup(g).and_then(|_| commit(&changes)).is_ok()
}
/// mine: the saved copy back; else the saved lines switched off. Run after restore_game.
pub fn mysetup_use(g: &Game, mine: bool) -> Result<(), String> {
    if !g.unreal() || g.config_dir.is_empty() {
        return Err(UNREAL_ONLY.into());
    }
    if game_running(g) {
        return Err(CLOSE_FIRST.into());
    }
    switch(g, mine)
}
fn switch(g: &Game, mine: bool) -> Result<(), String> {
    refuse_normal(g)?;
    let m = mysetup_load(g);
    if !m.have {
        return Err("Save My setup first.".into());
    }
    let changes = if mine { all_mine(g)? } else { none_of_mine(g, &m)? };
    make_backup(g)?;
    commit(&changes)?;
    log_line(&format!("My setup {} for {}", if mine { "put back" } else { "switched off" }, g.name));
    Ok(())
}
fn all_mine(g: &Game) -> Result<Vec<Change>, String> {
    let mut changes = Vec::new();
    for f in FILES {
        let path = config_file(g, f);
        if let Some(saved) = read_existing(&copy_path(g, f))? {
            changes.push(Change::new(path, Some(saved)));
            continue;
        }
        let mut d = Doc::load(&path)?;
        if d.switch_on(MINE_OFF) {
            changes.push(Change::new(path, Some(d.bytes())));
        }
    }
    Ok(changes)
}
/// Every saved line that is still in the files; the game's own later lines stay.
fn none_of_mine(g: &Game, m: &MySetup) -> Result<Vec<Change>, String> {
    let mut saved: HashMap<[String; 4], usize> = HashMap::new();
    for l in &m.lines {
        *saved.entry(sig(l)).or_default() += 1;
    }
    let mut changes = Vec::new();
    for f in FILES {
        let path = config_file(g, f);
        let mut d = Doc::load(&path)?;
        let hit = |sec: &str, t: &str| {
            let left = my_line(f, sec, t).and_then(|l| saved.get_mut(&sig(&l))).filter(|n| **n > 0);
            left.map(|n| *n -= 1).is_some()
        };
        if d.switch_off(MINE_OFF, hit) {
            changes.push(Change::new(path, Some(d.bytes())));
        }
    }
    Ok(changes)
}

// ---- compare: the saved lines against what Surreal's selected settings would write ----

/// `s`: Surreal's settings to compare with.
pub fn mysetup_compare(g: &Game, m: &MySetup, s: &Selection, c: &Caps) -> Vec<CmpRow> {
    // Keys Surreal knows, from every choice in the catalog.
    let mut known: HashMap<String, &'static Tweak> = HashMap::new();
    for t in TWEAKS.iter().filter(|t| tweak_for_game(t, g)) {
        for ch in t.choices.iter().skip(1).filter(|ch| !ch.lines.is_empty()) {
            let mut es = Vec::new();
            parse_lines(ch.lines, g, t.id, &mut es);
            for e in es {
                known.entry(lower(&e.key)).or_insert(t);
            }
        }
    }
    let mut rows = compare(&m.lines, &build_entries(g, s, c).0);
    for r in &mut rows {
        if let Some(t) = tweak(&r.tweak).or_else(|| known.get(&lower(&r.key)).copied()) {
            r.title = t.title.into();
            r.def = t.choices.first().map_or("", |c| c.label).into();
            if r.tweak.is_empty() {
                r.tweak = t.id.into();
            }
        }
    }
    rows
}
fn compare(lines: &[MyLine], entries: &[Entry]) -> Vec<CmpRow> {
    let mut left: Vec<Option<&Entry>> = entries.iter().map(Some).collect();
    let mut rows = Vec::new();
    for l in lines {
        let mut r = CmpRow {
            kind: CmpKind::Mine,
            file: l.file.clone(),
            section: l.section.clone(),
            key: l.key.clone(),
            mine: l.value.clone(),
            cvar: is_cvar_section(&l.section),
            ..CmpRow::default()
        };
        // +CVars=r.X=1 is a console variable too.
        if ieq(&l.file, "DeviceProfiles")
            && ieq(&l.key, "+CVars")
            && let Some((k, v)) = l.value.split_once('=')
        {
            (r.key, r.mine, r.cvar) = (trim(k).into(), trim(v).into(), true);
        }
        let same = |e: &Entry| {
            ieq(&e.key, &r.key)
                && if r.cvar {
                    e.cvar || is_cvar_section(&e.section)
                } else {
                    ieq(&e.file, &l.file) && ieq(&e.section, &l.section)
                }
        };
        // Lines that add to a list have nothing to compare with.
        let list = r.key.starts_with(['+', '-', '!', '.']);
        let found = left.iter_mut().find(|e| !list && e.is_some_and(same)).and_then(Option::take);
        if let Some(e) = found {
            (r.rec, r.tweak) = (e.value.clone(), e.tweak.clone());
            r.kind = if same_value(&r.mine, &r.rec) { CmpKind::Same } else { CmpKind::Diff };
        }
        rows.push(r);
    }
    rows.extend(left.into_iter().flatten().map(|e| CmpRow {
        kind: CmpKind::Rec,
        file: e.file.clone(),
        section: e.section.clone(),
        key: e.key.clone(),
        rec: e.value.clone(),
        tweak: e.tweak.clone(),
        cvar: e.cvar,
        ..CmpRow::default()
    }));
    rows.sort_by_key(|r| r.kind as u8);
    rows
}
/// The row's own value as an Advanced line.
pub fn mysetup_custom_line(r: &CmpRow) -> String {
    if r.cvar {
        return format!("{}={}", r.key, r.mine);
    }
    format!("[{}:{}] {}={}", r.file, r.section, r.key, r.mine)
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::apply::tests::{entry, game, put_file, raw};

    const ENGINE: &[u8] = b"[Core.System]\r\nPaths=../../../Engine/Content\r\n\r\n[SystemSettings]\r\nr.FilmGrain=1\r\nr.Foliage.LODDistanceScale=3\r\nr.FilmGrain=1\r\n";
    /// Its own line ends, blank lines and a letter of the PC's code page.
    const ODD: &[u8] = b"stray=1\n[FoliageQuality@3]\ncaf\xe9=1.5\n\n\n// x=1\n\n";

    #[test]
    fn save_switch_off_and_back_byte_for_byte() {
        let _t = test_data();
        let g = game();
        put_file(&g, "Engine", ENGINE);
        put_file(&g, "Scalability", ODD);
        assert_eq!(switch(&g, true).unwrap_err(), "Save My setup first.");
        assert_eq!(mysetup_save(&g), Ok(4));
        assert!(raw(&g, "Engine").unwrap() == ENGINE && raw(&g, "Scalability").unwrap() == ODD);
        let m = mysetup_load(&g);
        assert!(m.have && m.files == ["Engine", "Scalability"] && m.lines == mysetup_lines_now(&g));
        assert_eq!(mysetup_state(&g, &m), MyState { surreal: false, mine_off: false, matches: true });

        switch(&g, false).unwrap();
        let t = read_text(&config_file(&g, "Engine"));
        assert_eq!(t.matches(MINE_OFF).count(), 3);
        assert!(
            t.contains("\r\nPaths=")
                && read_text(&config_file(&g, "Scalability")).contains("\n;SurrealRust-mine-off: caf")
        );
        let s = mysetup_state(&g, &m);
        assert!(s.mine_off && s.matches && list_backups(&g).len() == 1);
        assert!(mysetup_turn_on(&g) && !mysetup_turn_on(&g));
        assert!(raw(&g, "Engine").unwrap() == ENGINE && raw(&g, "Scalability").unwrap() == ODD);

        switch(&g, false).unwrap();
        put_file(&g, "Engine", b"[Game]\nwrote=this\n");
        switch(&g, true).unwrap();
        assert!(raw(&g, "Engine").unwrap() == ENGINE && raw(&g, "Scalability").unwrap() == ODD);
    }

    #[test]
    fn the_games_later_lines_stay_on() {
        let _t = test_data();
        let g = game();
        put_file(&g, "Engine", b"[A]\nx=1\n");
        mysetup_save(&g).unwrap();
        put_file(&g, "Engine", b"[A]\nx=1\nx=1\nnew=2\n");
        assert!(!mysetup_state(&g, &mysetup_load(&g)).matches);
        switch(&g, false).unwrap();
        assert_eq!(raw(&g, "Engine").unwrap(), format!("[A]\n{MINE_OFF}x=1\nx=1\nnew=2\n").as_bytes());
    }

    #[test]
    fn surreals_lines_are_not_the_users() {
        let _t = test_data();
        let g = game();
        let with = format!("[A]\nx=1\n{LINE_OFF}y=2\n{MINE_OFF}z=3\n{MARK_BEGIN}\ny=5\n{MARK_END}\n");
        put_file(&g, "Engine", with.as_bytes());
        put_file(&g, "Game", format!("{MARK_BEGIN}\n[B]\nq=5\n{MARK_END}\n").as_bytes());
        assert_eq!(mysetup_save(&g), Ok(3));
        assert_eq!(read_text(&copy_path(&g, "Engine")), "[A]\nx=1\ny=2\nz=3\n");
        assert!(!exists(&copy_path(&g, "Game")) && raw(&g, "Engine").unwrap() == with.as_bytes());
        // The normal version's lines would become the user's.
        put_file(&g, "Input", b"; >>> Surreal (managed)\n");
        assert!(mysetup_save(&g).is_err() && switch(&g, true).is_err());
    }

    #[test]
    fn previous_copy_swaps_and_survives_saving_twice() {
        let _t = test_data();
        let g = game();
        assert_eq!(mysetup_put_back_previous(&g).unwrap_err(), "There's no previous copy.");
        put_file(&g, "Engine", b"[A]\nx=1\n");
        mysetup_save(&g).unwrap();
        put_file(&g, "Engine", b"[A]\nx=2\n");
        delete_file(&config_file(&g, "Input"));
        mysetup_save(&g).unwrap();
        mysetup_save(&g).unwrap();
        for want in ["1", "2", "1"] {
            mysetup_put_back_previous(&g).unwrap();
            assert_eq!(mysetup_load(&g).lines[0].value, want);
        }
        // A copy that can't be written changes nothing.
        put_file(&g, "Game", b"[B]\ny=1\n");
        mkdirs(&(copy_path(&g, "Game") + ".surreal-tmp"));
        assert!(mysetup_save(&g).is_err());
        assert_eq!(mysetup_load(&g).lines.len(), 1);
        mysetup_put_back_previous(&g).unwrap();
        assert_eq!(mysetup_load(&g).lines[0].value, "2");
    }

    #[test]
    fn my_setup_is_for_unreal_games_with_a_folder() {
        let unity = Game { engine: Engine::Unity, ..Game::new() };
        assert_eq!(mysetup_save(&unity).unwrap_err(), UNREAL_ONLY);
        assert!(mysetup_save(&Game::new()).is_err() && mysetup_use(&Game::new(), true).is_err());
        assert!(!mysetup_turn_on(&Game::new()) && mysetup_lines_now(&unity).is_empty());
    }

    #[test]
    fn compared_with_surreals_settings() {
        let my = |file: &str, sec: &str, line: &str| my_line(file, sec, line).unwrap();
        let lines = [
            my("Engine", "SystemSettings", "r.FilmGrain=1"),
            my("Engine", "ConsoleVariables", "r.Same = True"),
            my("Engine", "SystemSettings", "grass.CullDistanceScale=2"),
            my("DeviceProfiles", "Windows DeviceProfile", "+CVars=r.Dp=1"),
            my("Scalability", "FoliageQuality@3", "foliage.DensityScale=1.5"),
        ];
        let e = [
            entry("Engine", "SystemSettings", "r.filmgrain", "0"),
            entry("Engine", "SystemSettings", "r.Same", "1.0"),
            entry("Engine", "SystemSettings", "r.New", "4"),
            entry("Engine", "SystemSettings", "r.Dp", "2"),
            entry("Engine", "SystemSettings", "foliage.DensityScale", "1.5"),
        ];
        let rows = compare(&lines, &e);
        let got: Vec<_> = rows.iter().map(|r| (r.kind, r.key.as_str(), r.mine.as_str(), r.rec.as_str())).collect();
        use CmpKind::*;
        assert_eq!(
            got,
            [
                (Diff, "r.FilmGrain", "1", "0"),
                (Diff, "r.Dp", "1", "2"),
                (Mine, "grass.CullDistanceScale", "2", ""),
                (Mine, "foliage.DensityScale", "1.5", ""),
                (Rec, "r.New", "", "4"),
                (Rec, "foliage.DensityScale", "", "1.5"),
                (Same, "r.Same", "True", "1.0"),
            ]
        );
        assert_eq!(mysetup_custom_line(&rows[1]), "r.Dp=1");
        assert_eq!(mysetup_custom_line(&rows[3]), "[Scalability:FoliageQuality@3] foliage.DensityScale=1.5");
    }
}
