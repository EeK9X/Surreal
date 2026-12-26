//! The command line for tests and scripts: does one thing without a window and writes plain lines to the file given
//! with `--out` (or to the console that started it). Exit code 0: it worked.
use std::cell::RefCell;
use std::fs::File;
use std::io::Write;

use crate::app::INFO;
use crate::apply::*;
use crate::base::*;
use crate::catalog::*;
use crate::engines::*;
use crate::games::*;
use crate::live::live_install;
use crate::measure::*;
use crate::state::{self, Current, Setup};
use crate::tools::*;
use crate::types::*;

struct Cli<'a> {
    args: &'a [String],
    out: RefCell<Option<File>>,
}
/// Exit code, or an error text that becomes an "error ..." line and exit code 1.
type Outcome = Result<i32, String>;

/// None: nothing for the command line, open the window.
pub fn run(args: &[String]) -> Option<i32> {
    let mut cli = Cli { args, out: RefCell::new(None) };
    let has = |a: &String| a.starts_with("--") && a != "--data";
    // The shared start asks the uninstall question. The window always uses the Data folder next to the exe.
    if !args.iter().any(has) || cli.flag("--uninstall") {
        return None;
    }
    let own_folder = cli.text("--data").is_empty();
    if !own_folder {
        set_data_dir(&full_path(cli.text("--data")));
    }
    cli.out = RefCell::new(Some(cli.text("--out")).filter(|p| !p.is_empty()).and_then(|p| File::create(p).ok()));
    if own_folder && let Err(e) = take_data() {
        cli.say(format!("error {e}"));
        return Some(1);
    }
    if !mkdirs(data_dir()) {
        cli.say(format!("error can't write to {}", data_dir()));
        return Some(1);
    }
    log_line(&format!("Surreal {VERSION} started: command line"));
    Some(cli.work().unwrap_or_else(|e| {
        cli.say(format!("error {e}"));
        1
    }))
}

/// The window's own check for the Data folder next to the exe (`appkit::portable`): one without this version's note
/// belongs to the normal Surreal or another program. The note goes into a new one, and the first window still asks its
/// questions.
fn take_data() -> Result<(), String> {
    const NOTE: &str = "about this folder.txt";
    let (dir, own) = (data_dir(), format!("Settings and data of {}. Uninstall in the app removes them.", INFO.id));
    let note = dir.to_string() + NOTE;
    if read_text(&note).contains(&own) {
        return Ok(());
    }
    if !(list_files(dir, "*").is_empty() && list_dirs(dir, "*").is_empty()) {
        return Err(format!("{dir} belongs to another program. Move Surreal-Rust.exe to a folder of its own"));
    }
    let text = format!("{own}\r\nThe questions of the first start are still to come.\r\n");
    if write_file(&note, text.as_bytes()) { Ok(()) } else { Err(format!("can't write to {dir}")) }
}

