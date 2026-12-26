//! The window's work: what each control does, questions and results, and the game that is being watched.
//! `views` and `pages` draw it; `state` does the work on a game's files.
use std::cell::RefCell;
use std::collections::BTreeSet;
use std::path::Path;
use std::sync::atomic::{AtomicU32, Ordering::Relaxed};
use std::sync::{Arc, Mutex};

use appkit::AppInfo;
use appkit::dialog::{self, Dialog};
use appkit::portable::{self, Home, Hooks, Started};
use appkit::sys;
use appkit::theme::{self, Mode};
use appkit::ui::{Kind, Ui};
use appkit::update::{self, Updater};
use appkit::window::{App, Event, Host, Sender};
use windows::Win32::Foundation::HWND;
use windows::Win32::System::Diagnostics::Debug::MessageBeep;
use windows::Win32::UI::WindowsAndMessaging::*;

use crate::art::{self, Art};
use crate::base::*;
use crate::catalog;
use crate::games;
use crate::live::{live_install, live_remove};
use crate::look::Tone;
use crate::measure::presentmon_ensure;
use crate::pages;
use crate::state::{self, AfterPlay, Current, OtherTools, ProofResult, Question, Setup};
use crate::tools;
use crate::types::*;
use crate::views::{Tab, View, id};

pub static INFO: AppInfo = AppInfo {
    name: "Surreal (Rust preview)",
    id: "Surreal-Rust",
    version: VERSION,
    settings_file: "Surreal.ini",
    // The settings copy can be in a folder with other files, so the names start with the store, as the games' ids do.
    data_files: &[
        "+Games\\steam_*.ini",
        "+Games\\steam_*.txt",
        "+Games\\epic_*.ini",
        "+Games\\epic_*.txt",
        "+Games\\gog_*.ini",
        "+Games\\gog_*.txt",
        "+Games\\xbox_*.ini",
        "+Games\\xbox_*.txt",
        "+Games\\ea_*.ini",
        "+Games\\ea_*.txt",
        "+Games\\manual_*.ini",
        "+Games\\manual_*.txt",
        "Logs\\surreal.log",
    ],
    shipped: &[
        ("README.txt", "Surreal (Rust preview)"),
        ("LICENSE.txt", "The license of Surreal (Rust preview)"),
        ("THIRD-PARTY.txt", "Third-party software in this app"),
        ("THIRD-PARTY-NOTICES.txt", "Third-party software used by Surreal"),
    ],
    import_from: &[],
    update_repo: "EeK9X/Surreal",
    update_branch: "rust-builds",
};

pub fn hooks() -> Hooks {
    Hooks { valid, look, revert }
}
fn valid(text: &str) -> bool {
    text.lines().any(|l| l.trim().eq_ignore_ascii_case("[App]"))
}
fn look(text: &str) -> (Mode, u32) {
    let i = Ini::parse(text);
    let size = i.get("App", "TextSize").parse().ok().and_then(theme::text_stop);
    (theme_of(i.get("App", "Theme")), size.unwrap_or(100))
}
/// Also the normal version's word for "Match Windows".
fn theme_of(word: &str) -> Mode {
    if ieq(word, "system") { Mode::Windows } else { Mode::parse(word).unwrap_or_default() }
}
fn revert(home: &Home) -> Result<(), String> {
    state::undo_all()?;
    let left = delete_own_data(&with_slash(&home.data.to_string_lossy()));
    if left.is_empty() {
        return Ok(());
    }
    let left: Vec<&str> = left.iter().map(String::as_str).collect();
    Err(format!(
        "Every game is back to its own settings, but these files are in use. Close what uses them and uninstall again:\n{}",
        state::bullets(&left)
    ))
}

/// Deletes what this app keeps in `Data` besides `data_files`, by name, and each folder once it is empty: another program
/// in the same folder can use `Data` too. Returns what couldn't be deleted.
fn delete_own_data(data: &str) -> Vec<String> {
    let at = |rel: &str| format!("{data}{rel}\\");
    let mut own = crate::live::ue4ss_files();
    own.extend(
        ["Cache\\engines.ini", "Cache\\Surreal-PresentMon", "Logs\\surreal.log", "Logs\\surreal.log.old"]
            .map(String::from),
    );
    // Up to 1.8.6-rust.1.
    own.push(format!("Cache\\PresentMon\\{}", crate::measure::PM_NAME));
    let mut add = |dir: &str, names: Vec<String>, ours: fn(&str) -> bool| {
        own.extend(names.into_iter().filter(|n| ours(n)).map(|n| format!("{dir}\\{n}")));
    };
    add("Backups", list_dirs(&at("Backups"), "*"), game_named);
    add("Reports", list_files(&at("Reports"), "*"), game_named);
    add("Measure", list_files(&at("Measure"), "run-*.csv"), |_| true);
    let left = own.iter().map(|f| data.to_string() + f).filter(|p| !delete_tree(p) && exists(p)).collect();
    for d in ["Backups", "Reports", "Measure", "Cache\\UE4SS", "Cache\\PresentMon", "Cache", "Logs"] {
        _ = std::fs::remove_dir(data.to_string() + d); // only when it is empty
    }
    left
}

pub type Act = Box<dyn FnOnce(&mut Main)>;
type Job = Box<dyn FnOnce(&mut Main) + Send>;

/// [`Event::Posted`]: threads left something to do on the window's thread.
const RUN: u32 = 3;
// Timers.
const TICK: u32 = 1;
const TOAST: u32 = 2;
const SAVE: u32 = 3;
const SECOND: u32 = 4;

/// Hands work to the window's thread.
#[derive(Clone)]
struct Poster {
    jobs: Arc<Mutex<Vec<Job>>>,
    sender: Sender,
}
impl Poster {
    fn post(&self, f: impl FnOnce(&mut Main) + Send + 'static) {
        lock(&self.jobs).push(Box::new(f));
        self.sender.send(RUN, 0);
    }
    fn progress(&self) -> impl Fn(&str, f64) + use<> {
        let p = self.clone();
        move |text, part| {
            let text = text.to_string();
            p.post(move |m| {
                if let Some(b) = &mut m.busy {
                    (b.detail, b.part) = (text, part);
                }
            });
        }
    }
}

pub struct Toast {
    pub text: String,
    pub tone: Tone,
}
pub struct Busy {
    pub title: String,
    pub body: String,
    pub detail: String,
    /// 0 to 1; below 0: not known.
    pub part: f64,
    pub canceled: bool,
}
pub struct Measuring {
    pub game: String,
    /// None until Windows has given permission.
    pub since: Option<u64>,
}
/// The game that Play started.
struct Launched {
    id: String,
    seen: bool,
    ticks: u64,
    when: u64,
}
/// "Start and find it": waits for the game's settings folder.
struct Watch {
    id: String,
    since: u64,
    ticks: u64,
    looking: bool,
}

