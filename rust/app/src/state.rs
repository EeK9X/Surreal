//! What Surreal does with the selected game, without a window: the views show a [`Current`], the window and the command
//! line change it with the functions here. Texts for the user come back as results; questions as a [`Question`].
use std::collections::BTreeMap;

use crate::apply::*;
use crate::base::*;
use crate::catalog::*;
use crate::engines::*;
use crate::games::{game_running, resolve_config};
use crate::live::*;
use crate::measure::*;
use crate::tools::*;
use crate::types::*;

/// Mark next to a game in the list. The numbers are in the games' files.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum Status {
    #[default]
    None,
    Applied,
    Verified,
    Warn,
}

/// What the last Apply put in the game, to show what has changed since.
#[derive(Clone, Debug, PartialEq)]
pub struct InGame {
    pub ever: bool,
    pub picks: BTreeMap<String, usize>,
    pub custom: String,
    pub live: bool,
    pub lock_file: bool,
    pub device_profile: bool,
    pub console: bool,
    pub when: u64,
}
impl Default for InGame {
    fn default() -> InGame {
        InGame {
            ever: false,
            picks: BTreeMap::new(),
            custom: String::new(),
            live: false,
            lock_file: true,
            device_profile: true,
            console: false,
            when: 0,
        }
    }
}

/// The selected game and everything the views show about it. Read from the disk in [`refresh`], never while drawing.
#[derive(Clone, Debug, Default)]
pub struct Current {
    pub game: Game,
    pub running: bool,
    pub selection: Selection,
    pub caps: Caps,
    pub applied: InGame,
    pub status: Status,
    pub entries: Vec<Entry>,
    /// Problems in the Advanced lines, one per line.
    pub entry_errors: String,
    pub report: Report,
    pub live: LiveState,
    /// Why the in-game check's helper didn't start.
    pub live_error: String,
    /// The game has anti-cheat now, but the in-game check is still in it.
    pub live_left: bool,
    /// The normal Surreal is at work in this game: why this version changes nothing there.
    pub normal_here: Option<String>,
    pub surreal_lines: bool,
    pub proof_on: bool,
    /// "yes", "no" or empty, from the last proof test.
    pub proof_result: String,
    /// Newest first.
    pub backups: Vec<String>,
    /// Oldest first.
    pub runs: Vec<Run>,
    pub upscalers: Vec<Upscaler>,
    pub ishimura: Ishimura,
    /// Surreal renamed Ishimura Patch's loader to dinput8.dll.
    pub ishimura_switched: bool,
    pub unity_log: UnityLog,
    pub reframework: bool,
    /// RE Engine shader cache in the game folder.
    pub shader_cache: String,
    /// Surreal holds the previous one.
    pub shader_saved: bool,
    /// My setup (Unreal games): the saved copy.
    pub my: MySetup,
    /// What's in the game's files now.
    pub my_state: MyState,
    /// The saved copy compared with Surreal's settings (`compare_profile`).
    pub compare: Vec<CmpRow>,
    pub compare_profile: Profile,
    /// Surreal's settings that "Add to Surreal" changes.
    pub target: Selection,
    /// `target` is the copy kept aside while Game's own or My setup is in use.
    pub target_aside: bool,
    /// The Advanced lines of `target`.
    pub target_typed: Vec<Typed>,
    /// The user's own lines in the files now (before saving), and "Engine.ini, Scalability.ini".
    pub my_now: usize,
    pub my_now_files: String,
    /// When the previous copy was saved, empty if there is none.
    pub my_previous: String,
}

/// A question the window asks before it goes on. Buttons from left to right; `main` is the highlighted one.
#[derive(Clone, Debug, PartialEq)]
pub struct Question {
    pub title: String,
    pub text: String,
    pub buttons: Vec<String>,
    pub main: Option<usize>,
}
fn question(title: &str, text: String, buttons: &[&str], main: Option<usize>) -> Question {
    Question { title: title.into(), text, buttons: buttons.iter().map(|b| b.to_string()).collect(), main }
}

fn game_ini(g: &Game) -> Ini {
    Ini::load(&game_file(g, ".ini"))
}

// ---- select and refresh ----

const UNREAD: &str =
    "Surreal couldn't read this game's saved choices, so it changed nothing. Another program may be using the file.";

pub fn load(game: Game) -> Current {
    let mut c = Current { running: game_running(&game), game, ..Current::default() };
    learn_caps(&mut c);
    read_choices(&mut c);
    refresh(&mut c);
    c
}
fn read_choices(c: &mut Current) {
    c.selection = load_selection(&c.game);
    c.selection.unread |= read_or_missing(&game_file(&c.game, ".applied-custom.txt")).is_err();
    c.applied = load_applied(&c.game);
}
/// An error when the saved choices couldn't be read when the game was selected: nothing may be saved or applied over
/// them. Tries again, and keeps the lines typed since.
pub fn choices_ready(c: &mut Current) -> Result<(), String> {
    if !c.selection.unread {
        return Ok(());
    }
    let was = c.selection.clone();
    read_choices(c);
    if c.selection.unread {
        c.selection = was;
        return Err(UNREAD.into());
    }
    c.selection.custom = add_typed(&c.selection.custom, &was.custom);
    if !was.launch_args.is_empty() {
        c.selection.launch_args = was.launch_args;
    }
    learn_caps(c);
    _ = save_selection(&c.game, &c.selection); // the next change says so if it can't
    refresh(c);
    Err("Surreal couldn't read this game's saved choices at first. They're here now, so make your last change again."
        .into())
}
/// After the game closed: what it can do, from the in-game check or its log.
pub fn learn_caps(c: &mut Current) {
    let mut caps = load_caps(&c.game);
    if read_live_caps(&c.game, &mut caps) || caps_from_log(&c.game, &mut caps) {
        save_caps(&c.game, &caps);
    }
    c.caps = load_caps(&c.game);
}

pub fn refresh(c: &mut Current) {
    let g = &c.game;
    let ini = game_ini(g);
    let on = |sec: &str, key: &str| ini.get(sec, key) == "1";
    if !g.anticheat.is_empty() {
        c.selection.live = false;
    }
    c.normal_here = normal_version_here(g);
    c.live = live_state(g);
    c.live_error = live_problem(&c.live);
    c.live_left = !g.anticheat.is_empty() && (c.live.installed || c.live.ours);
    c.surreal_lines = has_surreal_blocks(g);
    c.proof_on = proof_test_on(g);
    c.proof_result = ini.get("Proof", "Result").into();
    c.backups = list_backups(g);
    (c.entries, c.entry_errors) = build_entries(g, &c.selection, &c.caps);
    c.report = load_report(g, &c.entries);
    c.runs = load_runs(g);
    c.upscalers = game_upscalers(g, false);
    c.ishimura = ishimura_state(g);
    c.ishimura_switched = on("Ishimura", "Switched");
    c.unity_log = unity_log(g);
    let re = g.engine == Engine::Re;
    c.reframework = re && reframework_installed(g);
    c.shader_cache = if re { re_shader_cache(g) } else { String::new() };
    c.shader_saved = re && is_file(&(backups_dir(g) + "ShaderCache\\where.txt"));
    refresh_my_setup(c, &ini);
    c.status = status(&c.applied, &c.report);
    let f = game_file(&c.game, ".ini");
    if c.status != Status::None || is_file(&f) {
        ini_write(&f, "Status", "Value", Some(&(c.status as u8).to_string()));
    }
}
fn refresh_my_setup(c: &mut Current, ini: &Ini) {
    read_my_setup(c, ini);
    c.target_typed = if c.my.have { typed_lines(&c.game, &c.target.custom) } else { Vec::new() };
}
fn read_my_setup(c: &mut Current, ini: &Ini) {
    (c.my, c.my_state, c.compare) = Default::default();
    (c.my_now, c.target_aside) = (0, false);
    c.my_now_files.clear();
    c.my_previous.clear();
    c.target = c.selection.clone();
    let g = &c.game;
    if !g.unreal() {
        return;
    }
    c.my = mysetup_load(g);
    c.my_state = mysetup_state(g, &c.my);
    if c.my.have {
        c.target_aside = c.selection.profile == Profile::Game;
        if c.target_aside {
            c.target = surreal_settings(g, &c.selection);
        }
        let mut with = Selection { custom: String::new(), ..c.target.clone() };
        recommended_for_none(&mut with);
        c.compare_profile = detect_profile(&with, g, &c.caps);
        c.compare = mysetup_compare(g, &c.my, &with, &c.caps);
        let when = ini.u64("MySetup", "PreviousWhen");
        if when > 0 {
            c.my_previous = time_text(when);
        }
    } else {
        let now = mysetup_lines_now(g);
        c.my_now = now.len();
        c.my_now_files = files_of(&now);
    }
}
fn files_of(lines: &[MyLine]) -> String {
    let mut names: Vec<String> = Vec::new();
    for l in lines {
        let n = format!("{}.ini", l.file);
        if !names.contains(&n) {
            names.push(n);
        }
    }
    names.join(", ")
}
fn status(a: &InGame, r: &Report) -> Status {
    match () {
        () if !a.ever => Status::None,
        () if !r.ini_intact || r.have && r.overridden > 0 => Status::Warn,
        () if r.have => Status::Verified,
        () => Status::Applied,
    }
}
/// The mark of a game that isn't selected: what its last look gave.
pub fn status_of(g: &Game) -> Status {
    match game_ini(g).int("Status", "Value") {
        1 => Status::Applied,
        2 => Status::Verified,
        3 => Status::Warn,
        _ => Status::None,
    }
}