impl Cli<'_> {
    fn flag(&self, name: &str) -> bool {
        self.args.iter().any(|a| a == name)
    }
    /// What comes after a switch.
    fn get(&self, name: &str) -> Option<&str> {
        self.args.windows(2).find(|w| w[0] == name).map(|w| w[1].as_str())
    }
    /// Empty when the switch isn't there.
    fn text(&self, name: &str) -> &str {
        self.get(name).unwrap_or("")
    }
    /// Written at once, so a crash still leaves what came before.
    fn say(&self, line: impl AsRef<str>) {
        let line = format!("{}\n", line.as_ref());
        _ = match self.out.borrow_mut().as_mut() {
            Some(f) => f.write_all(line.as_bytes()),
            None => std::io::stdout().write_all(line.as_bytes()),
        };
    }

    fn work(&self) -> Outcome {
        if !self.text("--add").is_empty() {
            self.add(self.text("--add"))?;
            if !self.flag("--list") && self.text("--apply").is_empty() && self.text("--entries").is_empty() {
                return Ok(0);
            }
        }
        let mut games = scan_games(&|_| {});
        if self.flag("--list") {
            games.iter().for_each(|g| self.say(list_line(g)));
            return Ok(0);
        }
        let game = |switch: &str| {
            let key = self.text(switch);
            find_game(&games, key).ok_or_else(|| format!("no game {key}"))
        };
        let pick = |switch: &str| game(switch).map(|i| games[i].clone());
        let select = |switch: &str| pick(switch).map(state::load);
        let commands = [
            "--caps",
            "--entries",
            "--apply",
            "--restore",
            "--my-save",
            "--my-use",
            "--my-state",
            "--my-add",
            "--restore-backup",
            "--find-config",
            "--proof",
            "--report",
            "--engine",
            "--ishimura-switch",
            "--rebuild-cache",
            "--analyze",
            "--scs-command",
            "--upscalers",
            "--gamesettings",
        ];
        let command = commands.into_iter().find(|c| !self.text(c).is_empty()).unwrap_or_default();
        match command {
            "--caps" => self.caps(&pick("--game")?),
            "--entries" => self.entries(select(command)?),
            "--apply" => self.apply(select(command)?),
            "--restore" => {
                let text = state::restore(&mut select(command)?)?;
                self.done(format!("restored {}", one_line(&text)))
            }
            "--my-save" => self.done(format!("saved {}", state::mysetup_save(&mut select(command)?)?)),
            "--my-use" => self.my_use(select(command)?),
            "--my-state" => self.my_state(&select(command)?),
            "--my-add" => {
                let (mut c, key) = (select(command)?, self.text("--key"));
                let rows: Vec<_> = c.compare.iter().filter(|r| key == "*" || ieq(&r.key, key)).cloned().collect();
                state::mysetup_add(&mut c, &rows)?;
                self.done(format!("custom {}", one_line(&c.target.custom)))
            }
            "--restore-backup" => {
                let mut c = select(command)?;
                let newest = c.backups.first().map_or("", String::as_str);
                let stamp = self.get("--stamp").unwrap_or(newest).to_string();
                if stamp.is_empty() {
                    return Err("no backups".into());
                }
                state::put_back_backup(&mut c, &stamp)?;
                self.done(format!("backup restored {stamp}"))
            }
            "--find-config" => {
                // "Start and find it" for one game with another one selected.
                let (i, j) = (game(command)?, game("--selected")?);
                state::load(games[j].clone());
                const MINUTE: u64 = 600_000_000;
                if let Some(d) = find_config_written_since(&games[i], now_ft() - MINUTE) {
                    state::use_config_folder(&mut games[i], &d);
                }
                self.done(format!("folder {}|{}", games[i].config_dir, games[j].config_dir))
            }
            "--proof" => {
                let mut c = select("--game")?;
                match self.text(command) {
                    "on" => state::proof_start(&mut c)?,
                    _ => _ = state::proof_end(&mut c, None)?,
                }
                self.done(format!("proof {}", self.text(command)))
            }
            "--report" => self.report(&select(command)?),
            "--engine" => self.engine(&select(command)?),
            "--ishimura-switch" => {
                let mut c = select(command)?;
                state::switch_ishimura(&mut c)?;
                self.done(format!("switched {}", c.ishimura.loader))
            }
            "--rebuild-cache" => {
                let mut c = select(command)?;
                if self.text("--undo") == "1" {
                    state::restore_cache(&mut c)?;
                    return self.done("cache restored");
                }
                state::rebuild_cache(&mut c)?;
                self.done("cache moved")
            }
            "--analyze" => self.analyze(&games),
            // What "Compile shaders now" would run for a game.
            "--scs-command" => self.done(scs_command(&pick(command)?, "scskiller.exe")),
            "--upscalers" => {
                for u in game_upscalers(&pick(command)?, false) {
                    self.say(format!("{}|{}|{}", u.what, u.file, u.version));
                }
                self.done(format!("gpu {}{}", gpu().1, if nvidia_gpu() { " nvidia" } else { "" }))
            }
            "--gamesettings" => {
                let (file, n) = uuu_game_settings(&pick(command)?)?;
                self.done(format!("found {n} {file}"))
            }
            _ => {
                self.say(format!("Surreal {VERSION}: unknown command line. See README.txt."));
                Ok(2)
            }
        }
    }
    fn done(&self, line: impl AsRef<str>) -> Outcome {
        self.say(line);
        Ok(0)
    }

    fn add(&self, path: &str) -> Result<(), String> {
        let g = game_from_path(path)?;
        let name = self.text("--name");
        app_edit(|i| {
            i.set("ManualGames", &g.id, Some(path));
            if !name.is_empty() {
                i.set("ManualNames", &g.id, Some(name));
            }
        });
        let engine = if g.unreal() { format!("{} {}", g.ver_text(), g.ver_source) } else { engine_name(&g) };
        self.say(format!("added {} {} {engine}", g.id, g.name));
        Ok(())
    }

    /// Choices from the command line, saved like choices made in the window.
    fn choose(&self, c: &mut Current) -> Result<(), String> {
        let s = &mut c.selection;
        if let Some(p) = self.get("--profile") {
            s.profile = Profile::from_number(atoi(p));
            s.pick.clear();
        }
        for (k, v) in pairs(self.text("--pick")) {
            s.pick.insert(k.into(), state::choice_number(v));
        }
        let yes = |name: &str, now: bool| self.get(name).map_or(now, |v| v == "1");
        s.live = yes("--live", s.live);
        s.device_profile = yes("--dp", s.device_profile);
        s.lock_file = yes("--lock", s.lock_file);
        if let Some(lines) = self.get("--custom") {
            s.custom = lines.replace("\\n", "\n");
        }
        state::save(c)
    }
    fn entries(&self, mut c: Current) -> Outcome {
        self.choose(&mut c)?;
        for e in &c.entries {
            let startup = if e.startup { "|startup" } else { "" };
            self.say(format!("{}|{}|{}={}|{}{startup}", e.file, e.section, e.key, e.value, e.tweak));
        }
        if !c.entry_errors.is_empty() {
            self.say(format!("errors {}", c.entry_errors));
        }
        let profile = detect_profile(&c.selection, &c.game, &c.caps) as u8;
        self.done(format!("count {} pending {} profile {profile}", c.entries.len(), state::pending_count(&c)))
    }
    fn apply(&self, mut c: Current) -> Outcome {
        self.choose(&mut c)?;
        let mut added = false;
        if state::needs_live(&c) {
            match state::settle_game(&c.game).and_then(|()| live_install(&c.game, &c.selection, &c.entries, &|_, _| {}))
            {
                Ok(()) => {
                    added = true;
                    self.say("live installed");
                }
                Err(e) => self.say(format!("live error {e}")),
            }
        }
        let r = state::apply(&mut c, added);
        let code = i32::from(r.is_err());
        match r {
            Ok(d) => {
                let note = if d.note.is_empty() { String::new() } else { format!(" note {}", d.note) };
                self.say(format!("applied {}{note}", d.count));
                d.files.iter().for_each(|f| self.say(format!("file {f}")));
            }
            Err(e) => self.say(format!("error {e}")),
        }
        self.say(format!("pending {}", state::pending_count(&c)));
        Ok(code)
    }
    /// `--game <id> --caps rt=1,lumen=0,...`: what the game can do, as if it had told so.
    fn caps(&self, g: &Game) -> Outcome {
        let mut c = load_caps(g);
        for (k, v) in pairs(self.text("--caps")) {
            let v = match v {
                "1" => Some(true),
                "0" => Some(false),
                _ => None,
            };
            match k {
                "rt" => c.rt = v,
                "lumen" => (c.lumen_gi, c.lumen_refl) = (v, v),
                "hwlumen" => c.hw_lumen = v,
                "nanite" => c.nanite = v,
                "vsm" => c.vsm = v,
                _ => {}
            }
        }
        (c.source, c.when) = ("test".into(), now_ft());
        save_caps(g, &c);
        self.done("caps set")
    }

    fn my_use(&self, mut c: Current) -> Outcome {
        let to = match self.get("--to").map_or(1, atoi) {
            0 => Setup::GamesOwn,
            1 => Setup::Mine,
            _ => Setup::Surreals,
        };
        state::mysetup_switch(&mut c, to)?;
        if to == Setup::Surreals {
            state::apply(&mut c, false)?;
        }
        self.done("switched")
    }
    fn my_state(&self, c: &Current) -> Outcome {
        for r in &c.compare {
            let added = if state::mysetup_added(c, r) { "|added" } else { "" };
            let kind = r.kind as u8;
            let (file, section, key, mine, rec, title) = (&r.file, &r.section, &r.key, &r.mine, &r.rec, &r.title);
            self.say(format!("row {kind}|{file}|{section}|{key}|{mine}|{rec}|{title}{added}"));
        }
        let (m, n) = (c.my_state, |b: bool| u8::from(b));
        self.done(format!(
            "state have={} surreal={} off={} matches={} lines={} now={} profile={}",
            n(c.my.have),
            n(m.surreal),
            n(m.mine_off),
            n(m.matches),
            c.my.lines.len(),
            c.my_now,
            c.selection.profile as u8
        ))
    }

    fn report(&self, c: &Current) -> Outcome {
        let r = &c.report;
        self.say(format!(
            "report {} confirmed {} overridden {} absent {} unchecked {} intact {}",
            if r.have { &r.source } else { "none" },
            r.confirmed,
            r.overridden,
            r.absent,
            r.unchecked,
            u8::from(r.ini_intact)
        ));
        for x in &r.rows {
            self.say(format!("{}|{}|{}|{}|{}", x.name, x.wanted, x.got, x.stat as u8, x.note));
        }
        let t = |v: Option<bool>| v.map_or("unknown", |v| if v { "yes" } else { "no" });
        let k = &c.caps;
        self.say(format!(
            "caps rt={} lumen={} hwlumen={} nanite={} readback={} source={}",
            t(k.rt),
            t(k.lumen_gi),
            t(k.hw_lumen),
            t(k.nanite),
            t(k.readback),
            k.source
        ));
        self.done(format!("pending {} status {}", state::pending_count(c), c.status as u8))
    }
    /// What Surreal found for a game with another engine than Unreal.
    fn engine(&self, c: &Current) -> Outcome {
        let (g, n) = (&c.game, |b: bool| u8::from(b));
        self.say(format!("engine {}|{}|{}", engine_name(g), engine_label(g.engine), g.eng_ver));
        let args = state::play_args(c);
        self.say(format!("args {args}"));
        self.say(format!("uri {}", crate::games::store_link(g, &args).unwrap_or_default()));
        for f in ["Boot", "UserCfg", "Ishimura"] {
            let p = other_file_path(g, f);
            if !p.is_empty() {
                self.say(format!("path {f} {p}"));
            }
        }
        let i = &c.ishimura;
        self.say(format!("ishimura {}|{}|{}|{}", n(i.installed), i.loader, i.hitches, n(i.ran)));
        let u = &c.unity_log;
        self.say(format!("unitylog {}|{}|{}|{}|", n(u.have), u.version, u.api, u.jobs));
        self.say(format!("re {}|{}|{}", n(c.reframework), c.shader_cache, n(c.shader_saved)));
        let tabs: Vec<String> = Cat::ALL.iter().map(|&t| tab_count_for(g, t).to_string()).collect();
        self.say(format!("tabs {}", tabs.join(" ")));
        self.done(format!("hz {} intact {} changes {}", refresh_rate(), n(ini_block_intact(g)), n(c.surreal_lines)))
    }

    /// `--analyze <PresentMon csv> --exe <name> [--skip seconds] [--game <id> --label <text>: saves the run]`
    fn analyze(&self, games: &[Game]) -> Outcome {
        let skip = to_num(self.text("--skip")).unwrap_or(0.0);
        let r = analyze_frames(self.text("--analyze"), self.text("--exe"), skip)?;
        self.say(format!(
            "frames {} seconds {:.1} avg {:.1} low1 {:.1} low01 {:.1} stutters {} freezes {} pct {:.2} worst {:.1}",
            r.frames, r.seconds, r.avg_fps, r.low1, r.low01, r.stutters, r.freezes, r.stutter_pct, r.worst_ms
        ));
        if let Some(i) = find_game(games, self.text("--game")) {
            save_run(&games[i], &Run { when: now_ft(), label: self.get("--label").unwrap_or("test").into(), ..r });
            let runs = load_runs(&games[i]);
            self.say(format!("runs {}", runs.len()));
            let text = run_compare(&runs).0;
            if !text.is_empty() {
                self.say(format!("compare {text}"));
            }
        }
        Ok(0)
    }
}