pub struct Main {
    pub host: &'static Host,
    pub home: Home,
    pub games: Vec<Game>,
    /// Text per game in the list, such as "UE 5.3".
    pub kinds: Vec<String>,
    /// Mark per game, a [`state::Status`] as a number.
    pub status: Vec<i32>,
    pub sel: Option<usize>,
    pub cur: Option<Current>,
    pub tab: Tab,
    pub settings_open: bool,
    pub to_top: bool,
    pub scanning: bool,
    pub scan_text: String,
    pub search: String,
    pub toast: Option<Toast>,
    pub busy: Option<Busy>,
    pub pending: usize,
    /// Per category: settings that are on, and whether some wait for Apply.
    pub counts: [(usize, bool); 5],
    pub running: bool,
    pub show_tech: bool,
    pub cmp_filter: Option<usize>,
    pub measuring: Option<Measuring>,
    pub tools: Tools,
    pub preview: Vec<String>,
    pub unity_files: &'static str,
    pub user_cfg: bool,
    pub art: RefCell<Art>,
    poster: Poster,
    /// Text typed under Advanced isn't saved yet.
    typing: bool,
    launched: Option<Launched>,
    watch: Option<Watch>,
    /// Only the newest look for tools counts.
    tool_look: u32,
    /// Files in `Data\Games` at the last copy, to take deleted ones out of the settings copy too.
    copied: BTreeSet<String>,
    /// Uninstalled: nothing may be written any more.
    gone: bool,
}
#[derive(Default)]
pub struct Tools {
    pub scs: String,
    pub uuu: String,
    pub dump: bool,
}

/// Each measurement has a number; Stop raises it, so a late result is dropped.
static MEASURE: AtomicU32 = AtomicU32::new(0);

pub struct Surreal {
    m: Main,
    up: Updater,
    /// An update is in place and waits for the end of a job.
    restart: bool,
}

impl Surreal {
    pub fn new(host: &'static Host, s: Started) -> Surreal {
        let first = s.settings.is_none();
        let copied = game_files().unwrap_or_default();
        *lock(&STORE) = Some(s.store);
        if first {
            app_set("App", "Theme", Some("Dark"));
        }
        if s.restored.is_some() {
            state::forget_reverted();
        }
        log_line(&format!("Surreal {VERSION} started"));
        let up = Updater::new(host, &s.home);
        let sender = host.sender();
        let mut m = Main {
            host,
            home: s.home,
            games: Vec::new(),
            kinds: Vec::new(),
            status: Vec::new(),
            sel: None,
            cur: None,
            tab: Tab::Overview,
            settings_open: false,
            to_top: false,
            scanning: false,
            scan_text: String::new(),
            search: String::new(),
            toast: None,
            busy: None,
            pending: 0,
            counts: Default::default(),
            running: false,
            show_tech: false,
            cmp_filter: None,
            measuring: None,
            tools: Tools::default(),
            preview: Vec::new(),
            unity_files: "",
            user_cfg: false,
            art: RefCell::new(Art::new(sender)),
            poster: Poster { jobs: Arc::default(), sender },
            typing: false,
            launched: None,
            watch: None,
            tool_look: 0,
            copied,
            gone: false,
        };
        if s.updated {
            m.good(format!("Updated to Surreal {VERSION}."));
        }
        host.timer(TICK, 1500, 500);
        m.scan();
        Surreal { m, up, restart: false }
    }
    /// After every event that may have changed something.
    fn after(&mut self) {
        self.m.after();
        // The new version starts once nothing is being installed or measured.
        if self.restart && self.m.busy.is_none() && self.m.measuring.is_none() {
            self.restart = false;
            self.m.save_typed();
            self.up.restart(self.m.host);
        }
        self.m.host.repaint();
    }
}

impl App for Surreal {
    fn frame(&mut self, ui: &mut Ui) {
        let mut acts = Vec::new();
        if std::mem::take(&mut self.m.to_top) {
            ui.scroll_to(id::PAGE, 0.0);
            ui.scroll_to(id::PAGE + 2, 0.0);
        }
        let p = ui.colors();
        View { m: &self.m, ui, acts: &mut acts, p }.draw(&mut self.up);
        if !acts.is_empty() {
            for a in acts {
                a(&mut self.m);
            }
            self.after();
        }
    }

    fn event(&mut self, host: &'static Host, event: Event) {
        let m = &mut self.m;
        match event {
            Event::Posted(update::CHANGED, _) => {
                self.restart |= self.up.changed(host);
                self.after();
            }
            Event::Posted(art::READY, _) => {
                m.art.borrow_mut().collect();
                host.repaint();
            }
            Event::Posted(RUN, _) => {
                let jobs = std::mem::take(&mut *lock(&m.poster.jobs));
                if !jobs.is_empty() {
                    jobs.into_iter().for_each(|j| j(m));
                    self.after();
                }
            }
            Event::Timer(TICK) => {
                if m.tick() {
                    self.after();
                }
            }
            Event::Timer(SAVE) => {
                m.save_typed();
                self.after();
            }
            Event::Timer(TOAST) => {
                m.hide_toast();
                host.repaint();
            }
            Event::Timer(SECOND) => host.repaint(),
            Event::Activated => m.find_tools(),
            Event::Deactivated => {
                m.save_typed();
                self.after();
            }
            Event::SecondStart => host.show(),
            Event::Key { vk: 0x46, ctrl: true, .. } => host.focus(id::SEARCH),
            Event::Escape if m.busy.is_none() => {
                if m.toast.is_some() {
                    m.hide_toast();
                } else {
                    m.settings_open = false;
                }
                host.repaint();
            }
            // Something is being downloaded or installed: Cancel stops it.
            Event::Close | Event::Command(portable::CMD_EXIT) if m.busy.is_some() => {}
            Event::Close | Event::Command(portable::CMD_EXIT) => {
                m.save_typed();
                m.after();
                host.exit();
            }
            Event::Exit if !m.gone => {
                m.save_typed();
                m.after();
                log_line("Surreal closed");
            }
            _ => {}
        }
    }

    fn query(&mut self, _ui: &Ui, what: usize) -> Option<isize> {
        // For the window tests: games found, the chosen one, changes that wait, busy, scanning, open tab, toast.
        let m = &self.m;
        Some(match what {
            0 => m.games.len() as isize,
            1 => m.sel.map_or(-1, |i| i as isize),
            2 => m.pending as isize,
            3 => isize::from(m.busy.is_some()),
            4 => isize::from(m.scanning),
            5 => Tab::ALL.iter().position(|&t| t == m.tab)? as isize,
            6 => isize::from(m.toast.is_some()),
            7 => m.status.iter().filter(|&&s| s > 0).count() as isize,
            _ => return None,
        })
    }
}

/// The files per game. None: the folder isn't there or can't be read now, which says nothing about its files.
fn game_files() -> Option<BTreeSet<String>> {
    let dir = data_dir().to_string() + "Games\\";
    std::fs::read_dir(&dir).ok()?;
    Some(["*.ini", "*.txt"].iter().flat_map(|p| list_files(&dir, p)).filter(|f| game_named(f)).collect())
}
/// Files that were there before and are deleted now. Not those of a drive that is gone or a folder in use.
fn deleted_files(before: &BTreeSet<String>, now: &BTreeSet<String>) -> Vec<String> {
    let gone = |f: &&String| read_or_missing(&format!("{}Games\\{f}", data_dir())) == Ok(None);
    let v: Vec<String> = before.difference(now).filter(gone).cloned().collect();
    if game_files().is_some() { v } else { Vec::new() }
}

impl Main {
    fn owner(&self) -> Option<HWND> {
        self.host.main_window()
    }
    fn game(&self) -> Option<&Game> {
        self.cur.as_ref().map(|c| &c.game)
    }

    // ---- messages and questions ----