/// Other programs Surreal works with. Takes a moment: for a worker thread.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct OtherTools {
    /// SCSKiller's folder, empty if not found.
    pub scs: String,
    /// UuuClient.exe, empty if not found.
    pub uuu: String,
    /// UUU left a dump next to the game.
    pub uuu_dump: bool,
}
pub fn find_tools(g: Option<&Game>) -> OtherTools {
    OtherTools {
        scs: scs_folder(),
        uuu: g.filter(|g| g.unreal()).map_or(String::new(), |_| uuu_client()),
        uuu_dump: g.is_some_and(|g| !uuu_dump_path(g).is_empty()),
    }
}

// ---- what is applied ----

fn load_applied(g: &Game) -> InGame {
    let i = game_ini(g);
    // After uninstall or another settings folder the choices of the last Apply are still noted.
    if i.get("Applied", "Signature").is_empty() {
        return InGame { when: i.u64("Applied", "When"), ..InGame::default() };
    }
    InGame {
        ever: !i.get("Applied", "Signature").is_empty(),
        picks: i.pairs("AppliedPicks").into_iter().map(|(k, v)| (k, choice_number(&v))).collect(),
        custom: read_text(&game_file(g, ".applied-custom.txt")).replace("\r\n", "\n"),
        live: i.yes("Applied", "Live", false),
        lock_file: i.yes("Applied", "Lock", true),
        device_profile: i.yes("Applied", "DeviceProfile", true),
        console: i.yes("Applied", "Console", false),
        when: i.u64("Applied", "When"),
    }
}
/// A choice in a file or on the command line; anything odd is the game's own value.
pub fn choice_number(s: &str) -> usize {
    usize::try_from(atoi(s)).unwrap_or(0)
}
/// Every row the game has, with the choice in use.
fn all_picks(c: &Current) -> BTreeMap<String, usize> {
    let shown = TWEAKS.iter().filter(|t| tweak_available(t, &c.game, &c.caps).shown);
    shown.map(|t| (t.id.to_string(), effective_choice(t, &c.selection, &c.game, &c.caps))).collect()
}
/// Notes what is in the game now. False: Data can't be written.
fn save_applied(g: &Game, s: &Selection, picks: &BTreeMap<String, usize>) -> bool {
    let mut i = game_ini(g);
    let picks: Vec<_> = picks.iter().map(|(k, v)| (k.clone(), v.to_string())).collect();
    i.set_section("AppliedPicks", &picks);
    i.set_yes("Applied", "Live", s.live);
    i.set_yes("Applied", "Lock", s.lock_file);
    i.set_yes("Applied", "DeviceProfile", s.device_profile);
    i.set_yes("Applied", "Console", s.console);
    write_record(&mut i, g);
    let f = game_file(g, ".applied-custom.txt");
    let custom =
        if s.custom.is_empty() { delete_file(&f) } else { write_file(&f, &encode_text(&s.custom, Enc::Utf8Bom)) };
    let ok = i.save() && custom;
    settings_changed();
    ok
}
/// After Restore or a backup put back: nothing counts as applied.
fn forget_applied(c: &mut Current) {
    let mut i = game_ini(&c.game);
    i.set_section("AppliedPicks", &[]);
    for k in ["Signature", "Live", "Console"] {
        i.set("Applied", k, None);
    }
    i.set("Status", "Value", None);
    i.save();
    delete_file(&game_file(&c.game, ".applied-custom.txt"));
    settings_changed();
    c.applied = load_applied(&c.game);
    refresh(c);
}

/// Settings restored from a copy after an uninstall still say what was applied, but uninstall took it out of the games.
pub fn forget_reverted() {
    for g in recorded_games() {
        let mut i = game_ini(&g);
        if i.get("Applied", "Signature").is_empty() || touched(&g).any() {
            continue;
        }
        i.set_section("AppliedPicks", &[]);
        for k in ["Signature", "Live", "Console"] {
            i.set("Applied", k, None);
        }
        i.set("Status", "Value", None);
        i.save();
        delete_file(&game_file(&g, ".applied-custom.txt"));
        settings_changed();
    }
}
/// What uninstall needs to undo this game's changes without a scan. (Also where the settings were at the last Apply.)
pub fn remember_game(g: &Game) -> bool {
    let mut i = game_ini(g);
    write_record(&mut i, g);
    i.save()
}
/// Before anything of Surreal's goes into a game: its lines leave the settings folder used before, and the game goes on
/// record, so uninstall knows about it whatever happens next.
pub fn settle_game(g: &Game) -> Result<(), String> {
    not_shared(g)?;
    if g.unreal() {
        if game_running(g) {
            // Nothing is written then; the caller says why.
            return Ok(());
        }
        leave_old_folder(g)?;
    }
    if remember_game(g) { Ok(()) } else { Err(format!("Surreal couldn't save its notes in {}.", data_dir())) }
}
fn write_record(i: &mut Ini, g: &Game) {
    let engine = (g.engine as u8).to_string();
    for (k, v) in [
        ("Id", &g.id),
        ("Name", &g.name),
        ("Exe", &g.exe),
        ("BinDir", &g.bin_dir),
        ("ConfigDir", &g.config_dir),
        ("SavedDir", &g.saved_dir),
        ("Platform", &g.platform),
        ("Project", &g.project),
        ("InstallDir", &g.install_dir),
        ("Engine", &engine),
        ("DataDir", &g.data_dir),
    ] {
        i.set("Game", k, Some(v));
    }
}
fn read_record(i: &Ini) -> Option<Game> {
    let text = |k: &str| i.get("Game", k).to_string();
    let engine = usize::try_from(i.int("Game", "Engine")).ok().and_then(|n| Engine::ALL.get(n).copied());
    let g = Game {
        id: text("Id"),
        name: text("Name"),
        exe: text("Exe"),
        bin_dir: text("BinDir"),
        config_dir: text("ConfigDir"),
        saved_dir: text("SavedDir"),
        platform: text("Platform"),
        project: text("Project"),
        install_dir: text("InstallDir"),
        engine: engine.unwrap_or(Engine::Other),
        data_dir: text("DataDir"),
        ..Game::new()
    };
    (!g.id.is_empty()).then_some(g)
}

// ---- choices ----