/// By id, name or number in the list.
fn find_game(games: &[Game], key: &str) -> Option<usize> {
    games
        .iter()
        .position(|g| g.id == key || ieq(&g.name, key))
        .or_else(|| key.parse().ok().filter(|&n| n < games.len()))
}
/// "a=1,b=2"
fn pairs(s: &str) -> impl Iterator<Item = (&str, &str)> {
    s.split(',').filter_map(|p| p.split_once('='))
}
fn one_line(custom: &str) -> String {
    custom.replace("\r\n", "\n").replace('\n', "\\n")
}
fn list_line(g: &Game) -> String {
    [
        g.id.as_str(),
        &g.name,
        &format!("{}{}", g.ver_text(), if g.ver_guessed { "~" } else { "" }),
        &g.ver_source,
        &g.platform,
        &g.config_dir,
        if g.config_confirmed { "confirmed" } else { "default" },
        if g.anticheat.is_empty() { "-" } else { &g.anticheat },
        &g.exe,
        engine_label(g.engine),
        &g.eng_text,
        &g.eng_ver.to_string(),
        if g.il2cpp { "il2cpp" } else { "-" },
        store_text(g),
    ]
    .join("|")
}

#[cfg(test)]
mod tests {
    use super::*;

    fn args(a: &[&str]) -> Vec<String> {
        a.iter().map(|s| s.to_string()).collect()
    }