    fn say(&mut self, text: String, tone: Tone) {
        self.host.timer(TOAST, if tone == Tone::Good { 4000 } else { 6000 }, 500);
        self.toast = Some(Toast { text, tone });
    }
    fn good(&mut self, text: impl Into<String>) {
        self.say(text.into(), Tone::Good);
    }
    fn warn(&mut self, text: impl Into<String>) {
        self.say(text.into(), Tone::Warn);
    }
    /// The good news, or why it didn't work.
    fn tell(&mut self, r: Result<impl Into<String>, String>) {
        match r {
            Ok(t) => self.good(t),
            Err(e) => self.warn(e),
        }
    }
    pub fn hide_toast(&mut self) {
        self.host.timer(TOAST, 0, 0);
        self.toast = None;
    }
    fn info(&self, heading: &str, text: &str) {
        dialog::info(self.owner(), INFO.name, heading, text);
    }
    /// The number of the button, or None after Esc.
    fn ask(&self, q: &Question) -> Option<usize> {
        let last = q.buttons.len() - 1;
        let mut d = Dialog::new(INFO.name, &q.title, &q.text);
        for (i, b) in q.buttons.iter().enumerate() {
            // Without a highlighted button the last one can't be undone: Cancel is the default then.
            let kind = match q.main {
                Some(m) if m == i => Kind::Primary,
                None if i == last => Kind::Danger,
                _ => Kind::Normal,
            };
            d = d.button(100 + i as i32, b, kind);
        }
        if q.main.is_none() {
            d = d.default(100);
        }
        usize::try_from(d.cancel(99).show(self.owner()).id - 100).ok()
    }
    fn confirm(&self, title: &str, text: &str, action: &str) -> bool {
        let q = Question {
            title: title.into(),
            text: text.into(),
            buttons: vec!["Cancel".into(), action.into()],
            main: Some(1),
        };
        self.ask(&q) == Some(1)
    }

    // ---- after a change ----

    /// Brings everything that is worked out from the choices up to date, and the settings copy with it.
    fn after(&mut self) {
        if self.gone {
            return;
        }
        if let Some(c) = &self.cur {
            let g = &c.game;
            self.pending = state::pending_count(c);
            self.counts = Cat::ALL.map(|cat| {
                let mine = || catalog::TWEAKS.iter().filter(|t| t.cat == cat);
                let on = mine().filter(|t| catalog::effective_choice(t, &c.selection, g, &c.caps) > 0).count();
                (on, mine().any(|t| state::tweak_changed(c, t)))
            });
            self.preview = pages::preview(c);
            self.unity_files = match g.engine {
                Engine::Unity if is_file(&(g.data_dir.clone() + "boot.config")) => "Settings file found",
                Engine::Unity if is_dir(&g.data_dir) => "Data folder found",
                Engine::Unity => "Data folder not found",
                _ => "",
            };
            self.user_cfg = g.engine == Engine::Frostbite && is_file(&join(&g.bin_dir, "user.cfg"));
            if let Some(s) = self.sel.and_then(|i| self.status.get_mut(i)) {
                *s = c.status as i32;
            }
            if !self.tab.shown(g) {
                self.tab = Tab::Overview;
            }
        } else {
            self.pending = 0;
        }
        if CHANGED.swap(false, Relaxed) {
            self.copy_settings();
        }
    }
    /// Surreal.ini is copied by the settings file's own writer; this does the files per game.
    fn copy_settings(&mut self) {
        let Some(now) = game_files() else { return };
        if self.home.copy.is_some() {
            for f in &now {
                if !self.home.extra_changed(&format!("Games\\{f}")) {
                    log_line(&format!("Couldn't copy Games\\{f} to the settings copy"));
                }
            }
            for f in deleted_files(&self.copied, &now) {
                _ = self.home.delete_extra(&format!("Games\\{f}"));
            }
        }
        self.copied = now;
    }

    fn save_typed(&mut self) {
        self.host.timer(SAVE, 0, 0);
        if std::mem::take(&mut self.typing)
            && !self.gone
            && let Some(c) = &mut self.cur
        {
            let r = state::save(c);
            self.kept(r);
        }
    }
    /// A warning when a change couldn't be saved.
    fn kept(&mut self, r: Result<(), String>) {
        if let Err(e) = r {
            self.warn(e);
        }
    }

    // ---- games ----

    pub fn scan(&mut self) {
        if self.scanning {
            return;
        }
        (self.scanning, self.scan_text) = (true, "Starting".into());
        let p = self.poster.clone();
        std::thread::spawn(move || {
            let games = games::scan_games(&|t| {
                let t = t.to_string();
                p.post(move |m| m.scan_text = t);
            });
            p.post(move |m| m.scanned(games));
        });
    }
    fn scanned(&mut self, mut games: Vec<Game>) {
        self.save_typed();
        // A folder picked while the scan was running.
        for g in &mut games {
            let picked = app_get("ConfigFolders", &g.id);
            if g.unreal() && !picked.is_empty() && !ieq(&with_slash(&picked), &with_slash(&g.config_dir)) {
                games::resolve_config(g);
            }
        }
        self.scanning = false;
        let last = self.game().map_or_else(|| app_get("App", "LastGame"), |g| g.id.clone());
        self.kinds = games.iter().map(kind).collect();
        self.status = games.iter().map(|g| state::status_of(g) as i32).collect();
        self.games = games;
        (self.sel, self.cur) = (None, None);
        let i = self.games.iter().position(|g| g.id == last).unwrap_or(0);
        if !self.games.is_empty() {
            self.select(i);
        }
    }
    pub fn select(&mut self, i: usize) {
        self.save_typed();
        let Some(g) = self.games.get(i) else { return };
        let c = state::load(g.clone());
        app_set("App", "LastGame", Some(&c.game.id));
        if self.sel != Some(i) {
            self.to_top = true;
            self.cmp_filter = None;
        }
        self.running = c.running;
        self.sel = Some(i);
        if c.live_left {
            self.warn(format!(
                "{} has anti-cheat now. Press Apply before you play, so Surreal takes its in-game check out.",
                c.game.name
            ));
        }
        self.cur = Some(c);
        self.find_tools();
    }
    pub fn go(&mut self, tab: Tab) {
        self.tab = tab;
        self.to_top = true;
    }
    pub fn add_game(&mut self) {
        let Some(p) = sys::pick_file(self.owner(), "Choose the game's program file (.exe)", "Programs", "*.exe") else {
            return;
        };
        let p = p.to_string_lossy().into_owned();
        let g = match games::game_from_path(&p) {
            Ok(g) => g,
            Err(e) => return self.info("Surreal couldn't add that", &e),
        };
        self.settings_open = false;
        if let Some(i) = self.games.iter().position(|x| ieq(&x.exe, &g.exe)) {
            self.select(i);
            return self.good("Already in the list.");
        }
        if !app_set("ManualGames", &g.id, Some(&p)) {
            return self.warn("Surreal couldn't save that. Is its folder read-only?");
        }
        let text = format!("Added {} ({}).", g.name, games::engine_name(&g));
        self.kinds.push(kind(&g));
        self.status.push(0);
        self.games.push(g);
        self.select(self.games.len() - 1);
        self.good(text);
    }

    // ---- choices ----