pub fn tweak_changed(c: &Current, t: &Tweak) -> bool {
    tweak_available(t, &c.game, &c.caps).shown
        && effective_choice(t, &c.selection, &c.game, &c.caps) != c.applied.picks.get(t.id).copied().unwrap_or(0)
}
/// How many changes wait for Apply.
pub fn pending_count(c: &Current) -> usize {
    TWEAKS.iter().filter(|t| tweak_changed(c, t)).count() + pending_options(c)
}
fn pending_options(c: &Current) -> usize {
    let (s, a) = (&c.selection, &c.applied);
    let live = if c.game.anticheat.is_empty() { s.live != a.live } else { c.live_left };
    [
        trim(&s.custom.replace("\r\n", "\n")) != trim(&a.custom),
        live,
        a.ever && s.lock_file != a.lock_file,
        a.ever && s.device_profile != a.device_profile,
        a.ever && s.live && s.console != a.console,
    ]
    .into_iter()
    .filter(|&x| x)
    .count()
}
/// Saves the choices after the window changed `selection`. An error: the change wasn't kept.
pub fn save(c: &mut Current) -> Result<(), String> {
    let r = choices_ready(c).and_then(|()| save_selection(&c.game, &c.selection));
    refresh(c);
    r
}
pub fn set_pick(c: &mut Current, t: &Tweak, choice: usize) -> Result<(), String> {
    // All of them, so the others stay as they are when the profile becomes Custom.
    let pick = TWEAKS.iter().map(|x| (x.id.to_string(), effective_choice(x, &c.selection, &c.game, &c.caps))).collect();
    c.selection.pick = pick;
    c.selection.pick.insert(t.id.into(), choice);
    c.selection.profile = detect_profile(&c.selection, &c.game, &c.caps);
    save(c)
}
/// Ask this before [`set_profile`]; the second button goes on.
pub fn profile_question(c: &Current, p: Profile) -> Option<Question> {
    (p == Profile::Game && !trim(&c.selection.custom).is_empty()).then(|| {
        let text =
            "Game's own means nothing extra is written, so the lines you typed under Advanced are cleared as well.";
        question("Clear your Advanced lines too?", text.into(), &["Cancel", "Use Game's own"], Some(1))
    })
}
pub fn set_profile(c: &mut Current, p: Profile) -> Result<(), String> {
    c.selection.profile = p;
    c.selection.pick.clear();
    if p == Profile::Game {
        c.selection.custom.clear();
    }
    save(c)
}
/// Back to what was last applied. The text for the user.
pub fn discard(c: &mut Current) -> Result<&'static str, String> {
    let (s, a) = (&mut c.selection, &c.applied);
    s.pick = TWEAKS.iter().map(|t| (t.id.to_string(), a.picks.get(t.id).copied().unwrap_or(0))).collect();
    s.live = a.live;
    if a.ever {
        (s.lock_file, s.device_profile, s.console) = (a.lock_file, a.device_profile, a.console);
    }
    s.custom.clone_from(&a.custom);
    s.profile = detect_profile(s, &c.game, &c.caps);
    if s.profile != Profile::Custom {
        s.pick.clear();
    }
    save(c).map(|()| "Back to what's in the game now.")
}
/// None: the game has anti-cheat.
pub fn toggle_live(c: &mut Current, on: bool) -> Option<Result<&'static str, String>> {
    if !c.game.anticheat.is_empty() {
        return None;
    }
    c.selection.live = on;
    let text =
        if on { "The in-game check turns on when you apply." } else { "The in-game check is removed when you apply." };
    Some(save(c).map(|()| text))
}

// ---- apply ----
// The window asks live_question, then folder_question, then runs live_install in a thread when needs_live says so
// (live_failed if that went wrong), then calls apply.

/// This version changes nothing in a game where the normal Surreal is at work.
fn not_shared(g: &Game) -> Result<(), String> {
    normal_version_here(g).map_or(Ok(()), Err)
}

/// A fix that only works inside the running game, with the in-game check off: offered once per game. Esc asks again
/// next time; both buttons go through [`live_answer`].
pub fn live_question(c: &Current) -> Option<Question> {
    let g = &c.game;
    if !g.unreal() || c.selection.live || !g.anticheat.is_empty() || game_ini(g).yes("Selection", "LiveAsked", false) {
        return None;
    }
    let t = TWEAKS.iter().find(|t| t.flags & flag::LIVE != 0 && effective_choice(t, &c.selection, g, &c.caps) > 0)?;
    let text = format!(
        "{} only works when it's set inside the running game. The in-game check does that every time you play (it downloads a free helper, UE4SS, once).",
        t.title
    );
    Some(question("Turn on the in-game check too?", text, &["Apply without it", "Turn on and apply"], Some(1)))
}
pub fn live_answer(c: &mut Current, turn_on: bool) {
    ini_write(&game_file(&c.game, ".ini"), "Selection", "LiveAsked", Some("1"));
    if turn_on {
        c.selection.live = true;
        _ = save(c); // Apply made sure the choices are read
    }
}
/// The game hasn't made its settings folder yet.
pub fn folder_question(c: &Current) -> Option<Question> {
    (!c.game.config_confirmed).then(|| {
        let text = format!(
            "The game hasn't created its settings folder. Surreal can write to the usual place ({}), but the safest way is to start the game once first so Surreal can confirm where it keeps them.",
            c.game.config_dir
        );
        let title = "Surreal hasn't seen this game's settings yet";
        question(title, text, &["Cancel", "Apply anyway", "Start and find it"], Some(2))
    })
}
/// Apply has to install the in-game check first.
pub fn needs_live(c: &Current) -> bool {
    let g = &c.game;
    g.unreal()
        && c.selection.live
        && g.anticheat.is_empty()
        && !live_state(g).installed
        && normal_version_here(g).is_none()
}
/// The in-game check couldn't be installed: it stays off and the other settings are applied as usual.
pub fn live_failed(c: &mut Current) {
    c.selection.live = false;
    _ = save(c); // Apply made sure the choices are read
}

#[derive(Clone, Debug, Default)]
pub struct Done {
    pub text: String,
    /// Something the user should know although it worked ("Applied, with a note"); empty: nothing.
    pub note: String,
    pub count: usize,
    pub files: Vec<String>,
}
/// Writes the choices into the game. After an error too, `c` shows what is in the game now.
/// `live_added`: the in-game check went in just before, for this Apply. When that fails, it comes out again.
pub fn apply(c: &mut Current, live_added: bool) -> Result<Done, String> {
    let mut r = if c.selection.unread { Err(UNREAD.into()) } else { settle_game(&c.game) }
        .and_then(|()| apply_game(&c.game, &c.selection, &c.caps));
    if live_added
        && let Err(e) = &mut r
        && let Err(more) = live_remove(&c.game)
    {
        *e += &format!("\n\n{more}");
    }
    let mut noted = true;
    if r.is_ok() {
        noted = save_applied(&c.game, &c.selection, &all_picks(c));
        c.applied = load_applied(&c.game);
    }
    refresh(c);
    let r = r?;
    let mut note = r.note.clone();
    if !noted {
        let more = format!("Surreal couldn't save its notes about this game in {}.", data_dir());
        note = if note.is_empty() { more } else { format!("{note}\n\n{more}") };
    }
    Ok(Done { text: applied_text(&r), note, count: r.count, files: r.files })
}
/// "1 setting", "3 settings".
pub fn counted(n: usize, what: &str) -> String {
    format!("{n} {what}{}", if n == 1 { "" } else { "s" })
}
fn applied_text(r: &Applied) -> String {
    let by_play = "Start-up options work when you start the game with Play here.";
    match (r.count, r.args) {
        (0, 0) => format!("{}.", r.summary),
        (1, 0) => "Applied 1 setting. It takes effect next time the game starts.".into(),
        (n, 0) => format!("Applied {n} settings. They take effect next time the game starts."),
        (0, a) => format!("Set {}. {by_play}", counted(a, "start-up option")),
        (n, a) => format!("Applied {} and {}. {by_play}", counted(n, "setting"), counted(a, "start-up option")),
    }
}

/// Start-up options from what was last applied: choices that aren't applied yet don't count, the same as the files.
pub fn play_args(c: &Current) -> String {
    let s = Selection {
        profile: Profile::Custom,
        pick: TWEAKS.iter().map(|t| (t.id.to_string(), c.applied.picks.get(t.id).copied().unwrap_or(0))).collect(),
        custom: c.applied.custom.clone(),
        ..c.selection.clone()
    };
    launch_args_for(&s, &build_entries(&c.game, &s, &c.caps).0)
}
/// Before every start: a game with anti-cheat never starts with Surreal's mod still in it.
pub fn before_play(c: &mut Current) -> Result<(), String> {
    if c.live_left {
        live_remove(&c.game)
            .map_err(|e| format!("{e}\n\n{} has anti-cheat now, so Surreal won't start it like this.", c.game.name))?;
        refresh(c);
    }
    Ok(())
}

