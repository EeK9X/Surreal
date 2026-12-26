//! What the game really used: from the in-game check, a UUU dump or the game's log. Port of the last part of
//! src/apply.cpp.
use std::collections::HashMap;
use std::fs::File;
use std::io::Read;

use crate::apply::*;
use crate::base::*;
use crate::engines::{other_intact, other_report};
use crate::live::live_report_path;
use crate::tools::load_uuu_dump;
use crate::types::*;

/// The start of a text file: logs can be very large, and what Surreal needs is near the top.
fn read_start(path: &str, max: u64) -> String {
    let mut raw = Vec::new();
    // What was read before an error still counts.
    _ = File::open(path).and_then(|f| f.take(max).read_to_end(&mut raw));
    decode_text(&raw).0
}
/// "1", "1.0" and "True" are the same.
pub(crate) fn same_value(a: &str, b: &str) -> bool {
    match (to_num(a), to_num(b)) {
        (Some(x), Some(y)) => (x - y).abs() < 1e-3 * x.abs().max(1.0),
        _ => ieq(trim(a), trim(b)),
    }
}
/// Surreal's lines are still in Engine.ini.
pub fn ini_block_intact(g: &Game) -> bool {
    if !g.unreal() {
        return other_intact(g);
    }
    let rec = Ini::load(&game_file(g, ".ini"));
    if rec.get("Applied", "Engine") == "0" {
        return true;
    }
    match Doc::load(&config_file(g, "Engine")) {
        Ok(d) if !d.existed => rec.get("Applied", "Signature").is_empty(),
        Ok(d) => d.has(MARK_BEGIN) && d.texts().any(|t| ieq(trim(t), MARK_END)),
        // In use by another program: nothing says that the lines are gone.
        Err(_) => true,
    }
}
/// Path, empty if none.
pub fn latest_game_log(g: &Game) -> String {
    if g.saved_dir.is_empty() {
        return String::new();
    }
    let dir = format!("{}Logs\\", g.saved_dir);
    let mut names = list_files(&dir, "*.log");
    names.retain(|f| !wild("*-backup-*", f) && !wild("UE4SS*", f));
    names.into_iter().map(|f| dir.clone() + &f).max_by_key(|p| file_time(p)).unwrap_or_default()
}
fn count(r: &mut Report) {
    let n = |of: &[VStat]| r.rows.iter().filter(|row| of.contains(&row.stat)).count();
    r.confirmed = n(&[VStat::Confirmed, VStat::SetNoReadback]);
    r.overridden = n(&[VStat::Overridden, VStat::StartupMismatch]);
    r.absent = n(&[VStat::Absent]);
    r.unchecked = n(&[VStat::NotChecked]);
}
fn rows(wanted: &[Entry]) -> Vec<VRow> {
    let row = |e: &Entry| VRow {
        name: e.key.clone(),
        wanted: e.value.clone(),
        tweak: e.tweak.clone(),
        note: if e.cvar { String::new() } else { format!("Read from {}.ini at startup", e.file) },
        ..VRow::default()
    };
    wanted.iter().filter(|e| !ieq(&e.file, "DeviceProfiles")).map(row).collect()
}
pub(crate) fn from_live(text: &str, wanted: &[Entry]) -> Option<Report> {
    let mut r = Report::default();
    let mut got = HashMap::new();
    for l in split_lines(text) {
        match l.split('\t').collect::<Vec<_>>()[..] {
            ["E", version, ..] => r.engine = version.into(),
            ["R", name, _, value, state, ..] => _ = got.insert(lower(name), (value.to_string(), state.to_string())),
            _ => {}
        }
    }
    if got.is_empty() {
        return None;
    }
    (r.have, r.source, r.rows) = (true, "the in-game check".into(), rows(wanted));
    for row in &mut r.rows {
        let Some((value, state)) = got.get(&lower(&row.name)) else { continue };
        row.got = value.clone();
        let (stat, note) = match state.as_str() {
            "ok" => (VStat::Confirmed, None),
            "reasserted" => (VStat::Confirmed, Some("The game changed it; Live mode set it back")),
            "startup" => {
                (VStat::StartupMismatch, Some("Only read at startup; the game started with a different value"))
            }
            "absent" => (VStat::Absent, Some("This game doesn't have this setting")),
            "noread" => (VStat::SetNoReadback, Some("Set; this engine version can't read values back")),
            _ => (VStat::Overridden, None),
        };
        row.stat = stat;
        if let Some(n) = note {
            row.note = n.into();
        }
    }
    count(&mut r);
    Some(r)
}
/// Setting CVar [[r.X:1]]
fn cvar_set(line: &str) -> Option<(&str, &str)> {
    line.split_once("Setting CVar [[")?.1.split_once("]]")?.0.split_once(':')
}
/// Setting the console variable 'r.X' with 'SetBySystemSettingsIni' was ignored as it is lower priority than the
/// previous 'SetByCode'. The name and what set it before, when that was the game.
fn cvar_ignored(line: &str) -> Option<(&str, &str)> {
    let (name, rest) = line.split_once("Setting the console variable '")?.1.split_once('\'')?;
    if !rest.contains("was ignored") {
        return None;
    }
    let (by, rest) = rest.split_once("with '")?.1.split_once('\'')?;
    let previous = rest.split_once("previous '")?.1.split('\'').next()?;
    let ours = |s: &str| contains_i(s, "SystemSettings") || contains_i(s, "DeviceProfile");
    (ours(by) && !ours(previous) && !contains_i(previous, "Console")).then_some((name, previous))
}
pub(crate) fn from_log(text: &str, wanted: &[Entry]) -> Option<Report> {
    let (mut set, mut ignored) = (HashMap::new(), HashMap::new());
    for l in text.lines() {
        if let Some((k, v)) = cvar_set(l) {
            set.insert(lower(k), v);
        } else if let Some((k, by)) = cvar_ignored(l) {
            ignored.insert(lower(k), by);
        }
    }
    if set.is_empty() && ignored.is_empty() {
        return None;
    }
    let mut r = Report { have: true, source: "game log".into(), rows: rows(wanted), ..Report::default() };
    for row in &mut r.rows {
        let name = lower(&row.name);
        if let Some(by) = ignored.get(&name) {
            row.stat = VStat::Overridden;
            row.note = format!("The game sets this itself ({by}). Live mode can override it.");
        } else if let Some(v) = set.get(&name) {
            row.got = v.to_string();
            row.stat = VStat::Overridden;
            if same_value(v, &row.wanted) {
                row.stat = VStat::SetNoReadback;
                row.note = "Read by the game from Engine.ini".into();
            }
        }
    }
    count(&mut r);
    Some(r)
}
/// The newest report of a file written since the last Apply.
fn fresh(path: &str, applied: u64, make: impl FnOnce(&str) -> Option<Report>) -> Option<Report> {
    let when = file_time(path);
    if when == 0 || when < applied {
        return None;
    }
    make(&read_start(path, 8 << 20)).map(|r| Report { when, ..r })
}
fn best_report(all: impl IntoIterator<Item = Report>, wanted: &[Entry]) -> Report {
    let mut best = Report::default();
    for r in all {
        if r.have && (!best.have || r.when > best.when) {
            best = r;
        }
    }
    if !best.have {
        best.rows = rows(wanted);
        count(&mut best);
    }
    best
}
pub fn load_report(g: &Game, wanted: &[Entry]) -> Report {
    if !g.unreal() {
        return other_report(g, wanted);
    }
    let applied = Ini::load(&game_file(g, ".ini")).u64("Applied", "When");
    let all = [
        fresh(&live_report_path(g), applied, |t| from_live(t, wanted)),
        Some(load_uuu_dump(g, wanted)).filter(|r| r.when >= applied),
        fresh(&latest_game_log(g), applied, |t| from_log(t, wanted)),
    ];
    let mut best = best_report(all.into_iter().flatten(), wanted);
    best.ini_intact = applied == 0 || ini_block_intact(g);
    best
}
pub(crate) fn ray_tracing(log: &str) -> Option<bool> {
    let any = |of: [&str; 2]| of.iter().any(|t| log.contains(t));
    if any(["Ray tracing is enabled", "RayTracing is enabled"]) {
        return Some(true);
    }
    any(["Ray tracing is disabled. Reason: r.RayTracing=0", "disabled by r.RayTracing"]).then_some(false)
}
/// From the game's log (when it writes one): whether it shipped with ray tracing.
pub fn caps_from_log(g: &Game, c: &mut Caps) -> bool {
    if !g.unreal() {
        return false;
    }
    let p = latest_game_log(g);
    let rt = ray_tracing(&read_start(&p, 4 << 20));
    if rt.is_some() {
        (c.rt, c.source, c.when) = (rt, "game log".into(), file_time(&p));
    }
    rt.is_some()
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::apply::tests::{entry, game, put_file};

    fn wanted() -> Vec<Entry> {
        let e = |k: &str, v: &str| entry("Engine", "SystemSettings", k, v);
        vec![
            e("r.A", "1"),
            e("r.B", "2"),
            e("r.C", "3"),
            entry("Input", "/Script/Engine.InputSettings", "bX", "False"),
            entry("DeviceProfiles", "Windows DeviceProfile", "+CVars", "r.A=1"),
        ]
    }

    #[test]
    fn values() {
        assert!(
            same_value("1", "1.0")
                && same_value("True", " 1")
                && same_value("1000", "1000.5")
                && same_value("aB", "Ab")
        );
        assert!(!same_value("1", "2") && !same_value("0", "") && !same_value("1", "x") && !same_value("0.1", "0.2"));
    }

    #[test]
    fn in_game_check() {
        let t = "T\t1\nE\t5.3\nB\t1\nR\tr.a\t1\t1\tok\r\nR\tr.B\t2\t5\tother\nR\tr.C\t3\t\tnoread\nR\tcut";
        let r = from_live(t, &wanted()).unwrap();
        assert_eq!((r.engine.as_str(), r.rows.len()), ("5.3", 4));
        assert_eq!((r.confirmed, r.overridden, r.absent, r.unchecked), (2, 1, 0, 1));
        assert_eq!((r.rows[1].got.as_str(), r.rows[3].note.as_str()), ("5", "Read from Input.ini at startup"));
        assert!(from_live("", &wanted()).is_none() && from_live("E\t5.3\nR\tr.A\t1", &wanted()).is_none());
    }

    #[test]
    fn game_log() {
        let t = "[1] Setting CVar [[r.A:1]]\nSetting CVar [[r.B:7]]\nSetting CVar [[cut:\n\
            Setting the console variable 'r.C' with 'SetBySystemSettingsIni' was ignored as it is lower priority than the previous 'SetByCode'. Value remains '1'\n\
            Setting the console variable 'r.A' with 'SetByScalability' was ignored as it is lower priority than the previous 'SetBySystemSettingsIni'\n\
            Setting the console variable 'x";
        let r = from_log(t, &wanted()).unwrap();
        let stats: Vec<_> = r.rows.iter().map(|r| r.stat).collect();
        assert_eq!(stats, [VStat::SetNoReadback, VStat::Overridden, VStat::Overridden, VStat::NotChecked]);
        assert_eq!(r.rows[2].note, "The game sets this itself (SetByCode). Live mode can override it.");
        assert!(from_log("nothing here", &wanted()).is_none());
        // Cut off anywhere.
        for i in (0..t.len()).filter(|&i| t.is_char_boundary(i)) {
            _ = from_log(&t[..i], &wanted());
        }
    }

    #[test]
    fn the_newest_report_wins() {
        let at = |when: u64| Report { have: true, when, ..Report::default() };
        assert_eq!(best_report([at(3), at(9), at(5)], &wanted()).when, 9);
        let none = best_report([Report::default()], &wanted());
        assert!(!none.have && none.rows.len() == 4 && none.unchecked == 4);
    }

    #[test]
    fn logs_and_ray_tracing() {
        let _t = test_data();
        let g = game();
        let mut c = Caps::default();
        assert!(!caps_from_log(&g, &mut c) && latest_game_log(&Game::new()).is_empty());
        let log = |n: &str, t: &str| assert!(write_file(&format!("{}Logs\\{n}", g.saved_dir), t.as_bytes()));
        log("Game.log", "x\nLogRHI: Ray tracing is disabled. Reason: r.RayTracing=0\n");
        log("Game-backup-1.log", "Ray tracing is enabled");
        log("UE4SS.log", "");
        assert!(latest_game_log(&g).ends_with("\\Game.log"));
        assert!(caps_from_log(&g, &mut c) && c.rt == Some(false) && c.source == "game log" && c.when > 0);
        let p = latest_game_log(&g);
        assert_eq!(read_start(&p, 3), "x\nL");
        assert!(fresh(&p, u64::MAX, |_| Some(Report::default())).is_none());
        assert!(fresh(&p, 1, |_| Some(Report::default())).is_some_and(|r| r.when > 1));
    }

    #[test]
    fn lines_the_game_removed() {
        let _t = test_data();
        let g = game();
        let rec = game_file(&g, ".ini");
        assert!(ini_block_intact(&g));
        ini_write(&rec, "Applied", "Signature", Some("1"));
        assert!(!ini_block_intact(&g));
        put_file(&g, "Engine", format!("[A]\n{MARK_BEGIN}\nx=1\n{MARK_END}").as_bytes());
        assert!(ini_block_intact(&g));
        put_file(&g, "Engine", format!("[A]\n{MARK_BEGIN}\nx=1\n").as_bytes());
        assert!(!ini_block_intact(&g));
        // Nothing of Surreal's was meant to be in this file.
        ini_write(&rec, "Applied", "Engine", Some("0"));
        assert!(ini_block_intact(&g));
    }
}
