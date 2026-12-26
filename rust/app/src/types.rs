//! The data every part of Surreal shares: games, catalog rows, choices, reports.

use std::collections::BTreeMap;

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Store {
    Steam,
    Epic,
    Gog,
    Xbox,
    #[default]
    Manual,
    Ea,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum Engine {
    #[default]
    Unreal,
    Unity,
    Frostbite,
    Re,
    Other,
}

impl Engine {
    pub const ALL: [Engine; 5] = [Engine::Unreal, Engine::Unity, Engine::Frostbite, Engine::Re, Engine::Other];
}

/// Folders end with a backslash where the name says `_dir`, except `install_dir`.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Game {
    /// steam:1462040, epic:<AppName>, gog:<id>, xbox:<folder>, ea:<id>, manual:<hash>
    pub id: String,
    pub name: String,
    pub store: Store,
    /// The store's install folder (game root).
    pub install_dir: String,
    /// The real (shipping) executable.
    pub exe: String,
    /// Folder of exe (Binaries\Win64\ or WinGDK\).
    pub bin_dir: String,
    /// Unreal project name (folder above Binaries).
    pub project: String,
    /// Windows | WindowsNoEditor | WinGDK (Saved\Config subfolder)
    pub platform: String,
    pub ue_major: i32,
    pub ue_minor: i32,
    pub ver_guessed: bool,
    /// "build string", "IoStore", "pak", "file version", "guess"
    pub ver_source: String,
    /// Name of the anti-cheat found, empty if none.
    pub anticheat: String,
    /// ...\Saved\Config\<Platform>\ (empty: unknown yet)
    pub config_dir: String,
    /// The game itself wrote there (GameUserSettings.ini or Engine.ini present).
    pub config_confirmed: bool,
    pub saved_dir: String,
    pub steam_appid: String,
    pub epic_app: String,
    pub epic_ns: String,
    pub epic_item: String,
    /// Local library art, may be empty.
    pub art_hero: String,
    pub art_capsule: String,
    pub engine: Engine,
    /// Unity: year*100+minor (2022.3 -> 202203, 5.6 -> 506); 0 unknown or no versions.
    pub eng_ver: i32,
    /// "2022.3.20f1"
    pub eng_text: String,
    /// Unity: <Game>_Data\ (boot.config lives here).
    pub data_dir: String,
    /// Unity: compiled scripts (GameAssembly.dll) rather than Mono.
    pub il2cpp: bool,
}