/// What to tell the user after the selected game closed.
#[derive(Clone, Debug, PartialEq)]
pub enum AfterPlay {
    Nothing,
    /// The proof test is on; the answer goes to [`proof_end`].
    Ask(Question),
    /// All went well.
    Good(String),
    /// Something needs a look.
    Look(String),
    /// Surreal's lines are gone.
    Gone(&'static str),
}
/// `launched`: when Surreal itself started this game, if it did.
pub fn game_closed(c: &mut Current, launched: Option<u64>) -> AfterPlay {
    learn_caps(c);
    refresh(c);
    let g = &c.game;
    if c.proof_on && !g.unreal() {
        return AfterPlay::Ask(question(
            "Did a frame-rate counter appear?",
            "With the proof test on, the game should have shown its own frame-rate counter in a corner of the screen."
                .into(),
            &["Ask me later", "No counter", "Yes, I saw it"],
            Some(2),
        ));
    }
    // Ishimura Patch writes its log at each start, unless its logging is off: no new log means it didn't load.
    let p = &c.ishimura;
    let logs = || p.ini.is_empty() || Ini::load(&p.ini).get_or("Advanced", "Logging", "1") != "0";
    let no_log = launched.is_some_and(|t| p.log.is_empty() || p.log_time.saturating_add(50_000_000) < t);
    if p.installed && no_log && ishimura_game(g) && logs() {
        return AfterPlay::Look("Ishimura Patch didn't load: it wrote no log. EA app copies of the game need its other loader name: see Tools.".into());
    }
    if c.proof_on {
        return AfterPlay::Ask(question(
            "How did the game look?",
            "With the proof test on, the game should have looked very blurry (25% resolution).".into(),
            &["Ask me later", "It looked normal", "It looked blurry"],
            Some(2),
        ));
    }
    checked_text(&c.report, c.applied.ever, g.unreal())
}
fn checked_text(r: &Report, applied: bool, unreal: bool) -> AfterPlay {
    let total = r.confirmed + r.overridden + r.absent;
    match () {
        () if r.have && r.overridden > 0 => AfterPlay::Look(format!(
            "Checked: {} of {total} confirmed, {} overridden by the game. See Verify.",
            r.confirmed, r.overridden
        )),
        () if r.have => AfterPlay::Good(format!("Checked: {} of {total} settings confirmed in the game.", r.confirmed)),
        () if applied && !r.ini_intact && unreal => {
            AfterPlay::Gone("The game removed Surreal's lines from Engine.ini. See Overview.")
        }
        () if applied && !r.ini_intact => {
            AfterPlay::Gone("A game update replaced Surreal's settings file. Apply again.")
        }
        () => AfterPlay::Nothing,
    }
}

/// A settings folder found by starting the game or picked by hand. The caller then loads the game again.
pub fn use_config_folder(g: &mut Game, dir: &str) {
    app_set("ConfigFolders", &g.id, Some(dir));
    resolve_config(g);
}

// ---- proof test ----

pub fn proof_start(c: &mut Current) -> Result<(), String> {
    not_shared(&c.game)?;
    // So uninstall can turn the test off even if nothing was applied.
    let r = settle_game(&c.game).and_then(|()| proof_test(&c.game, true));
    c.applied = load_applied(&c.game);
    refresh(c);
    r
}
/// `seen`: the game showed it reads the file; None: the test was canceled.
pub fn proof_end(c: &mut Current, seen: Option<bool>) -> Result<ProofResult, String> {
    let r = settle_game(&c.game).and_then(|()| proof_test(&c.game, false));
    c.applied = load_applied(&c.game);
    if let (Ok(()), Some(s)) = (&r, seen) {
        ini_write(&game_file(&c.game, ".ini"), "Proof", "Result", Some(if s { "yes" } else { "no" }));
    }
    refresh(c);
    r?;
    Ok(match seen {
        None => ProofResult::Text("Proof test is off."),
        Some(true) => ProofResult::Text("Proven: the game reads Surreal's settings file. The proof test is off."),
        Some(false) if c.game.unreal() => ProofResult::Tell(question(
            "The game didn't read the file",
            format!(
                "This game doesn't read Engine.ini from {}. Let Surreal find the right folder by starting the game (Tools), or use UUU, which sets the values in the running game.",
                c.game.config_dir
            ),
            &["Close", "Open Tools"],
            Some(1),
        )),
        Some(false) => {
            let mut t = String::from(
                "This game doesn't read user.cfg, so the settings Surreal writes there have no effect. The stutter check and the tools still work.",
            );
            if ishimura_game(&c.game) {
                t += " For Dead Space, Ishimura Patch's own settings still apply.";
            }
            ProofResult::Tell(question("The game ignored the file", t, &["OK"], Some(0)))
        }
    })
}
#[derive(Clone, Debug, PartialEq)]
pub enum ProofResult {
    Text(&'static str),
    Tell(Question),
}

// ---- restore, backups ----

pub fn restore_question(c: &Current) -> Question {
    let n = &c.game.name;
    let mut text = if c.game.unreal() {
        format!(
            "Surreal takes all of its lines out of {n}'s settings files, unlocks them and removes the in-game check. A backup is made first."
        )
    } else {
        format!(
            "Surreal puts back every line it changed in {n}'s files and removes the files it created. A backup is made first."
        )
    };
    if !trim(&c.selection.custom).is_empty() {
        text += " The lines you typed under Advanced are cleared as well.";
    }
    question("Restore the game's own settings?", text, &["Cancel", "Restore"], None)
}
pub fn restore(c: &mut Current) -> Result<String, String> {
    match restore_game(&c.game, true) {
        Err(e) => {
            refresh(c);
            Err(e)
        }
        Ok(r) => {
            if c.selection.unread {
                c.selection = load_selection(&c.game); // the start-up options and switches stay
            }
            let s = &mut c.selection;
            (s.live, s.profile) = (false, Profile::Game);
            s.custom.clear();
            s.pick.clear();
            let saved = save_selection(&c.game, &c.selection);
            forget_applied(c);
            let note = [r.note, saved.err().unwrap_or_default()].join(" ");
            Ok(with_note("The game's own settings are back.", trim(&note)))
        }
    }
}
fn with_note(text: &str, note: &str) -> String {
    if note.is_empty() { text.into() } else { format!("{text} {note}") }
}
pub fn put_back_backup(c: &mut Current, stamp: &str) -> Result<String, String> {
    not_shared(&c.game)?;
    let r = restore_backup(&c.game, stamp);
    // Also when it stopped halfway: Surreal's settings are out then.
    if game_ini(&c.game).get("Applied", "Signature").is_empty() {
        forget_applied(c);
    } else {
        refresh(c);
    }
    r.map(|()| "Backup restored.".into())
}

// ---- My setup (Unreal games) ----

/// The three ways to run a game.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Setup {
    GamesOwn,
    Mine,
    Surreals,
}

/// Surreal's own choices are kept aside while Game's own or My setup is in the game, and come back with "Surreal's
/// settings".
fn aside(g: &Game) -> Game {
    Game { id: format!("{}~surreal", g.id), ..g.clone() }
}
fn recommended_for_none(s: &mut Selection) {
    if s.profile == Profile::Game {
        s.profile = Profile::Recommended;
        s.pick.clear();
    }
}
/// Advanced lines and start-up options typed while Game's own or My setup is in the game go to Surreal's settings, where
/// they work.
fn keep_typed(g: &Game, now: &Selection) -> Result<(), String> {
    if trim(&now.custom).is_empty() && now.launch_args.is_empty() {
        return Ok(());
    }
    let mut s = surreal_settings(g, now);
    s.custom = add_typed(&s.custom, &now.custom);
    if !now.launch_args.is_empty() {
        s.launch_args = now.launch_args.clone();
    }
    save_selection(&aside(g), &s)
}
/// Only a [Section], not a line with its section in front.
fn is_custom_header(l: &str) -> bool {
    let l = trim(l);
    l.len() > 2 && l.starts_with('[') && l.find(']') == Some(l.len() - 1)
}
/// Each line goes under the section it was typed under: a [Section] line counts for all the lines after it.
fn add_typed(to: &str, typed: &str) -> String {
    let is_header = is_custom_header;
    let mut all = split_lines(to);
    let mut sec = String::new();
    for l in split_lines(typed) {
        if is_header(&l) {
            sec = trim(&l).into();
        } else if !trim(&l).is_empty() {
            // The end of the last part with this header; the lines before the first header have none.
            let (mut end, mut cur, mut there) = (None, String::new(), false);
            for (i, x) in all.iter().enumerate() {
                if is_header(x) {
                    cur = trim(x).into();
                } else if ieq(&cur, &sec) && trim(x) == trim(&l) {
                    there = true;
                }
                if ieq(&cur, &sec) && !trim(x).is_empty() {
                    end = Some(i + 1);
                }
            }
            if there {
                continue;
            }
            let at = end.unwrap_or_else(|| {
                if sec.is_empty() {
                    return 0;
                }
                while all.last().is_some_and(|x| trim(x).is_empty()) {
                    all.pop();
                }
                all.push(sec.clone());
                all.len()
            });
            all.insert(at, l);
        }
    }
    while all.last().is_some_and(|x| trim(x).is_empty()) {
        all.pop();
    }
    all.join("\n")
}
/// The choices kept aside, else the current ones.
fn surreal_settings(g: &Game, now: &Selection) -> Selection {
    let a = aside(g);
    let mut s = if is_file(&game_file(&a, ".ini")) { load_selection(&a) } else { now.clone() };
    recommended_for_none(&mut s);
    s
}

pub fn mysetup_save_question(c: &Current) -> Option<Question> {
    c.my.have.then(|| {
        let text = format!(
            "Surreal replaces My setup with {}'s files as they are now. The current copy is kept as the previous copy, so you can put it back.",
            c.game.name
        );
        question("Save My setup again?", text, &["Cancel", "Save again"], Some(1))
    })
}
/// Only reads the game's files. The number of lines, for [`saved_text`].
pub fn mysetup_save(c: &mut Current) -> Result<usize, String> {
    // The normal version's lines would count as the user's own.
    not_shared(&c.game)?;
    let n = crate::apply::mysetup_save(&c.game)?;
    refresh(c);
    Ok(n)
}
pub fn saved_text(lines: usize) -> String {
    match lines {
        0 => "Saved My setup. The game's files have no lines of your own yet.".into(),
        n => format!("Saved My setup: {n} of your lines. Nothing in the game changed."),
    }
}
pub fn mysetup_previous_question(c: &Current) -> Option<Question> {
    (!c.my_previous.is_empty()).then(|| {
        let text = format!(
            "My setup goes back to the copy saved {}. The current copy becomes the previous one, so this can be undone the same way. Nothing in the game changes until you switch to My setup.",
            c.my_previous
        );
        question("Put back the previous copy?", text, &["Cancel", "Put back"], Some(1))
    })
}
pub fn mysetup_previous(c: &mut Current) -> Result<&'static str, String> {
    let r = mysetup_put_back_previous(&c.game);
    refresh(c);
    r.map(|()| "The previous copy of My setup is back.")
}