    pub fn set_profile(&mut self, p: Profile) {
        self.save_typed();
        let Some(c) = &self.cur else { return };
        let q = state::profile_question(c, p);
        if q.is_none_or(|q| self.ask(&q) == Some(1))
            && let Some(c) = &mut self.cur
        {
            let r = state::set_profile(c, p);
            self.kept(r);
        }
    }
    pub fn pick(&mut self, t: &'static Tweak, choice: usize) {
        if let Some(c) = &mut self.cur {
            let r = state::set_pick(c, t, choice);
            self.kept(r);
        }
    }
    pub fn discard(&mut self) {
        self.save_typed();
        if let Some(c) = &mut self.cur {
            let r = state::discard(c);
            self.tell(r.map(String::from));
        }
    }
    pub fn set_live(&mut self, on: bool) {
        if let Some(t) = self.cur.as_mut().and_then(|c| state::toggle_live(c, on)) {
            self.tell(t.map(String::from));
        }
    }
    pub fn edit(&mut self, f: impl FnOnce(&mut Selection)) {
        if let Some(c) = &mut self.cur {
            f(&mut c.selection);
            let r = state::save(c);
            self.kept(r);
        }
    }
    /// For text boxes: saved after a short pause, and at once before anything else happens.
    pub fn typed(&mut self, f: impl FnOnce(&mut Selection)) {
        if let Some(c) = &mut self.cur {
            f(&mut c.selection);
            self.typing = true;
            self.host.timer(SAVE, 400, 0);
        }
    }

    // ---- apply and play ----

    fn open_now(&mut self) -> bool {
        let open = self.game().is_some_and(games::game_running);
        self.running |= open;
        open
    }
    pub fn apply(&mut self, play: bool) {
        self.save_typed();
        if self.busy.is_some() || self.cur.is_none() {
            return;
        }
        if self.open_now() {
            return self.warn("Close the game first. Settings take effect at the next start.");
        }
        if let Some(Err(e)) = self.cur.as_mut().map(state::choices_ready) {
            return self.warn(e);
        }
        if let Some(q) = self.cur.as_ref().and_then(state::live_question) {
            let (Some(b), Some(c)) = (self.ask(&q), &mut self.cur) else { return };
            state::live_answer(c, b == 1);
        }
        match self.cur.as_ref().and_then(state::folder_question).map(|q| self.ask(&q)) {
            None | Some(Some(1)) => {}
            Some(Some(2)) => return self.find_config(),
            Some(_) => return,
        }
        let Some(c) = &self.cur else { return };
        if !state::needs_live(c) {
            self.finish_apply(play, false);
            return;
        }
        // On record before the first file goes in, so uninstall knows about it even if the PC goes off now.
        if let Err(e) = state::settle_game(&c.game) {
            return self.info("Couldn't apply", &e);
        }
        let (g, s, e) = (c.game.clone(), c.selection.clone(), c.entries.clone());
        self.busy(
            "Turning on in-game check",
            "Surreal is downloading a small free helper (UE4SS) and adding its mod to the game folder. This happens once.",
        );
        let p = self.poster.clone();
        std::thread::spawn(move || {
            let r = live_install(&g, &s, &e, &p.progress());
            p.post(move |m| {
                m.busy = None;
                let added = r.is_ok();
                // The list of games may have changed meanwhile.
                if m.game().is_none_or(|now| now.id != g.id) {
                    if added && let Err(e) = live_remove(&g) {
                        return m.info("The in-game check is still in the game", &e);
                    }
                    return m.warn(format!("Nothing was applied to {}: another game is open now.", g.name));
                }
                if let Err(e) = r {
                    if let Some(c) = &mut m.cur {
                        state::live_failed(c);
                    }
                    let stopped = canceled();
                    if !stopped {
                        let text = format!("{e}\n\nIt stays off. Surreal applies your other settings now.");
                        m.info("The in-game check couldn't be set up", &text);
                    }
                    if m.finish_apply(play, false) && stopped {
                        m.warn("In-game check stays off. Your other settings are applied.");
                    }
                    return;
                }
                m.finish_apply(play, added);
            });
        });
    }
    /// False: nothing was applied.
    fn finish_apply(&mut self, play: bool, live_added: bool) -> bool {
        let Some(c) = &mut self.cur else { return false };
        match state::apply(c, live_added) {
            Err(e) => {
                self.info("Couldn't apply", &e);
                return false;
            }
            Ok(d) if d.note.is_empty() => self.good(d.text),
            Ok(d) => {
                self.good(d.text);
                self.info("Applied, with a note", &d.note);
            }
        }
        if play {
            self.play();
        }
        true
    }
    fn start_game(&mut self) -> bool {
        self.save_typed();
        let Some(c) = &mut self.cur else { return false };
        if let Err(e) = state::before_play(c) {
            self.info("The in-game check is still in the game", &e);
            return false;
        }
        let r = games::launch_game(&c.game, &state::play_args(c));
        if let Err(e) = r {
            self.warn(e);
            return false;
        }
        true
    }
    pub fn play(&mut self) {
        if !self.start_game() {
            return;
        }
        let Some(g) = self.game() else { return };
        let (id, text) = (g.id.clone(), format!("Starting {}. Surreal checks the result when it closes.", g.name));
        self.launched = Some(Launched { id, seen: false, ticks: sys::ticks(), when: now_ft() });
        self.good(text);
    }

    // ---- watching the game ----

    /// True: something changed.
    fn tick(&mut self) -> bool {
        let mut changed = false;
        if let Some(run) = self.game().map(games::game_running)
            && run != self.running
        {
            self.running = run;
            changed = true;
            if !run {
                self.closed();
            }
        }
        let sel = self.game().map(|g| g.id.clone());
        if let Some(l) = &mut self.launched
            && sel.as_ref() != Some(&l.id)
        {
            let i = self.games.iter().position(|g| g.id == l.id);
            let run = i.is_some_and(|i| games::game_running(&self.games[i]));
            l.seen |= run;
            if !run && (l.seen || i.is_none() || sys::ticks() - l.ticks > 300_000) {
                if let (Some(i), true) = (i, l.seen) {
                    self.status[i] = state::status_of(&self.games[i]) as i32;
                    changed = true;
                }
                self.launched = None;
            }
        }
        self.watch_config();
        changed
    }
    fn closed(&mut self) {
        self.save_typed();
        let Some(c) = &mut self.cur else { return };
        let when = self.launched.take_if(|l| l.id == c.game.id).map(|l| l.when);
        match state::game_closed(c, when) {
            AfterPlay::Nothing => {}
            AfterPlay::Good(t) => self.good(t),
            AfterPlay::Look(t) => self.warn(t),
            AfterPlay::Gone(t) => self.say(t.into(), Tone::Bad),
            AfterPlay::Ask(q) => match self.ask(&q) {
                Some(1) => self.proof_end(Some(false)),
                Some(2) => self.proof_end(Some(true)),
                _ => {}
            },
        }
    }
    pub fn find_config(&mut self) {
        let Some(id) = self.game().map(|g| g.id.clone()) else { return };
        // 1 s of slack for rounded file times.
        let since = now_ft().saturating_sub(10_000_000);
        if self.start_game() {
            self.watch = Some(Watch { id, since, ticks: sys::ticks(), looking: false });
            self.good(
                "Starting the game. Get to the main menu, then close it; Surreal is watching for its settings folder.",
            );
        }
    }
    /// Goes on for the game it was started for, whichever one is open by now.
    fn watch_config(&mut self) {
        let Some(w) = &mut self.watch else { return };
        let Some(g) = self.games.iter().find(|g| g.id == w.id) else { return };
        if sys::ticks() - w.ticks > 15 * 60_000 {
            let t = format!("Surreal didn't see {} write its settings. Use Tools, Choose folder.", g.name);
            self.watch = None;
            return self.warn(t);
        }
        if std::mem::replace(&mut w.looking, true) {
            return;
        }
        let (g, since, p) = (g.clone(), w.since, self.poster.clone());
        std::thread::spawn(move || {
            let found = games::find_config_written_since(&g, since);
            p.post(move |m| m.config_found(since, found));
        });
    }
    fn config_found(&mut self, since: u64, found: Option<String>) {
        let Some(w) = self.watch.as_mut().filter(|w| w.since == since) else { return };
        w.looking = false;
        let Some(dir) = found else { return };
        let i = self.games.iter().position(|g| g.id == w.id);
        self.watch = None;
        if let Some(i) = i {
            let t = format!("Found {}'s settings folder: {dir}", self.games[i].name);
            self.use_folder(i, &dir);
            self.good(t);
        }
    }
    fn use_folder(&mut self, i: usize, dir: &str) {
        self.save_typed();
        state::use_config_folder(&mut self.games[i], dir);
        if self.sel == Some(i) {
            self.select(i);
        }
    }
    pub fn choose_config_folder(&mut self) {
        let title = "Choose the folder with the game's Engine.ini or GameUserSettings.ini";
        let (Some(i), Some(d)) = (self.sel, sys::pick_folder(self.owner(), title)) else { return };
        let d = with_slash(&d.to_string_lossy());
        if list_files(&d, "*.ini").is_empty() {
            let text = "That folder has no .ini files. Unreal games keep them in ...\\Saved\\Config\\Windows (or \
                        WindowsNoEditor). Use it anyway?";
            if !self.confirm("No settings files there", text, "Use it") {
                return;
            }
        }
        self.use_folder(i, &d);
        self.good(format!("Using {d}"));
    }
    pub fn open_config_folder(&mut self) {
        let Some(d) = self.game().map(|g| g.config_dir.clone()) else { return };
        if !open_shell(&d, "") {
            self.warn("The game hasn't created that folder yet.");
        }
    }