impl Game {
    /// What the C++ struct started with: the version counts as a guess until something shows it.
    pub fn new() -> Game {
        Game { ver_guessed: true, ..Game::default() }
    }
    pub fn ver(&self) -> i32 {
        self.ue_major * 100 + self.ue_minor
    }
    /// Version for catalog guards.
    pub fn ev(&self) -> i32 {
        if self.unreal() { self.ver() } else { self.eng_ver }
    }
    pub fn unreal(&self) -> bool {
        self.engine == Engine::Unreal
    }
    pub fn ue5(&self) -> bool {
        self.ue_major >= 5
    }
    pub fn ver_text(&self) -> String {
        if self.ue_major != 0 { format!("{}.{}", self.ue_major, self.ue_minor) } else { "?".into() }
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Cat {
    Stutter,
    Clarity,
    Quality,
    Lighting,
    Input,
}
impl Cat {
    pub const ALL: [Cat; 5] = [Cat::Stutter, Cat::Clarity, Cat::Quality, Cat::Lighting, Cat::Input];
}

/// What a row needs (bits of `Tweak::needs`).
pub mod need {
    pub const RT: u32 = 1;
    pub const LUMEN: u32 = 2;
    pub const NANITE: u32 = 4;
    pub const HWRT_LUMEN: u32 = 8;
    pub const NO_LUMEN: u32 = 16;
    pub const DX12: u32 = 32;
    /// The game ships DLSS Ray Reconstruction and this PC has an NVIDIA card.
    pub const DLSS_RR: u32 = 64;
    /// Not preset below 12 GB of graphics memory (shown with a warning).
    pub const VRAM12: u32 = 128;
    /// Hidden below 16 GB of graphics memory.
    pub const VRAM16: u32 = 256;
    /// Dead Space with Ishimura Patch installed.
    pub const ISHIMURA: u32 = 512;
    /// Hidden when Ishimura Patch is installed (it does the same job).
    pub const NO_ISHIMURA: u32 = 1024;
}

/// Bits of `Tweak::flags`.
pub mod flag {
    pub const COSTLY: u32 = 1;
    pub const EXPERIMENTAL: u32 = 2;
    pub const MENU: u32 = 4;
    pub const ULTRAWIDE: u32 = 8;
    pub const RISKY: u32 = 16;
    /// Only takes effect when set in the running game (in-game check or UUU).
    pub const LIVE: u32 = 32;
    /// Adds some input lag.
    pub const LAG: u32 = 64;
    /// Needs DLSS chosen in the game's menu.
    pub const DLSS: u32 = 128;
    /// A launch option: only when the game is started from Surreal.
    pub const ARGS: u32 = 256;
}

#[derive(Clone, Copy, Debug, PartialEq, Eq, Default, PartialOrd, Ord)]
pub enum Profile {
    /// The game's own settings.
    Game,
    Fixes,
    #[default]
    Recommended,
    Max,
    Custom,
}
impl Profile {
    pub const ALL: [Profile; 5] = [Profile::Game, Profile::Fixes, Profile::Recommended, Profile::Max, Profile::Custom];
    pub const NAMES: [&'static str; 5] = ["Game's own", "Fixes only", "Recommended", "Max quality", "Custom"];
    pub fn name(self) -> &'static str {
        Self::NAMES[self as usize]
    }
    /// The number older settings files hold; anything else is Recommended.
    pub fn from_number(n: i32) -> Profile {
        usize::try_from(n).ok().and_then(|n| Self::ALL.get(n).copied()).unwrap_or_default()
    }
}

pub struct Choice {
    pub label: &'static str,
    /// Empty: the game's own value.
    pub lines: &'static str,
}

pub struct Tweak {
    pub id: &'static str,
    pub cat: Cat,
    /// Section inside the tab.
    pub group: &'static str,
    pub title: &'static str,
    pub desc: &'static str,
    /// 0 / 9999 = any
    pub min_ver: i32,
    pub max_ver: i32,
    pub needs: u32,
    pub flags: u32,
    /// Choice for Fixes only, Recommended, Max quality.
    pub pre: [usize; 3],
    /// The first is always the game's own value (no lines).
    pub choices: &'static [Choice],
    /// Game-specific: "steam:1774580|project:SwGame|exe:Name.exe" (empty: every game).
    pub only: &'static str,
    /// The engine the lines are for.
    pub engine: Engine,
}

/// What the game can do, learned from the in-game check or the game's log. None: not known.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Caps {
    /// The game ships with ray tracing (r.RayTracing project setting).
    pub rt: Option<bool>,
    pub lumen_gi: Option<bool>,
    pub lumen_refl: Option<bool>,
    /// Already uses hardware Lumen.
    pub hw_lumen: Option<bool>,
    pub nanite: Option<bool>,
    pub vsm: Option<bool>,
    /// The engine can read console variables back.
    pub readback: Option<bool>,
    /// "Live mode, 21 Nov 22:14" or "game log"
    pub source: String,
    pub when: u64,
}

/// Per-game choices, saved in Data\Games\<id>.ini.
#[derive(Clone, Debug, PartialEq)]
pub struct Selection {
    pub profile: Profile,
    /// Tweak id -> choice.
    pub pick: BTreeMap<String, usize>,
    /// Advanced: extra lines (same form as the catalog), lines end with \n.
    pub custom: String,
    /// In-game check (UE4SS and Surreal's Lua mod).
    pub live: bool,
    /// Set Engine.ini read-only after writing.
    pub lock_file: bool,
    /// Also write into DeviceProfiles.ini (beats the game's device profile).
    pub device_profile: bool,
    /// Unlock the in-game console (in-game check).
    pub console: bool,
    /// Extra launch options (-dx11 / -dx12 ...).
    pub launch_args: String,
    /// The saved ones are there but couldn't be read: nothing is saved or applied over them.
    pub unread: bool,
}
impl Default for Selection {
    fn default() -> Selection {
        Selection {
            profile: Profile::Recommended,
            pick: BTreeMap::new(),
            custom: String::new(),
            live: false,
            lock_file: true,
            device_profile: true,
            console: false,
            launch_args: String::new(),
            unread: false,
        }
    }
}

#[derive(Clone, Debug, PartialEq)]
pub struct Availability {
    pub shown: bool,
    pub usable: bool,
    pub why: String,
}

/// One concrete setting.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Entry {
    /// Engine | Game | Input | DeviceProfiles | Scalability | Boot | UserCfg | Ishimura | Args
    pub file: String,
    pub section: String,
    pub key: String,
    pub value: String,
    /// A console variable (the in-game check sets it and reads it back).
    pub cvar: bool,
    /// Only read at startup: the in-game check verifies but doesn't set it.
    pub startup: bool,
    /// Owning tweak id ("custom" for Advanced lines).
    pub tweak: String,
}