    #[test]
    fn leaves_other_switches_to_the_window() {
        for a in [&[][..], &["/updated", "12"], &["--data", "--x"][..1], &["--uninstall"]] {
            assert_eq!(run(&args(a)), None, "{a:?}");
        }
    }

    #[test]
    fn reads_switches() {
        let a = args(&["--apply", "x", "--pick", "ca=1,b,=3,gc=-2", "--custom"]);
        let c = Cli { args: &a, out: RefCell::new(None) };
        assert_eq!((c.get("--apply"), c.get("--custom"), c.text("--no")), (Some("x"), None, ""));
        assert!(c.flag("--custom"));
        assert_eq!(pairs(c.text("--pick")).collect::<Vec<_>>(), [("ca", "1"), ("", "3"), ("gc", "-2")]);
        assert_eq!(one_line("a\r\nb\nc"), "a\\nb\\nc");
    }

    #[test]
    fn finds_games() {
        let g = |id: &str, name: &str| Game { id: id.into(), name: name.into(), ..Game::new() };
        let games = [g("steam:1", "Älpha"), g("steam:2", "Beta")];
        let found = ["steam:2", "älpha", "1", "2", "", "-1", "gamma"].map(|k| find_game(&games, k));
        assert_eq!(found, [Some(1), Some(0), Some(1), None, None, None, None]);
    }
}