    // ---- proof test, restore, backups ----

    pub fn proof_start(&mut self) {
        let Some(c) = &mut self.cur else { return };
        match state::proof_start(c) {
            Ok(()) => self.play(),
            Err(e) => self.warn(e),
        }
    }
    pub fn proof_end(&mut self, seen: Option<bool>) {
        let Some(c) = &mut self.cur else { return };
        match state::proof_end(c, seen) {
            Ok(ProofResult::Text(t)) => self.good(t),
            Ok(ProofResult::Tell(q)) => {
                if self.ask(&q) == Some(1) {
                    self.go(Tab::Tools);
                }
            }
            Err(e) => self.warn(e),
        }
    }
    pub fn restore_game(&mut self) {
        self.save_typed();
        let Some(q) = self.cur.as_ref().map(state::restore_question) else { return };
        if self.ask(&q) != Some(1) {
            return;
        }
        let Some(c) = &mut self.cur else { return };
        match state::restore(c) {
            Ok(t) => self.good(t),
            Err(e) => self.info("Couldn't restore", &e),
        }
    }
    pub fn restore_backup(&mut self, stamp: &str) {
        self.save_typed();
        let Some(live) = self.cur.as_ref().map(|c| c.applied.live) else { return };
        let mut text =
            "The game's settings files go back to how they were at that time. Surreal makes a backup of the \
                        current files first."
                .to_string();
        if live {
            text += " The in-game check comes out until you apply again.";
        }
        if self.confirm("Restore this backup?", &text, "Restore")
            && let Some(c) = &mut self.cur
        {
            let r = state::put_back_backup(c, stamp);
            self.tell(r);
        }
    }

    // ---- My setup ----

    pub fn my_save(&mut self) {
        self.save_typed();
        if let Some(q) = self.cur.as_ref().and_then(state::mysetup_save_question)
            && self.ask(&q) != Some(1)
        {
            return;
        }
        if let Some(n) = self.my_save_now() {
            self.good(state::saved_text(n));
        }
    }
    fn my_save_now(&mut self) -> Option<usize> {
        let r = state::mysetup_save(self.cur.as_mut()?);
        r.inspect_err(|e| self.info("Couldn't save My setup", e)).ok()
    }
    pub fn my_previous(&mut self) {
        let Some(q) = self.cur.as_ref().and_then(state::mysetup_previous_question) else { return };
        if self.ask(&q) == Some(1)
            && let Some(c) = &mut self.cur
        {
            match state::mysetup_previous(c) {
                Ok(t) => self.good(t),
                Err(e) => self.info("Couldn't put it back", &e),
            }
        }
    }
    pub fn my_switch(&mut self, i: usize) {
        self.save_typed();
        let to = [Setup::GamesOwn, Setup::Mine, Setup::Surreals][i.min(2)];
        if self.busy.is_some() || self.cur.as_ref().is_none_or(|c| !c.my.have) {
            return;
        }
        if self.open_now() {
            return self.warn("Close the game to switch.");
        }
        if let Some(c) = &mut self.cur {
            state::refresh(c); // the files as they are now, for the question
        }
        if let Some(q) = self.cur.as_ref().and_then(state::mysetup_unsaved_question) {
            match self.ask(&q) {
                Some(1) => {}
                Some(2) if self.my_save_now().is_some() => {}
                _ => return,
            }
        }
        let Some(q) = self.cur.as_ref().map(|c| state::mysetup_switch_question(c, to)) else { return };
        if self.ask(&q) != Some(1) {
            return;
        }
        let Some(c) = &mut self.cur else { return };
        match state::mysetup_switch(c, to) {
            Ok(note) if to == Setup::Surreals => {
                if !note.is_empty() {
                    self.info("One thing couldn't be done", &note);
                }
                self.apply(false);
            }
            Ok(t) => self.good(t),
            Err(e) => self.info("Couldn't switch", &e),
        }
    }
    pub fn my_add(&mut self, rows: &[usize]) {
        self.save_typed();
        let Some(c) = &mut self.cur else { return };
        let rows: Vec<CmpRow> = rows.iter().filter_map(|&i| c.compare.get(i).cloned()).collect();
        match state::mysetup_add(c, &rows) {
            Ok(None) => {}
            Ok(Some(t)) => self.good(t),
            Err(e) => self.warn(e),
        }
    }
    pub fn my_remove(&mut self, i: usize) {
        self.save_typed();
        let Some(c) = &mut self.cur else { return };
        if let Some(r) = c.compare.get(i).cloned() {
            let t = state::mysetup_remove(c, &r);
            self.tell(t.map(String::from));
        }
    }

    // ---- stutter check ----