/// Edits made by hand after saving would be overwritten or switched off only in part: offer to save them first.
/// Buttons: cancel, switch anyway, save and then switch.
pub fn mysetup_unsaved_question(c: &Current) -> Option<Question> {
    (!c.my_state.matches && !c.my_state.mine_off && !c.my_state.surreal).then(|| {
        let text = format!(
            "You changed {}'s settings files after saving My setup. Save these changes as My setup first?",
            c.game.name
        );
        let buttons = ["Cancel", "Switch anyway", "Save, then switch"];
        question("Save your changes first?", text, &buttons, Some(2))
    })
}
pub fn mysetup_switch_question(c: &Current, to: Setup) -> Question {
    let files: Vec<String> = c.my.files.iter().map(|f| format!("{f}.ini")).collect();
    let files = if files.is_empty() { "its settings files".into() } else { files.join(", ") };
    let (title, text, go) = match to {
        Setup::GamesOwn => (
            "Use the game's own settings?",
            format!(
                "Surreal takes its own lines out, and your {} saved lines in {files} are switched off (kept in the file, not deleted). Choose My setup any time to turn them back on.",
                c.my.lines.len()
            ),
            "Use game's own",
        ),
        Setup::Mine => (
            "Put My setup back?",
            format!(
                "Surreal takes its own lines out and puts your saved {files} back exactly as they were when you saved them ({}).",
                time_text(c.my.when)
            ),
            "Use My setup",
        ),
        Setup::Surreals => (
            "Use Surreal's settings?",
            format!(
                "Your saved lines are switched off (kept in the file, not deleted), then Surreal applies its {} profile on the game's own settings.",
                detect_profile(&surreal_settings(&c.game, &c.selection), &c.game, &c.caps).name()
            ),
            "Use Surreal's",
        ),
    };
    let text = format!(
        "{text}\n\nYour mods and game files are not touched: only the settings files change. A backup is made first."
    );
    question(title, text, &["Cancel", go], Some(1))
}
/// For [`Setup::Surreals`] the choices are ready afterwards and the text is empty: the caller applies them next, with
/// the questions Apply always asks.
pub fn mysetup_switch(c: &mut Current, to: Setup) -> Result<String, String> {
    if game_running(&c.game) {
        c.running = true;
        return Err("Close the game first.".into());
    }
    not_shared(&c.game)?;
    choices_ready(c)?;
    // Without them on disk nothing changes: the current choices are cleared below.
    if c.selection.profile == Profile::Game {
        keep_typed(&c.game, &c.selection)?;
    } else {
        save_selection(&aside(&c.game), &c.selection)?;
    }
    let back = surreal_settings(&c.game, &c.selection);
    if back.unread {
        return Err(UNREAD.into());
    }
    // Surreal's lines and the in-game check come out, lines that were switched off come back on.
    let note = match restore_game(&c.game, true) {
        Ok(r) => r.note,
        Err(e) => {
            refresh(c);
            return Err(e);
        }
    };
    if let Err(e) = settle_game(&c.game).and_then(|()| mysetup_use(&c.game, to == Setup::Mine)) {
        forget_applied(c);
        return Err(e);
    }
    c.selection = Selection {
        profile: Profile::Game,
        lock_file: back.lock_file,
        device_profile: back.device_profile,
        ..Selection::default()
    };
    if to == Setup::Surreals {
        c.selection = back;
    }
    let saved = save_selection(&c.game, &c.selection);
    forget_applied(c);
    let note = trim(&[note, saved.err().unwrap_or_default()].join(" ")).to_string();
    Ok(match to {
        Setup::GamesOwn => {
            with_note("The game's own settings are in use. Your lines are switched off, not deleted.", &note)
        }
        Setup::Mine => with_note("My setup is back in the game. Surreal adds nothing.", &note),
        Setup::Surreals => note,
    })
}

/// An Advanced line with what it sets: nothing for a header, a comment or a line Surreal can't use.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Typed {
    line: String,
    sets: Vec<Entry>,
}
fn typed_lines(g: &Game, custom: &str) -> Vec<Typed> {
    let mut sec = String::new();
    let read = |l: String| {
        let mut sets = Vec::new();
        if is_custom_header(&l) {
            sec.clone_from(&l);
        } else if !trim(&l).is_empty() {
            parse_lines(&format!("{sec}\n{l}"), g, "custom", &mut sets);
        }
        Typed { line: l, sets }
    };
    split_lines(custom).into_iter().map(read).collect()
}
/// The line does what this row does, however it is written: under a [Section] line or with the section in front.
fn sets_row(t: &Typed, r: &CmpRow) -> bool {
    let Some(e) = t.sets.first() else { return ieq(trim(&t.line), &mysetup_custom_line(r)) };
    let (file, sec) = if r.cvar { ("Engine", "SystemSettings") } else { (&*r.file, &*r.section) };
    ieq(&e.file, file) && ieq(&e.section, sec) && ieq(&e.key, &r.key) && ieq(&e.value, trim(&r.mine))
}
/// The row's own value is one of Surreal's Advanced lines already.
pub fn mysetup_added(c: &Current, r: &CmpRow) -> bool {
    c.target_typed.iter().any(|t| sets_row(t, r))
}
fn target_ready(c: &mut Current) -> Result<(), String> {
    choices_ready(c)?;
    if c.target.unread {
        refresh(c); // tries the kept-aside copy again
    }
    if c.target.unread { Err(UNREAD.into()) } else { Ok(()) }
}
/// The kept-aside choices, or the current ones (then Apply writes them).
fn save_target(c: &mut Current) -> Result<(), String> {
    c.target.profile = detect_profile(&c.target, &c.game, &c.caps);
    let r = if c.target_aside {
        save_selection(&aside(&c.game), &c.target)
    } else {
        c.selection = c.target.clone();
        save_selection(&c.game, &c.selection)
    };
    refresh(c);
    r
}
/// "Add to Surreal": the rows' own values become Advanced lines. None: nothing to add.
pub fn mysetup_add(c: &mut Current, rows: &[CmpRow]) -> Result<Option<String>, String> {
    target_ready(c)?;
    let mut n = 0;
    for r in rows {
        if matches!(r.kind, CmpKind::Diff | CmpKind::Mine) && !mysetup_added(c, r) {
            c.target.custom = add_typed(&c.target.custom, &mysetup_custom_line(r));
            n += 1;
        }
    }
    if n == 0 {
        return Ok(None);
    }
    let aside = c.target_aside;
    save_target(c)?;
    Ok(Some(added_text(n, aside)))
}
fn added_text(n: usize, aside: bool) -> String {
    let what = match n {
        1 => "Added to Surreal's settings.".into(),
        n => format!("Added {n} of your lines to Surreal's settings."),
    };
    what + if aside {
        " They're used when you switch to Surreal's settings."
    } else {
        " Apply to write them into the game."
    }
}
pub fn mysetup_remove(c: &mut Current, r: &CmpRow) -> Result<&'static str, String> {
    target_ready(c)?;
    let left: Vec<&str> = c.target_typed.iter().filter(|t| !sets_row(t, r)).map(|t| &*t.line).collect();
    c.target.custom = if left.iter().all(|l| trim(l).is_empty()) { String::new() } else { left.join("\n") };
    save_target(c)?;
    Ok("Taken out of Surreal's settings.")
}