#[derive(Clone, Debug, Default)]
pub struct Applied {
    pub summary: String,
    /// A note for the user although it worked; empty: none.
    pub note: String,
    pub count: usize,
    /// Start-up options (other engines).
    pub args: usize,
    pub files: Vec<String>,
}

/// One of the user's own lines (My setup). file: Engine | Game | Input | Scalability | DeviceProfiles
#[derive(Clone, Debug, Default, PartialEq)]
pub struct MyLine {
    pub file: String,
    pub section: String,
    pub key: String,
    pub value: String,
}
#[derive(Clone, Debug, Default)]
pub struct MySetup {
    pub have: bool,
    pub when: u64,
    pub files: Vec<String>,
    pub lines: Vec<MyLine>,
}
#[derive(Clone, Copy, Debug, Default, PartialEq)]
pub struct MyState {
    pub surreal: bool,
    /// "Game's own" switched the saved lines off.
    pub mine_off: bool,
    pub matches: bool,
}
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum CmpKind {
    Diff,
    Mine,
    Rec,
    #[default]
    Same,
}
#[derive(Clone, Debug, Default)]
pub struct CmpRow {
    pub kind: CmpKind,
    pub file: String,
    pub section: String,
    pub key: String,
    pub mine: String,
    pub rec: String,
    pub def: String,
    pub title: String,
    pub tweak: String,
    pub cvar: bool,
}

/// Numbers are printed by `--report`: keep the order.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum VStat {
    Confirmed,
    Overridden,
    Absent,
    StartupMismatch,
    #[default]
    NotChecked,
    SetNoReadback,
}
#[derive(Clone, Debug, Default)]
pub struct VRow {
    pub name: String,
    pub wanted: String,
    pub got: String,
    pub stat: VStat,
    pub tweak: String,
    pub note: String,
}
#[derive(Clone, Debug, Default)]
pub struct Report {
    pub have: bool,
    /// "Live mode", "game log", "UUU dump"
    pub source: String,
    pub when: u64,
    pub rows: Vec<VRow>,
    pub confirmed: usize,
    pub overridden: usize,
    pub absent: usize,
    pub unchecked: usize,
    /// As the runtime saw it.
    pub engine: String,
    /// Surreal's lines are still there after the game ran.
    pub ini_intact: bool,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct LiveState {
    /// Our mod is present.
    pub installed: bool,
    /// A UE4SS install is present in the game.
    pub ue4ss: bool,
    /// Surreal installed that UE4SS (and may remove it).
    pub ours: bool,
    /// The folder with UE4SS.dll (bin_dir\ue4ss\ or bin_dir).
    pub ue4ss_dir: String,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct Upscaler {
    pub what: String,
    pub file: String,
    pub version: String,
    pub path: String,
}

/// One stutter measurement.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Run {
    pub when: u64,
    /// The settings in effect ("Game's own settings", "Recommended", ...).
    pub label: String,
    pub seconds: f64,
    pub avg_fps: f64,
    pub low1: f64,
    pub low01: f64,
    pub stutter_pct: f64,
    pub worst_ms: f64,
    pub frames: i32,
    pub stutters: i32,
    pub freezes: i32,
}

#[derive(Clone, Debug, Default, PartialEq)]
pub struct UnityLog {
    pub have: bool,
    pub when: u64,
    pub version: String,
    pub api: String,
    pub jobs: String,
}

/// Ishimura Patch (Dead Space; a separate mod by lukeman3000 that Surreal can't redistribute).
#[derive(Clone, Debug, Default, PartialEq)]
pub struct Ishimura {
    pub installed: bool,
    pub asi: String,
    pub ini: String,
    pub loader: String,
    pub log: String,
    pub log_time: u64,
    pub hitches: i32,
    pub ran: bool,
}

/// Text for the user while something takes long, and how far it is (below 0: unknown).
pub type Progress<'a> = &'a dyn Fn(&str, f64);