    pub fn measure(&mut self) {
        self.save_typed();
        if self.busy.is_some() || self.measuring.is_some() || self.cur.is_none() {
            return;
        }
        if !self.open_now() {
            let text = "Start the game, go somewhere it usually stutters, then press Measure one minute again.";
            if self.confirm("The game isn't running", text, "Start the game") {
                self.play();
            }
            return;
        }
        let text = format!(
            "Windows will ask for permission: reading frame timing needs administrator rights.\n\nThen switch to the \
             game within {} seconds and play somewhere it usually stutters. A chime plays when the minute is up.",
            crate::measure::MEASURE_LEAD
        );
        if !self.confirm("Measure one minute of play", &text, "Start") {
            return;
        }
        if !crate::measure::presentmon_exe().is_empty() {
            return self.measure_now();
        }
        self.busy(
            "Getting PresentMon",
            "Surreal is downloading PresentMon, Intel's free frame-timing tool (1 MB). This happens once.",
        );
        let p = self.poster.clone();
        std::thread::spawn(move || {
            let r = presentmon_ensure(&p.progress());
            p.post(move |m| {
                m.busy = None;
                match r {
                    Ok(()) => m.measure_now(),
                    Err(_) if canceled() => {}
                    Err(e) => m.info("PresentMon couldn't be downloaded", &e),
                }
            });
        });
    }
    fn measure_now(&mut self) {
        if !self.open_now() {
            return self.warn("The game isn't running any more, so nothing was measured.");
        }
        let Some(c) = &self.cur else { return };
        let (g, label) = (c.game.clone(), state::run_label(c));
        let n = MEASURE.fetch_add(1, Relaxed) + 1;
        self.measuring = Some(Measuring { game: g.id.clone(), since: None });
        self.host.timer(SECOND, 500, 100);
        let p = self.poster.clone();
        std::thread::spawn(move || {
            let wanted = move || MEASURE.load(Relaxed) == n;
            let started = || {
                p.post(move |m| {
                    if let Some(j) = m.measuring.as_mut().filter(|_| wanted()) {
                        j.since = Some(sys::ticks());
                    }
                });
            };
            let r = state::measure(&g, &label, &started, &wanted);
            p.post(move |m| {
                if wanted() {
                    m.measured(&g.id, r);
                }
            });
        });
    }
    fn measured(&mut self, game: &str, r: Result<Run, String>) {
        self.measure_over();
        // SAFETY: a sound and a flash of our own window's taskbar button.
        unsafe {
            _ = MessageBeep(if r.is_ok() { MB_ICONASTERISK } else { MB_ICONEXCLAMATION });
            if let Some(h) = self.owner() {
                let f = FLASHWINFO {
                    cbSize: size_of::<FLASHWINFO>() as u32,
                    hwnd: h,
                    dwFlags: FLASHW_TRAY | FLASHW_TIMERNOFG,
                    uCount: 3,
                    dwTimeout: 0,
                };
                _ = FlashWindowEx(&f);
            }
        }
        if let Some(c) = self.cur.as_mut().filter(|c| c.game.id == game) {
            state::refresh(c);
        }
        self.tell(r.map(|r| state::measured_text(&r)));
    }
    fn measure_over(&mut self) {
        self.measuring = None;
        self.host.timer(SECOND, 0, 0);
    }
    /// PresentMon runs as administrator and ends by itself; its result is dropped.
    pub fn measure_stop(&mut self) {
        MEASURE.fetch_add(1, Relaxed);
        self.measure_over();
        self.good("Stopped. Nothing was saved.");
    }
    pub fn clear_runs(&mut self) {
        let Some(c) = &mut self.cur else { return };
        let text = format!("The measurements for {} are deleted. This can't be undone.", c.game.name);
        let (title, owner) = ("Clear the stutter results?", self.host.main_window());
        if dialog::confirm(owner, INFO.name, title, &text, "Clear", Kind::Danger) {
            crate::measure::clear_runs(&c.game);
            state::refresh(c);
        }
    }
    pub fn explain(&mut self, name: &str, note: &str, unreal: bool) {
        let gap = if note.is_empty() { "" } else { "\n\n" };
        let text = if unreal {
            "The game set its own value after reading Surreal's settings, usually from its menu or its own profile. Turn \
             on the in-game check under Verify: it sets the value inside the game at the highest priority and keeps it \
             there."
        } else {
            "Start-up options only reach the game when it starts with Play here. If it did, the game may not support \
             this option."
        };
        self.info(&format!("Why {name} is different"), &format!("{note}{gap}{text}"));
    }

    // ---- other tools ----

    fn find_tools(&mut self) {
        self.tool_look += 1;
        let (n, g, p) = (self.tool_look, self.game().cloned(), self.poster.clone());
        std::thread::spawn(move || {
            let OtherTools { scs, uuu, uuu_dump } = state::find_tools(g.as_ref());
            p.post(move |m| {
                if n == m.tool_look {
                    m.tools = Tools { scs, uuu, dump: uuu_dump };
                }
            });
        });
    }
    pub fn compile_shaders(&mut self) {
        let Some(r) = self.game().map(tools::scs_compile) else { return };
        self.tell(r.map(|()| "SCSKiller is compiling in its own window. Start the game when it says done."));
    }
    pub fn raise_scs_cache(&mut self) {
        if let Err(e) = tools::scs_cache_size() {
            self.warn(e);
        }
    }
    pub fn get_scskiller(&mut self) {
        if open_shell("https://github.com/BlueHeisenberg/SCSKiller/releases/latest", "") {
            self.good("Opened SCSKiller's download page. Install it, then come back.");
        } else {
            self.warn("Couldn't open the browser.");
        }
    }
    pub fn locate_scskiller(&mut self) {
        if let Some(p) = sys::pick_file(self.owner(), "Find SCSKiller.exe", "SCSKiller.exe", "SCSKiller.exe") {
            app_set("Tools", "SCSKiller", Some(&parent_of(&p.to_string_lossy())));
            self.find_tools();
        }
    }
    pub fn locate_uuu(&mut self) {
        let kinds = "UuuClient.exe;*.exe";
        if let Some(p) = sys::pick_file(self.owner(), "Find UuuClient.exe", "UuuClient.exe", kinds) {
            tools::set_uuu_client(&p.to_string_lossy());
            settings_changed();
            self.find_tools();
        }
    }
    pub fn open_uuu(&mut self) {
        let u = &self.tools.uuu;
        if !run_elevated(u, "", &parent_of(u)) {
            open_shell(u, "");
        }
    }
    pub fn copy_commands(&mut self) {
        let Some(t) = self.cur.as_ref().map(|c| tools::uuu_command_line(&c.entries)) else { return };
        if t.is_empty() {
            return self.warn("Nothing to copy: no console settings are selected.");
        }
        copy_to_clipboard(self.owner(), &t);
        self.good("Copied. Paste it into UUU's console after injecting, then press Dump CVars.");
    }
    pub fn list_hidden(&mut self) {
        let Some(r) = self.game().map(tools::uuu_game_settings) else { return };
        self.tell(r.map(|(file, n)| {
            sys::open_in_notepad(Path::new(&file));
            format!("Saved {n} hidden settings and opened them in Notepad.")
        }));
    }
    pub fn rescan_upscalers(&mut self) {
        let Some(c) = &mut self.cur else { return };
        let n = tools::game_upscalers(&c.game, true).len();
        // Ray Reconstruction depends on what was found.
        state::refresh(c);
        self.good(match n {
            0 => "Still no DLSS, FSR or XeSS files in the game folder.".into(),
            n => format!("Found {n}."),
        });
    }
    pub fn flow_guard_steps(&mut self) {
        let Some(exe) = self.game().map(|g| g.exe.clone()) else { return };
        let q = Question {
            title: "Turn off Control Flow Guard for this game".into(),
            text: format!(
                "1. Click Open Windows Security below.\n2. Click App & browser control, then Exploit protection settings \
                 near the bottom.\n3. Click the Program settings tab, then Add program to customize > Choose exact file \
                 path.\n4. Paste the game's path into the File name box and click Open. Copy game path puts it on the \
                 clipboard:\n    {exe}\n5. Scroll to Control flow guard (CFG). Tick Override system settings and switch \
                 it Off.\n6. Click Apply. If Windows asks for permission, click Yes. Restart the game if it was \
                 running.\n\nOnly this game is affected. To undo: Program settings > click the game > Remove."
            ),
            buttons: vec!["Close".into(), "Copy game path".into(), "Open Windows Security".into()],
            main: Some(2),
        };
        loop {
            match self.ask(&q) {
                Some(1) => {
                    copy_to_clipboard(self.owner(), &exe);
                    self.good("Copied the game's path.");
                }
                Some(2) => {
                    _ = open_shell("windowsdefender://exploitprotection", "") || open_shell("windowsdefender:", "");
                }
                _ => return,
            }
        }
    }
    pub fn switch_ishimura(&mut self, back: bool) {
        let (title, text, go) = if back {
            (
                "Switch Ishimura Patch back?",
                "Surreal renames dinput8.dll back to winmm.dll in the game folder, as the patch ships.",
                "Switch back",
            )
        } else {
            (
                "Switch Ishimura Patch to the EA app version?",
                "Surreal renames winmm.dll to dinput8.dll in the game folder, as the patch's author advises for the EA \
                 app. You can switch back here.",
                "Switch",
            )
        };
        if self.confirm(title, text, go)
            && let Some(c) = &mut self.cur
        {
            let r = state::switch_ishimura(c);
            self.tell(r);
        }
    }
    pub fn rebuild_cache(&mut self) {
        let Some(file) = self.cur.as_ref().map(|c| file_part(&c.shader_cache).to_string()) else { return };
        let text = format!(
            "Surreal moves {file} into its backups. The game builds a new one on its next start, which can take a few \
             minutes and stutter at first. You can put the old one back from Tools."
        );
        if self.confirm("Rebuild the shader cache?", &text, "Rebuild")
            && let Some(c) = &mut self.cur
        {
            let r = state::rebuild_cache(c);
            self.tell(r);
        }
    }
    pub fn restore_cache(&mut self) {
        if let Some(c) = &mut self.cur {
            let r = state::restore_cache(c);
            self.tell(r);
        }
    }