// ---- other engines ----

pub fn switch_ishimura(c: &mut Current) -> Result<&'static str, String> {
    let r = settle_game(&c.game).and_then(|()| ishimura_switch_loader(&c.game));
    refresh(c);
    r.map(|()| "Done. Start the game; Ishimura Patch writes its log if it loaded.")
}
pub fn rebuild_cache(c: &mut Current) -> Result<&'static str, String> {
    let r = settle_game(&c.game).and_then(|()| re_rebuild_shader_cache(&c.game));
    refresh(c);
    r.map(|()| "Moved. The game builds a fresh shader cache next time it starts.")
}
pub fn restore_cache(c: &mut Current) -> Result<&'static str, String> {
    let r = re_restore_shader_cache(&c.game);
    refresh(c);
    r.map(|()| "The old shader cache is back.")
}

// ---- stutter check ----

/// The settings in effect, as a name for a measurement.
pub fn run_label(c: &Current) -> String {
    let mine = c.my.have && !c.my_state.mine_off && !c.my.lines.is_empty();
    if !c.applied.ever || !has_surreal_blocks(&c.game) {
        let name = match (mine, c.my_state.matches) {
            (true, true) => "My setup",
            (true, false) => "My setup (changed)",
            _ => "Game's own",
        };
        return name.into();
    }
    if pending_count(c) > 0 {
        return format!("Surreal, applied {}", time_text(c.applied.when));
    }
    let p = detect_profile(&c.selection, &c.game, &c.caps).name();
    if mine { format!("{p} + your lines") } else { p.into() }
}
/// Measures and returns when the minute is over: for a worker thread. `started`: PresentMon runs now. `wanted` is
/// asked before the run is saved: false when the user stopped it.
pub fn measure(g: &Game, label: &str, started: &dyn Fn(), wanted: &dyn Fn() -> bool) -> Result<Run, String> {
    let dir = data_dir().to_string() + "Measure\\";
    // Leftovers; one that a stopped PresentMon still writes just stays. That is why every run has a file of its own.
    for f in list_files(&dir, "run-*.csv") {
        delete_file(&(dir.clone() + &f));
    }
    let csv = format!("{dir}run-{}.csv", now_ft());
    let r = measure_capture(g, &csv, started).and_then(|()| {
        analyze_frames(&csv, file_part(&g.exe), f64::from(MEASURE_LEAD)).map_err(|e| {
            let closed = "The game closed before the minute was up. Nothing was saved.";
            if game_running(g) { e } else { closed.into() }
        })
    });
    delete_file(&csv);
    let run = Run { when: now_ft(), label: label.into(), ..r? };
    if wanted() && !save_run(g, &run) {
        return Err(
            "Measured, but Surreal couldn't save the result. Another program may be using its file of earlier results."
                .into(),
        );
    }
    Ok(run)
}
pub fn measured_text(r: &Run) -> String {
    let a_minute = if r.seconds > 0.0 { (f64::from(r.stutters) * 60.0 / r.seconds).round() } else { 0.0 };
    format!("Measured: {a_minute} stutters a minute, {:.0} fps on average. Results are on Verify.", r.avg_fps)
}

// ---- uninstall ----

/// A game with something of Surreal's in it.
#[derive(Clone, Debug, Default)]
pub struct Touched {
    pub game: Game,
    pub lines: bool,
    pub live: bool,
    /// Ishimura Patch's loader has the other name.
    pub switched: bool,
}
impl Touched {
    fn any(&self) -> bool {
        self.lines || self.live || self.switched
    }
}
fn touched(g: &Game) -> Touched {
    let live = live_state(g);
    Touched {
        lines: has_surreal_blocks(g)
            || proof_test_on(g)
            || g.unreal() && mysetup_state(g, &MySetup::default()).mine_off,
        live: g.unreal() && (live.installed || live.ours),
        // Not when the user named it back or took the patch out.
        switched: game_ini(g).yes("Ishimura", "Switched", false) && {
            let i = ishimura_state(g);
            i.installed && ieq(&i.loader, "dinput8.dll")
        },
        game: g.clone(),
    }
}
/// Every game Surreal's notes name that still has something of it.
pub fn touched_games() -> Vec<Touched> {
    recorded_games().iter().map(touched).filter(Touched::any).collect()
}
fn unreadable_records() -> Vec<String> {
    let dir = data_dir().to_string() + "Games\\";
    let files = [list_files(&dir, "*.ini"), list_files(&dir, "*.orig.txt")].concat();
    files.into_iter().map(|f| dir.clone() + &f).filter(|p| read_existing(p).is_err()).collect()
}
/// Games on a drive that isn't there, with something of Surreal's in them. Each counts once: whoever uninstalls again
/// after reading about it goes on without that game.
fn games_away() -> Vec<String> {
    let gone = |p: &str| p.get(1..3) == Some(":\\") && !is_dir(&p[..3]);
    let mut out = Vec::new();
    for g in recorded_games() {
        let mut i = game_ini(&g);
        let applied = !i.get("Applied", "Signature").is_empty();
        let in_game = i.yes("Applied", "Live", false) || i.yes("Ishimura", "Switched", false) || !g.unreal() && applied;
        let away = in_game && [&g.exe, &g.install_dir].iter().any(|p| gone(p)) || applied && gone(&g.config_dir);
        if away && !i.yes("Uninstall", "DriveAway", false) {
            i.set_yes("Uninstall", "DriveAway", true);
            i.save();
            out.push(g.name);
        }
    }
    out
}
fn recorded_games() -> Vec<Game> {
    let dir = data_dir().to_string() + "Games\\";
    let mut out = Vec::new();
    for f in list_files(&dir, "*.ini") {
        if let Some(g) = read_record(&Ini::load(&(dir.clone() + &f)))
            // Only the game's own notes: a renamed copy would undo it twice.
            && ieq(&game_file(&g, ".ini"), &(dir.clone() + &f))
        {
            out.push(g);
        }
    }
    out
}
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct Undone {
    pub games: usize,
    pub live: usize,
}
/// Takes everything of Surreal's out of all games. On an error, Data must stay: it has the only record of what is left.
pub fn undo_all() -> Result<Undone, String> {
    let (unread, away) = (unreadable_records(), games_away());
    if !unread.is_empty() {
        return Err(format!(
            "Surreal couldn't read its notes about some games, so it can't clean them up. Is another program using these files?\n{}",
            bullets(&unread.iter().map(String::as_str).collect::<Vec<_>>())
        ));
    }
    if !away.is_empty() {
        return Err(format!(
            "The drive with these games isn't connected, and they still have files of Surreal's:\n{}\n\nConnect it and uninstall again. If that drive is gone for good, just uninstall again.",
            bullets(&away.iter().map(String::as_str).collect::<Vec<_>>())
        ));
    }
    let games = touched_games();
    // Their files are changed, and the in-game check's DLL is loaded into them.
    let open: Vec<&str> = games.iter().filter(|t| game_running(&t.game)).map(|t| t.game.name.as_str()).collect();
    if !open.is_empty() {
        return Err(format!("Close these games first:\n{}", bullets(&open)));
    }
    let (mut done, mut problems) = (Undone::default(), Vec::new());
    for t in &games {
        let g = &t.game;
        let mut undo = |r: Result<(), String>| match r {
            Ok(()) => true,
            Err(e) => {
                problems.push(format!("{}: {e}", g.name));
                false
            }
        };
        let mut out = false;
        if t.lines {
            out |= undo(restore_game(g, true).map(drop));
        }
        if t.switched {
            out |= undo(ishimura_switch_loader(g));
        }
        done.games += usize::from(out);
        if t.live {
            // Restore took it out already, unless it couldn't.
            let left = live_state(g);
            done.live += usize::from(!(left.installed || left.ours) || undo(live_remove(g)));
        }
    }
    let text: String = problems.iter().map(|p| format!("\n{p}")).collect();
    log_line(&format!("Uninstall: reverted {}, live removed {}{text}", done.games, done.live));
    if problems.is_empty() { Ok(done) } else { Err(format!("Some things couldn't be finished:{text}")) }
}
/// "\u{2022} name" lines, as in the uninstall question.
pub fn bullets(names: &[&str]) -> String {
    names.iter().map(|n| format!("  \u{2022} {n}")).collect::<Vec<_>>().join("\n")
}

#[cfg(test)]
mod tests {
    use super::*;

    fn game() -> Game {
        Game {
            id: "manual:abc".into(),
            name: "Käse = \"Quest\"".into(),
            exe: "C:\\Games\\Q\\q.exe".into(),
            config_dir: "C:\\Q\\Saved\\Config\\Windows\\".into(),
            engine: Engine::Frostbite,
            ..Game::new()
        }
    }

    #[test]
    fn a_game_comes_back_from_its_notes() {
        let _t = test_data();
        let g = game();
        assert!(remember_game(&g));
        // Other files in the folder: kept-aside choices, a copy, an empty and a broken one.
        let dir = data_dir().to_string() + "Games\\";
        copy_file(&game_file(&g, ".ini"), &(dir.clone() + "copy of it.ini"));
        write_file(&(dir.clone() + "manual_abc_surreal.ini"), b"[Selection]\r\nProfile=2\r\n");
        write_file(&(dir.clone() + "empty.ini"), b"");
        write_file(&(dir.clone() + "broken.ini"), b"[Game\r\nId\r\n\xff\xfe=\0");
        assert_eq!(recorded_games(), [g]);
        let odd = Ini::parse("[Game]\r\nId=x\r\nEngine=99\r\n");
        assert_eq!(read_record(&odd).unwrap().engine, Engine::Other);
        assert_eq!(read_record(&Ini::parse("[Game]\r\nName=x\r\n")), None);
    }

    #[test]
    fn applied_choices_come_back_and_keep_the_rest() {
        let _t = test_data();
        let g = game();
        assert_eq!(load_applied(&g), InGame::default());
        let f = game_file(&g, ".ini");
        write_file(
            &f,
            b"[Selection]\r\nProfile=2\r\n[AppliedPicks]\r\nold=3\r\n[Applied]\r\nSignature=1\r\nWhen=77\r\n",
        );
        let s = Selection { custom: "a.B=1\nc.D=2".into(), live: true, lock_file: false, ..Selection::default() };
        let picks = BTreeMap::from([("ca".to_string(), 1), ("grain".to_string(), 0)]);
        assert!(save_applied(&g, &s, &picks));
        let a = load_applied(&g);
        assert_eq!((a.ever, a.picks, &a.custom, a.when), (true, picks, &s.custom, 77));
        assert_eq!((a.live, a.lock_file, a.device_profile, a.console), (true, false, true, false));
        assert_eq!(ini_read(&f, "Selection", "Profile"), "2");
        assert!(save_applied(&g, &Selection::default(), &BTreeMap::new()));
        assert_eq!(load_applied(&g).custom, "");
        write_file(&f, b"[AppliedPicks]\r\nx=-4\r\ny=many\r\n[Applied]\r\nSignature=1\r\nWhen=-1\r\n");
        let a = load_applied(&g);
        assert_eq!((a.picks["x"], a.picks["y"], a.when, a.ever), (0, 0, 0, true));
        // Uninstall took the lines out: the old choices don't count any more.
        write_file(&f, b"[AppliedPicks]\r\nx=1\r\n[Applied]\r\nLive=1\r\n");
        assert_eq!(load_applied(&g), InGame::default());
    }

    #[test]
    fn marks_in_the_list() {
        let (mut a, mut r) = (InGame::default(), Report { ini_intact: true, ..Report::default() });
        assert_eq!(status(&a, &Report::default()), Status::None);
        a.ever = true;
        assert_eq!(status(&a, &r), Status::Applied);
        r.have = true;
        assert_eq!(status(&a, &r), Status::Verified);
        r.overridden = 1;
        assert_eq!(status(&a, &r), Status::Warn);
        assert_eq!(status(&a, &Report::default()), Status::Warn);
        let _t = test_data();
        for (text, want) in [("3", Status::Warn), ("9", Status::None), ("", Status::None)] {
            ini_write(&game_file(&game(), ".ini"), "Status", "Value", Some(text));
            assert_eq!(status_of(&game()), want);
        }
    }

    #[test]
    fn options_that_wait_for_apply() {
        let mut c = Current::default();
        assert_eq!(pending_options(&c), 0);
        // Before the first Apply, the lock and the device profile are no changes of the user.
        (c.selection.lock_file, c.selection.device_profile) = (false, false);
        assert_eq!(pending_options(&c), 0);
        c.applied.ever = true;
        (c.selection.live, c.selection.console) = (true, true);
        assert_eq!(pending_options(&c), 4);
        c.selection.custom = "a=1\r\nb=2\r\n".into();
        c.applied.custom = "a=1\nb=2".into();
        assert_eq!(pending_options(&c), 4);
        // With anti-cheat only what is left in the game counts.
        c.game.anticheat = "Easy Anti-Cheat".into();
        assert_eq!(pending_options(&c), 3 + usize::from(c.live_left));
        c.live_left = true;
        assert_eq!(pending_options(&c), 4);
    }

    #[test]
    fn advanced_lines_are_added_once_and_taken_out() {
        let _t = test_data();
        let g = Game { engine: Engine::Unreal, ..game() };
        let row = |cvar, file: &str, section: &str, key: &str, mine: &str| CmpRow {
            kind: CmpKind::Mine,
            cvar,
            file: file.into(),
            section: section.into(),
            key: key.into(),
            mine: mine.into(),
            ..CmpRow::default()
        };
        let (a, x) = (row(true, "Engine", "SystemSettings", "r.A", "1"), row(false, "Input", "S", "b", "2"));
        let mut c = Current { game: g, ..Current::default() };
        c.selection.custom = "r.B=3\r\n[Input:S]\r\nc=4\r\n".into();
        let set = |c: &mut Current, custom: &str| {
            c.target.custom = custom.into();
            c.target_typed = typed_lines(&c.game, custom);
        };
        // A setting doesn't end up in the section that happens to be last.
        let text = add_typed(&c.selection.custom, &mysetup_custom_line(&a));
        assert_eq!(text, "r.B=3\nr.A=1\n[Input:S]\nc=4");
        set(&mut c, &text);
        assert!(mysetup_added(&c, &a) && !mysetup_added(&c, &x));
        // Under the wrong section it isn't there yet.
        set(&mut c, "[Input:S]\nr.A=1\nb=2");
        assert!(!mysetup_added(&c, &a) && mysetup_added(&c, &x));
        set(&mut c, "[Input:S] b=2");
        assert!(mysetup_added(&c, &x));
        c.selection.custom = "[Input:S]\nc=4\nb=2".into();
        refresh(&mut c);
        c.target_typed = typed_lines(&c.game, &c.target.custom);
        mysetup_remove(&mut c, &x).unwrap();
        assert_eq!(load_selection(&c.game).custom, "[Input:S]\nc=4");
    }