    // ---- downloads ----

    fn busy(&mut self, title: &str, body: &str) {
        CANCEL.store(false, Relaxed);
        self.hide_toast();
        self.busy =
            Some(Busy { title: title.into(), body: body.into(), detail: String::new(), part: -1.0, canceled: false });
    }
    pub fn cancel_busy(&mut self) {
        if let Some(b) = &mut self.busy {
            b.canceled = true;
            CANCEL.store(true, Relaxed);
        }
    }

    // ---- Settings ----

    pub fn set_look(&mut self, mode: Mode, size: u32) {
        app_edit(|i| {
            i.set("App", "Theme", Some(mode.name()));
            i.set("App", "TextSize", Some(&size.to_string()));
        });
        theme::set(mode, size);
        self.host.apply_look();
    }
    pub fn change_copy(&mut self) {
        if let Some(dir) = &self.home.copy {
            let text = format!("A copy of your choices is kept in {}.", dir.display());
            let a = Dialog::new(INFO.name, "Settings copy", &text)
                .choice(1, "Keep it somewhere else...", "The copy that is there now stays as it is.", Kind::Normal)
                .choice(3, "Stop keeping a copy", "The copy that is there now stays as it is.", Kind::Normal)
                .button(dialog::CANCEL, "Cancel", Kind::Normal)
                .default(dialog::CANCEL)
                .show(self.owner());
            match a.id {
                1 => {}
                3 => {
                    if delete_file(&(data_dir().to_string() + "backup.txt")) {
                        self.home.copy = None;
                        if let Some(s) = lock(&STORE).as_mut() {
                            _ = s.set_copy(None);
                        }
                        self.good("Surreal keeps everything in its own folder now.");
                    } else {
                        self.warn("Surreal couldn't change that. Is its folder read-only?");
                    }
                    return;
                }
                _ => return,
            }
        }
        let before = self.home.copy.clone();
        self.home.ask_copy(self.owner());
        if self.home.copy != before {
            let copy = self.home.copy.clone();
            let ok = lock(&STORE).as_mut().is_none_or(|s| s.set_copy(copy.clone()).is_ok());
            settings_changed();
            match copy {
                Some(d) if ok => self.good(format!("A copy is kept in {}.", d.display())),
                None if ok => self.good("Surreal keeps everything in its own folder now."),
                _ => self.warn("Surreal couldn't write to that folder."),
            }
        }
    }
    /// Reads the normal version's choices. Its files are never changed, and nothing goes into a game until Apply.
    pub fn import_normal(&mut self) {
        self.save_typed();
        let title = "Find the Surreal.exe you use now";
        let Some(exe) = sys::pick_file(self.owner(), title, "Surreal.exe", "Surreal.exe") else { return };
        let data = exe.parent().map(|d| d.join("Data")).unwrap_or_default();
        match import(&data) {
            Err(e) => self.info("Nothing was copied", &e),
            Ok((n, skipped)) => {
                let mut t = format!("Copied your choices for {n} {}.", if n == 1 { "game" } else { "games" });
                if skipped > 0 {
                    t += &format!(" {skipped} already had choices here and stayed as they are.");
                }
                self.good(t);
                (self.sel, self.cur) = (None, None);
                self.scan();
            }
        }
    }
    pub fn uninstall(&mut self) {
        self.save_typed();
        let games = state::touched_games();
        if !games.is_empty() {
            let names: Vec<&str> = games.iter().map(|t| t.game.name.as_str()).collect();
            let text = format!(
                "Surreal takes its settings and the in-game check out of these games first:\n{}\n\nIf that fails for one \
                 of them, nothing is removed.",
                state::bullets(&names)
            );
            if !self.confirm("Uninstall Surreal?", &text, "Continue") {
                return;
            }
        }
        if self.home.uninstall(self.owner()) {
            self.gone = true;
            self.host.exit();
        } else if let Some(c) = &mut self.cur {
            state::refresh(c);
        }
    }
}

/// What the list says about a game.
fn kind(g: &Game) -> String {
    if g.unreal() {
        return format!("UE {}", g.ver_text());
    }
    match Cat::ALL.iter().map(|&c| catalog::tab_count_for(g, c)).sum::<usize>() {
        0 => "Stutter check".into(),
        1 => "1 fix".into(),
        n => format!("{n} fixes"),
    }
}