    #[test]
    fn choices_that_cant_be_read_are_never_written_over() {
        use std::os::windows::fs::OpenOptionsExt;
        let _t = test_data();
        let g = game();
        let mine = Selection { profile: Profile::Max, custom: "a.b=1".into(), ..Selection::default() };
        save_selection(&g, &mine).unwrap();
        for ext in [".ini", ".custom.txt"] {
            let p = game_file(&g, ext);
            let before = read_file(&p);
            let held = std::fs::File::options().read(true).share_mode(0).open(&p).unwrap();
            let mut c = load(g.clone());
            assert!(c.selection.unread);
            assert_eq!(set_profile(&mut c, Profile::Recommended), Err(UNREAD.to_string()));
            c.selection.custom = "typed=2".into();
            assert!(save(&mut c).is_err() && apply(&mut c, false).is_err());
            drop(held);
            assert_eq!(read_file(&p), before);
            // They come back, with what was typed; the next change is saved.
            assert!(save(&mut c).is_err());
            assert_eq!((c.selection.profile, c.selection.custom.as_str()), (Profile::Max, "a.b=1\ntyped=2"));
            assert_eq!(set_profile(&mut c, Profile::Max), Ok(()));
            assert_eq!(load_selection(&g).custom, "a.b=1\ntyped=2");
            save_selection(&g, &mine).unwrap();
        }
    }

    #[test]
    fn a_switch_needs_the_choices_on_disk() {
        let _t = test_data();
        let g = crate::apply::tests::game();
        let mut c = load(g.clone());
        c.selection = Selection { profile: Profile::Max, custom: "a.b=1".into(), ..Selection::default() };
        save(&mut c).unwrap();
        crate::apply::mysetup_save(&g).unwrap();
        refresh(&mut c);
        // A folder where the new file is written first: every write fails.
        let blocked = game_file(&aside(&g), ".custom.txt.surreal-tmp");
        mkdirs(&blocked);
        for to in [Setup::GamesOwn, Setup::Mine, Setup::Surreals] {
            assert!(mysetup_switch(&mut c, to).is_err());
            assert_eq!((c.selection.profile, load_selection(&g).custom.as_str()), (Profile::Max, "a.b=1"));
        }
        delete_tree(&blocked);
        mysetup_switch(&mut c, Setup::GamesOwn).unwrap();
        assert_eq!((c.selection.profile, load_selection(&aside(&g)).custom.as_str()), (Profile::Game, "a.b=1"));
        // A choice that can't be saved is an error, too.
        c.selection.custom = "c.d=1".into();
        mkdirs(&game_file(&g, ".custom.txt.surreal-tmp"));
        assert!(save(&mut c).is_err());
        assert!(restore_question(&c).text.contains("Advanced"));
    }

    #[test]
    fn typed_lines_join_the_choices_kept_aside() {
        let _t = test_data();
        let g = game();
        assert_eq!(aside(&g).id, "manual:abc~surreal");
        let mut own = Selection { profile: Profile::Game, custom: " \n".into(), ..Selection::default() };
        own.pick.insert("ca".into(), 0);
        // Nothing typed: nothing to keep.
        keep_typed(&g, &own).unwrap();
        assert!(!is_file(&game_file(&aside(&g), ".ini")));
        // Nothing kept aside yet: Recommended with the line.
        own.custom = "r.A=1".into();
        keep_typed(&g, &own).unwrap();
        let s = surreal_settings(&g, &own);
        assert_eq!((s.profile, s.pick.len(), s.custom.as_str()), (Profile::Recommended, 0, "r.A=1"));
        // Kept choices stay, and the line and the start-up options come along.
        let mut kept = Selection { profile: Profile::Custom, custom: "r.X=5".into(), ..Selection::default() };
        kept.pick.insert("ca".into(), 1);
        save_selection(&aside(&g), &kept).unwrap();
        own.launch_args = "-dx12".into();
        keep_typed(&g, &own).unwrap();
        let s = surreal_settings(&g, &own);
        assert_eq!((s.profile, s.pick.get("ca"), s.launch_args.as_str()), (Profile::Custom, Some(&1), "-dx12"));
        assert_eq!(s.custom, "r.X=5\nr.A=1");
    }

    #[test]
    fn typed_lines_go_under_their_section() {
        for (to, typed, want) in [
            ("", "r.A=1\r\n[S]\r\nb=2\r\n", "r.A=1\n[S]\nb=2"),
            ("r.A=1\n[S]\na=1\n", "r.A=1\nr.B=2\n[s]\nb=2\n a=1", "r.A=1\nr.B=2\n[S]\na=1\nb=2"),
            ("[S]\na=1\n\n[T]\nc=3", "r.B=2\n[S]\nb=2\n[U]\nd=4", "r.B=2\n[S]\na=1\nb=2\n\n[T]\nc=3\n[U]\nd=4"),
            // The section in front of a line is no header.
            ("r.A=1\n[S]\na=1", "[Engine:T] r.X=1\nr.Y=2", "r.A=1\n[Engine:T] r.X=1\nr.Y=2\n[S]\na=1"),
            ("[S]\n[T]\nc=3", "[S]\nb=2", "[S]\nb=2\n[T]\nc=3"),
        ] {
            assert_eq!(add_typed(to, typed), want, "{to:?} {typed:?}");
        }
    }

    #[test]
    fn uninstall_names_games_on_a_missing_drive_once() {
        let _t = test_data();
        let g = Game { exe: "Q:\\Games\\q.exe".into(), install_dir: "Q:\\Games\\".into(), ..game() };
        assert!(remember_game(&g));
        // Nothing of Surreal's in it.
        assert_eq!(undo_all(), Ok(Undone::default()));
        ini_write(&game_file(&g, ".ini"), "Applied", "Signature", Some("1"));
        let e = undo_all().unwrap_err();
        assert!(e.contains("isn't connected") && e.contains(&g.name), "{e}");
        assert_eq!(undo_all(), Ok(Undone::default()));
    }

    #[test]
    fn uninstall_stops_when_a_record_cant_be_read() {
        use std::os::windows::fs::OpenOptionsExt;
        let _t = test_data();
        let g = game();
        assert!(remember_game(&g));
        let p = game_file(&g, ".ini");
        let before = read_file(&p);
        let held = std::fs::OpenOptions::new().read(true).share_mode(0).open(&p).unwrap();
        assert!(undo_all().unwrap_err().contains(&p));
        assert!(!remember_game(&g));
        drop(held);
        assert_eq!(read_file(&p), before);
        assert_eq!(undo_all(), Ok(Undone::default()));
    }

    #[test]
    fn texts() {
        let a = |count, args| applied_text(&Applied { count, args, summary: "Back".into(), ..Applied::default() });
        assert_eq!(a(0, 0), "Back.");
        assert_eq!(a(27, 0), "Applied 27 settings. They take effect next time the game starts.");
        assert!(a(0, 2).starts_with("Set 2 start-up options. Start-up"));
        assert!(a(3, 2).starts_with("Applied 3 settings and 2 start-up options. Start-up"));
        let r = Run { seconds: 58.0, stutters: 10, avg_fps: 99.6, ..Run::default() };
        let want = "Measured: 10 stutters a minute, 100 fps on average. Results are on Verify.";
        assert_eq!(measured_text(&r), want);
        assert!(measured_text(&Run::default()).starts_with("Measured: 0 stutters"));
        assert_eq!(bullets(&["A", "B"]), "  \u{2022} A\n  \u{2022} B");
        let line = |f: &str| MyLine { file: f.into(), ..MyLine::default() };
        assert_eq!(files_of(&[line("Engine"), line("Engine"), line("Scalability")]), "Engine.ini, Scalability.ini");
        let r = Report { have: true, confirmed: 3, overridden: 1, absent: 1, ini_intact: true, ..Report::default() };
        let want = "Checked: 3 of 5 confirmed, 1 overridden by the game. See Verify.";
        assert_eq!(checked_text(&r, true, true), AfterPlay::Look(want.into()));
        assert_eq!(checked_text(&Report::default(), false, true), AfterPlay::Nothing);
        assert!(matches!(checked_text(&Report::default(), true, false), AfterPlay::Gone(t) if t.contains("update")));
    }
}