/// Copies what the user chose, never the notes about what is in a game: this version has nothing in it yet.
/// Returns how many games were copied and how many stayed.
fn import(data: &Path) -> Result<(usize, usize), String> {
    let from = |f: &str| data.join(f).to_string_lossy().into_owned();
    if !is_file(&from("Surreal.ini")) {
        return Err(format!("There are no Surreal settings in {}.", data.display()));
    }
    if ieq(&no_slash(data_dir()), &no_slash(&data.to_string_lossy())) {
        return Err("That's this version's own folder. Pick the Surreal.exe of the normal version.".into());
    }
    let couldnt = |f: &str| format!("Surreal couldn't read {f}. Close the normal Surreal and try again.");
    let theirs = Ini::load(&from("Surreal.ini"));
    if theirs.is_unreadable() {
        return Err(couldnt("Surreal.ini"));
    }
    app_edit(|mine| {
        for sec in ["ManualGames", "ManualNames", "ConfigFolders", "Tools"] {
            for (k, v) in theirs.pairs(sec) {
                if mine.get(sec, &k).is_empty() {
                    mine.set(sec, &k, Some(&v));
                }
            }
        }
    });
    let (dir, to) = (from("Games\\"), data_dir().to_string() + "Games\\");
    let (mut n, mut skipped) = (0, 0);
    for f in list_files(&dir, "*.ini") {
        // My setup's copies end in .ini too; they belong to the normal version.
        if contains_i(&f, ".mysetup") {
            continue;
        }
        let theirs = Ini::load(&(dir.clone() + &f));
        if theirs.is_unreadable() {
            return Err(couldnt(&f));
        }
        if theirs.pairs("Selection").is_empty() {
            continue;
        }
        let mut mine = Ini::load(&(to.clone() + &f));
        if mine.is_unreadable() {
            return Err(format!("Surreal couldn't read {to}{f}. Copied so far: {n}."));
        }
        if !mine.pairs("Selection").is_empty() {
            skipped += 1;
            continue;
        }
        for sec in ["Selection", "Picks", "Caps"] {
            mine.set_section(sec, &theirs.pairs(sec));
        }
        let custom = f[..f.len() - 4].to_string() + ".custom.txt";
        let copied = !is_file(&(dir.clone() + &custom)) || copy_file(&(dir.clone() + &custom), &(to.clone() + &custom));
        if !copied || !mine.save() {
            return Err(format!("Surreal couldn't write to {to}. Copied so far: {n}."));
        }
        n += 1;
    }
    settings_changed();
    Ok((n, skipped))
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::path::PathBuf;

    #[test]
    fn settings_text() {
        assert!(valid("; x\r\n[app]\r\nTheme=Dark"));
        assert!(!valid("[Other]\r\nTheme=Dark") && !valid(""));
        assert_eq!(look("[App]\r\nTheme=system\r\nTextSize=125"), (Mode::Windows, 125));
        assert_eq!(look("[App]\r\nTheme=nonsense\r\nTextSize=-3"), (Mode::Dark, 100));
        assert_eq!(look("[App]\r\nTheme=light\r\nTextSize=200"), (Mode::Light, 150));
    }

    #[test]
    fn uninstall_leaves_what_others_keep_in_data() {
        let _t = test_data();
        let data = data_dir().to_string();
        let ours = [
            "Backups\\steam_1\\20260101-000000\\Engine.ini",
            "Reports\\ea_2.hidden-settings.txt",
            "Measure\\run-5.csv",
            "Cache\\engines.ini",
            "Cache\\Surreal-PresentMon\\x.exe",
            "Logs\\surreal.log.old",
        ];
        let others = [
            "Backups\\world\\a.sav",
            "Reports\\week.txt",
            "Measure\\mine.csv",
            "Cache\\web.bin",
            "Cache\\PresentMon\\notes.txt",
            "Logs\\other.log",
        ];
        for f in ours.iter().chain(&others) {
            write_file(&(data.clone() + f), b"x");
        }
        assert_eq!(delete_own_data(&data), Vec::<String>::new());
        assert!(ours.iter().all(|f| !exists(&(data.clone() + f))));
        assert!(others.iter().all(|f| exists(&(data.clone() + f))));
        for f in others {
            delete_file(&(data.clone() + f));
        }
        delete_tree(&(data.clone() + "Backups\\world"));
        delete_own_data(&data);
        assert!(list_dirs(&data, "*").iter().all(|d| d == "Games"), "{:?}", list_dirs(&data, "*"));
    }

    #[test]
    fn only_deleted_files_leave_the_settings_copy() {
        let _t = test_data();
        let at = |f: &str| format!("{}Games\\{f}", data_dir());
        for f in ["steam_1.ini", "steam_2.ini"] {
            write_file(&at(f), b"x");
        }
        let before = game_files().unwrap();
        delete_file(&at("steam_1.ini"));
        assert_eq!(deleted_files(&before, &game_files().unwrap()), ["steam_1.ini"]);
        // A listing that missed a file that is there.
        assert_eq!(deleted_files(&before, &BTreeSet::new()), ["steam_1.ini"]);
        // The drive is gone.
        delete_tree(&(data_dir().to_string() + "Games"));
        assert!(game_files().is_none() && deleted_files(&before, &BTreeSet::new()).is_empty());
    }

    #[test]
    fn choices_that_cant_be_read_now_are_not_replaced_by_a_copy() {
        use std::os::windows::fs::OpenOptionsExt;
        let _t = test_data();
        let old = data_dir().to_string() + "Old\\Data\\";
        write_file(&(old.clone() + "Surreal.ini"), b"[App]\r\n");
        write_file(&(old.clone() + "Games\\steam_1.ini"), b"[Selection]\r\nProfile=2\r\n");
        write_file(&(old.clone() + "Games\\steam_1.custom.txt"), b"theirs");
        let mine = data_dir().to_string() + "Games\\steam_1";
        write_file(&(mine.clone() + ".ini"), b"[Selection]\r\nProfile=3\r\n");
        write_file(&(mine.clone() + ".custom.txt"), b"mine");
        let held = std::fs::File::options().read(true).share_mode(0).open(mine.clone() + ".ini").unwrap();
        assert!(import(Path::new(&old)).is_err());
        assert_eq!(read_text(&(mine.clone() + ".custom.txt")), "mine");
        drop(held);
        assert_eq!(import(Path::new(&old)), Ok((0, 1)));
    }

    #[test]
    fn choices_from_the_normal_version_are_only_read() {
        let _data = test_data();
        let old = data_dir().to_string() + "Old\\Data\\";
        mkdirs(&(old.clone() + "Games"));
        write_file(&(old.clone() + "Surreal.ini"), b"[App]\r\nTheme=light\r\n[ManualGames]\r\nmanual:a=C:\\a.exe\r\n");
        let game = b"[Selection]\r\nProfile=2\r\n[Picks]\r\nx=1\r\n[Applied]\r\nSignature=abc\r\n";
        write_file(&(old.clone() + "Games\\steam_1.ini"), game);
        write_file(&(old.clone() + "Games\\steam_1.custom.txt"), b"r.X=1");
        write_file(&(old.clone() + "Games\\steam_1.mysetup.Engine.ini"), b"[Selection]\r\nProfile=2\r\n");
        let from = PathBuf::from(&old);
        assert_eq!(import(&from), Ok((1, 0)));
        let mine = Ini::load(&(data_dir().to_string() + "Games\\steam_1.ini"));
        assert_eq!((mine.get("Selection", "Profile"), mine.get("Picks", "x")), ("2", "1"));
        assert_eq!(mine.get("Applied", "Signature"), "");
        assert_eq!(read_text(&(data_dir().to_string() + "Games\\steam_1.custom.txt")), "r.X=1");
        assert_eq!(app_get("ManualGames", "manual:a"), "C:\\a.exe");
        // A second time, choices made here stay.
        assert_eq!(import(&from), Ok((0, 1)));
        assert_eq!(read_file(&(old.clone() + "Games\\steam_1.ini")).as_deref(), Some(&game[..]));
        assert!(import(&from.join("Games")).is_err() && import(Path::new(data_dir())).is_err());
    }
}
