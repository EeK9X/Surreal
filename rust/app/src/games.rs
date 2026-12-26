//! Finds games and what they are made with. Port of src/games.cpp.
use std::fs::{self, File};
use std::io::{Read, Seek, SeekFrom};
use std::os::windows::fs::MetadataExt;

use appkit::json::Json;
use appkit::sys::{self, Wide};
use windows::Win32::Storage::FileSystem::{GetDriveTypeW, GetLogicalDrives};
use windows::Win32::UI::Shell::FOLDERID_SavedGames;

use crate::base::*;
use crate::engines::{detect_other_engine, other_engine_fill};
use crate::types::*;

pub fn store_text(g: &Game) -> &'static str {
    match g.store {
        Store::Steam => "Steam",
        Store::Epic => "Epic Games",
        Store::Gog => "GOG",
        Store::Xbox => "Xbox app",
        Store::Ea => "EA app",
        Store::Manual => "",
    }
}
/// "Unreal Engine 5.3", "Unity 2022.3", "Frostbite", "RE Engine", "Other engine"
pub fn engine_name(g: &Game) -> String {
    match g.engine {
        Engine::Unreal => format!("Unreal Engine {}", g.ver_text()),
        Engine::Unity => {
            let short: Vec<&str> = g.eng_text.split('.').take(2).collect();
            trim(&format!("Unity {}", short.join("."))).into()
        }
        Engine::Frostbite => "Frostbite".into(),
        Engine::Re => "RE Engine".into(),
        Engine::Other => "Other engine".into(),
    }
}
/// Sidebar group: 0 UE5, 1 UE4, 2 Unity, 3 Frostbite, 4 RE Engine, 5 other.
pub fn game_group(g: &Game) -> usize {
    if g.unreal() { usize::from(!g.ue5()) } else { 1 + g.engine as usize }
}

const DIR: u32 = 0x10;
const LINK: u32 = 0x400;
/// Names in a folder and whether each is a folder and a link, from one look at the disk.
pub fn entries(dir: &str) -> impl Iterator<Item = (String, bool, bool)> {
    fs::read_dir(with_slash(dir)).into_iter().flatten().flatten().filter_map(|e| {
        let a = e.metadata().ok()?.file_attributes();
        Some((e.file_name().to_string_lossy().into_owned(), a & DIR != 0, a & LINK != 0))
    })
}
fn any_ieq(name: &str, names: &[&str]) -> bool {
    names.iter().any(|n| ieq(name, n))
}

// ---- the Unreal executable in an install ----

const NOT_THE_GAME: [&str; 20] = [
    "CrashReportClient*",
    "UnrealCEFSubProcess*",
    "EpicWebHelper*",
    "UE4PrereqSetup*",
    "UEPrereqSetup*",
    "*Uninstall*",
    "unins*",
    "*Launcher*",
    "*Redist*",
    "vc_redist*",
    "dxsetup*",
    "ShaderCompileWorker*",
    "*BootstrapPackagedGame*",
    "start_protected_game*",
    "EasyAntiCheat*",
    "BEService*",
    "gamelaunchhelper*",
    "*CrashHandler*",
    "*Setup*",
    "*Benchmark*",
];
/// The best program in a Binaries\<Platform> folder: the shipping one, else the largest.
fn pick_exe(dir: &str) -> Option<String> {
    let exes = list_files(dir, "*.exe");
    let shipping = |e: &&String| wild("*-Win64-Shipping.exe", e) || wild("*-WinGDK-Shipping.exe", e);
    if let Some(e) = exes.iter().find(shipping) {
        return Some(join(dir, e));
    }
    exes.iter()
        .filter(|e| !NOT_THE_GAME.iter().any(|b| wild(b, e)))
        .map(|e| join(dir, e))
        .map(|p| (file_size(&p), p))
        .filter(|x| x.0 > 0)
        .reduce(|a, b| if b.0 > a.0 { b } else { a })
        .map(|x| x.1)
}
/// `<root>\<Project>\Binaries\{Win64,WinGDK}\<exe>`, a few levels deep: the program and the project's name.
fn find_ue_exe(root: &str, depth: u32) -> Option<(String, String)> {
    if depth > 3 || !is_dir(root) {
        return None;
    }
    let folder = no_slash(root);
    let project = file_part(&folder);
    if !ieq(project, "Engine") {
        for plat in ["Win64", "WinGDK"] {
            let Some(e) = pick_exe(&join(&join(root, "Binaries"), plat)) else { continue };
            // An Unreal project has Content (with Paks) next to Binaries; the shipping name alone also proves it.
            if wild("*-Shipping.exe", file_part(&e))
                || is_dir(&join(root, "Content\\Paks"))
                || is_dir(&join(&parent_of(root), "Engine\\Binaries"))
            {
                return Some((e, project.into()));
            }
        }
    }
    const SKIP: [&str; 9] = [
        "Engine",
        "Binaries",
        "Content",
        "Saved",
        "_CommonRedist",
        "Redist",
        "EasyAntiCheat",
        "BattlEye",
        "__Installer",
    ];
    let mut subs = list_dirs(root, "*");
    subs.retain(|s| !s.starts_with('.') && !any_ieq(s, &SKIP));
    // Folders with game data first.
    subs.sort_by_cached_key(|s| !is_dir(&join(root, &format!("{s}\\Content\\Paks"))));
    subs.iter().find_map(|s| find_ue_exe(&join(root, s), depth + 1))
}
/// Quick check first: an Engine folder, or a Content\Paks folder one or two levels down.
fn looks_unreal(root: &str) -> bool {
    let paks = |d: &str| is_dir(&join(d, "Content\\Paks"));
    is_dir(&join(root, "Engine"))
        || list_dirs(root, "*")
            .iter()
            .map(|s| join(root, s))
            .any(|d| paks(&d) || list_dirs(&d, "*").iter().any(|t| paks(&join(&d, t))))
}

// ---- engine version ----

/// Bytes a build string can take: 60 UTF-16 letters.
const BUILD_LEN: usize = 120;
/// "++UE5+Release-5.3" (UTF-16) is compiled into nearly every Unreal program.
pub(crate) fn build_version(mut file: impl Read, buf: &mut [u8]) -> Option<(i32, i32)> {
    let mut len = 0;
    loop {
        let mut eof = false;
        while len < buf.len() && !eof {
            match file.read(&mut buf[len..]) {
                Ok(n) if n > 0 => len += n,
                _ => eof = true,
            }
        }
        // One that starts near the end of this part is read whole with the next part.
        let end = if eof { len } else { len - BUILD_LEN.min(len) };
        let mut i = 0;
        while i < end {
            // Steps of up to 8 bytes: the last byte of the marker's length tells how far it can't start.
            i += match buf[..len].get(i + 7) {
                None => break,
                Some(0) => {
                    let v = buf[i..len].starts_with(b"+\0+\0U\0E\0").then(|| parse_build(&buf[i..len]));
                    if let Some(v) = v.flatten() {
                        return Some(v);
                    }
                    2
                }
                Some(b'E') => 1,
                Some(b'U') => 3,
                Some(b'+') => 5,
                _ => 8,
            };
        }
        if eof || end == 0 {
            return None;
        }
        buf.copy_within(end..len, 0);
        len -= end;
    }
}
/// ++UE4+Release-4.27 / ++UE5+Release-5.3-Studio
fn parse_build(b: &[u8]) -> Option<(i32, i32)> {
    let w = b.as_chunks::<2>().0.iter().take(BUILD_LEN / 2).map(|c| u16::from_le_bytes(*c));
    let s: Vec<char> = w.take_while(|&c| c != 0).map(|c| char::from_u32(c.into()).unwrap_or('?')).collect();
    if !matches!(s.get(4), Some('4'..='9')) || s.get(5) != Some(&'+') {
        return None;
    }
    let s = &s[6..];
    let at = s.windows(3).enumerate().position(|(i, w)| {
        w[0].is_ascii_digit() && w[1] == '.' && w[2].is_ascii_digit() && (i == 0 || !s[i - 1].is_ascii_digit())
    })?;
    let minor: String = s[at + 2..].iter().take_while(|c| c.is_ascii_digit()).collect();
    let v = (s[at].to_digit(10)? as i32, minor.parse().ok()?);
    ((4..=9).contains(&v.0) && v.1 < 40).then_some(v)
}
fn utoc_version(paks: &str) -> i32 {
    let one = |name: &String| {
        let mut h = [0; 17];
        File::open(join(paks, name)).and_then(|mut f| f.read_exact(&mut h)).ok()?;
        h.starts_with(b"-==--==--==--==-").then_some(h[16].into())
    };
    list_files(paks, "*.utoc").iter().filter_map(one).max().unwrap_or(0)
}
/// The version in the footer: right after the last magic number in the last 1 KB.
pub(crate) fn pak_footer(tail: &[u8]) -> Option<i32> {
    let at = tail.windows(4).rposition(|w| w == [0xE1, 0x12, 0x6F, 0x5A])?;
    let v = u32::from_le_bytes(tail.get(at + 4..at + 8)?.try_into().ok()?);
    (1..20).contains(&v).then_some(v as i32)
}
fn pak_version(paks: &str) -> i32 {
    let one = |name: &String| {
        let mut f = File::open(join(paks, name)).ok()?;
        let size = f.metadata().ok()?.len();
        f.seek(SeekFrom::Start(size.saturating_sub(1024))).ok()?;
        let mut tail = Vec::new();
        f.take(1024).read_to_end(&mut tail).ok()?;
        pak_footer(&tail)
    };
    list_files(paks, "*.pak").iter().filter_map(one).max().unwrap_or(0)
}
/// From the versions of the data files and of the program (4.x or 5.x), when there is no build string.
fn guess_version(toc: i32, pak: i32, pe: Option<(i32, i32)>) -> (i32, i32, &'static str) {
    let pe5 = pe.filter(|v| v.0 == 5).map(|v| v.1);
    match (toc, pak, pe) {
        (1..=2, ..) => (4, 26, "IoStore"),
        (3, ..) => (4, 27, "IoStore"),
        (4..=5, ..) => (5, pe5.filter(|&m| m <= 3).unwrap_or(1), "IoStore"),
        (6, ..) => (5, 4, "IoStore"),
        (7.., ..) => (5, pe5.filter(|&m| m >= 5).unwrap_or(5), "IoStore"),
        (_, 1..=10, _) => {
            let minor = match pak {
                ..=4 => 18,
                5 => 20,
                6..=7 => 21,
                8 => 23,
                9 => 25,
                _ => 26,
            };
            (4, minor, "pak")
        }
        (_, _, Some((major, minor))) => (major, minor, "file version"),
        _ => (4, 27, "guess"),
    }
}
/// Remembered per build of the program: looking through one takes a moment.
pub fn detect_engine(g: &mut Game) {
    let key = lower(&format!("{}|{}|{}", g.exe, file_size(&g.exe), file_time(&g.exe)));
    let key = sys::sha256(key.as_bytes()).unwrap_or_default();
    let mut cache = Ini::load(&format!("{}Cache\\engines.ini", data_dir()));
    let known: Vec<&str> = cache.get("Engines", &key).split('|').collect();
    if let [major, minor, guessed, source] = known[..] {
        (g.ue_major, g.ue_minor, g.ver_guessed, g.ver_source) =
            (atoi(major), atoi(minor), guessed == "1", source.into());
        return;
    }
    let file = File::open(&g.exe);
    let readable = file.is_ok();
    let found = file.ok().and_then(|f| build_version(f, &mut vec![0; 4 << 20]));
    let (major, minor, source) = match found {
        Some((a, b)) => (a, b, "build string"),
        None => {
            let paks = join(&parent_of(&parent_of(&g.bin_dir)), "Content\\Paks");
            let v = file_version(&g.exe);
            let mut v = v.split('.').map(atoi);
            let pe = v.next().zip(v.next()).filter(|v| (4..=5).contains(&v.0) && v.1 < 40);
            guess_version(utoc_version(&paks), pak_version(&paks), pe)
        }
    };
    (g.ue_major, g.ue_minor, g.ver_guessed, g.ver_source) = (major, minor, found.is_none(), source.into());
    // A program that can't be opened now may open next time, and then say its version.
    if readable && !key.is_empty() {
        let guessed = u8::from(found.is_none());
        cache.set("Engines", &key, Some(&format!("{major}|{minor}|{guessed}|{source}")));
        cache.save();
    }
}

// ---- anti-cheat (names only; nothing is opened or run) ----

/// Lower case; at most one * each.
const ANTICHEAT: [(&str, &str); 29] = [
    ("easyanticheat", "Easy Anti-Cheat"),
    ("easyanticheat_eos", "Easy Anti-Cheat"),
    ("start_protected_game.exe", "Easy Anti-Cheat"),
    ("easyanticheat_eos_setup.exe", "Easy Anti-Cheat"),
    ("easyanticheat_setup.exe", "Easy Anti-Cheat"),
    ("battleye", "BattlEye"),
    ("beservice*.exe", "BattlEye"),
    ("beclient*.dll", "BattlEye"),
    ("belauncher.exe", "BattlEye"),
    ("eaanticheat*", "EA Anti-Cheat"),
    ("gameguard", "nProtect GameGuard"),
    ("nprotect", "nProtect GameGuard"),
    ("xigncode*", "XIGNCODE"),
    ("anticheatexpert", "Anti-Cheat Expert"),
    ("ace-*", "Anti-Cheat Expert"),
    ("sguard*", "Anti-Cheat Expert"),
    ("tenprotect", "TenProtect"),
    ("neacclient.exe", "NetEase Protect"),
    ("neacsafe64*.sys", "NetEase Protect"),
    ("nep2.dll", "NetEase Protect"),
    ("hshield", "AhnLab HackShield"),
    ("pnkbstr*.exe", "PunkBuster"),
    ("vgk.sys", "Riot Vanguard"),
    ("equ8_conf.json", "Equ8"),
    ("mhyprot*.sys", "HoYoverse anti-cheat"),
    ("hoyokprotect.sys", "HoYoverse anti-cheat"),
    ("marvel-win64-shipping.exe", "NetEase anti-cheat"),
    ("valorant-win64-shipping.exe", "Riot Vanguard"),
    ("discovery.exe", "THE FINALS anti-cheat"),
];
fn anticheat_name(file: &str) -> Option<&'static str> {
    let f = lower(file);
    // Up to 20,000 names a game: plain comparisons instead of `wild`.
    let fits = |p: &str| match p.split_once('*') {
        None => f == p,
        Some((a, b)) => f.len() >= a.len() + b.len() && f.starts_with(a) && f.ends_with(b),
    };
    ANTICHEAT.iter().find(|m| fits(m.0)).map(|m| m.1)
}
pub fn detect_anticheat(root: &str, bin_dir: &str) -> String {
    let mut stack = vec![(no_slash(root), 0)];
    if !bin_dir.is_empty() && !starts_with_i(bin_dir, root) {
        stack.push((no_slash(bin_dir), 2));
    }
    let mut seen = 0;
    while let Some((dir, depth)) = stack.pop() {
        for (name, is_dir, _) in entries(&dir) {
            seen += 1;
            if let Some(found) = anticheat_name(&name) {
                return found.into();
            }
            // Big asset folders hold no anti-cheat files: Unreal's Content/Saved, Unity's <Game>_Data, Frostbite's Data/Patch.
            let assets = any_ieq(&name, &["Content", "Saved", "Data", "Patch"]) || ends_with_i(&name, "_Data");
            if is_dir && depth < 3 && !assets {
                stack.push((join(&dir, &name), depth + 1));
            }
        }
        if seen >= 20_000 {
            break;
        }
    }
    String::new()
}

// ---- config folder ----

const PLATFORMS: [&str; 3] = ["Windows", "WindowsNoEditor", "WinGDK"];
fn saved_games() -> String {
    sys::known_folder(&FOLDERID_SavedGames).map_or(String::new(), |p| p.to_string_lossy().into_owned())
}
/// `<Root>\<Project>`
fn project_dir(g: &Game) -> String {
    parent_of(&parent_of(&g.bin_dir))
}
/// Every place the game's Saved folder can be, with a slash.
pub fn saved_candidates(g: &Game) -> Vec<String> {
    if g.project.is_empty() {
        return Vec::new();
    }
    let local = local_appdata();
    let docs = documents_dir();
    let mine = if docs.is_empty() { docs } else { join(&docs, "My Games") };
    [
        (local.clone(), &g.project),
        (mine.clone(), &g.project),
        (mine, &g.name),
        // Builds that don't count as installed keep it next to the game.
        (parent_of(&project_dir(g)), &g.project),
        (saved_games(), &g.project),
        (local, &g.name),
    ]
    .iter()
    .filter(|(base, name)| !base.is_empty() && !name.is_empty())
    .map(|(base, name)| format!("{}{name}\\Saved\\", with_slash(base)))
    .collect()
}
fn config_time(dir: &str) -> u64 {
    file_time(&join(dir, "GameUserSettings.ini")).max(file_time(&join(dir, "Engine.ini")))
}
fn config_dirs(saved: &str) -> impl Iterator<Item = String> {
    PLATFORMS.iter().map(move |p| format!("{}Config\\{p}\\", with_slash(saved)))
}
fn use_config(g: &mut Game, dir: &str) {
    g.config_dir = with_slash(dir);
    g.saved_dir = with_slash(&parent_of(&parent_of(dir)));
    g.config_confirmed = true;
}
/// The folder the user picked, else the newest one the game wrote to, else Unreal's default place.
pub fn resolve_config(g: &mut Game) {
    let usual = if contains_i(&g.bin_dir, "\\WinGDK\\") {
        "WinGDK"
    } else if g.ue5() {
        "Windows"
    } else {
        "WindowsNoEditor"
    };
    let named = |dir: &str| PLATFORMS.into_iter().find(|p| ieq(file_part(&no_slash(dir)), p)).unwrap_or(usual);
    let picked = app_get("ConfigFolders", &g.id);
    if is_dir(&picked) {
        g.platform = named(&picked).into();
        return use_config(g, &picked);
    }
    let mut best = (0, String::new());
    for d in saved_candidates(g).iter().flat_map(|s| config_dirs(s)).filter(|d| is_dir(d)) {
        let t = match config_time(&d) {
            0 => list_files(&d, "*.ini").iter().map(|f| file_time(&join(&d, f))).max().unwrap_or(0),
            t => t,
        };
        if t > best.0 {
            best = (t, d);
        }
    }
    if best.0 > 0 {
        g.platform = named(&best.1).into();
        return use_config(g, &best.1);
    }
    // Not written yet; confirmed by starting the game once.
    if g.platform.is_empty() {
        g.platform = usual.into();
    }
    g.config_confirmed = false;
    g.saved_dir = format!("{}{}\\Saved\\", with_slash(&local_appdata()), g.project);
    g.config_dir = format!("{}Config\\{}\\", g.saved_dir, g.platform);
}
/// The settings folder that changed last, after `since`: how Surreal finds it when the game has just been started.
pub fn find_config_written_since(g: &Game, since: u64) -> Option<String> {
    let mut best = (since, None);
    let mut check = |saved: &str| {
        for d in config_dirs(saved) {
            let t = config_time(&d);
            if t > best.0 {
                best = (t, Some(d));
            }
        }
    };
    let project = project_dir(g);
    if !project.is_empty() {
        check(&join(&project, "Saved"));
    }
    let docs = documents_dir();
    let mine = if docs.is_empty() { docs } else { join(&docs, "My Games") };
    for (root, deeper) in [(local_appdata(), false), (saved_games(), false), (mine, true)] {
        if root.is_empty() {
            continue;
        }
        for d in list_dirs(&root, "*").iter().map(|d| join(&root, d)) {
            check(&join(&d, "Saved"));
            if deeper {
                list_dirs(&d, "*").iter().for_each(|e| check(&format!("{d}\\{e}\\Saved")));
            }
        }
    }
    best.1
}

// ---- a game from a folder ----

fn use_unreal(g: &mut Game, root: &str, exe: String, project: String) {
    g.engine = Engine::Unreal;
    g.install_dir = with_slash(root);
    g.bin_dir = with_slash(&parent_of(&exe));
    (g.exe, g.project) = (exe, project);
    g.platform.clear();
    detect_engine(g);
    g.anticheat = detect_anticheat(root, &g.bin_dir);
}
fn fill_unreal(g: &mut Game, root: &str) -> bool {
    let Some((exe, project)) = find_ue_exe(root, 0) else { return false };
    use_unreal(g, root, exe, project);
    true
}
/// Manual add: an exe or a folder.
pub fn game_from_path(exe_or_folder: &str) -> Result<Game, String> {
    let p = no_slash(&full_path(exe_or_folder));
    let mut g = Game::new();
    if is_file(&p) {
        let is_exe = ends_with_i(&p, ".exe");
        let dir = parent_of(&p);
        let (binaries, project) = (parent_of(&dir), project_dir(&Game { bin_dir: dir.clone(), ..Game::new() }));
        let root = parent_of(&project);
        if is_exe
            && ieq(file_part(&binaries), "Binaries")
            && (wild("*-Shipping.exe", file_part(&p)) || looks_unreal(&with_slash(&root)))
        {
            use_unreal(&mut g, &root, p, file_part(&project).into());
        } else if !fill_unreal(&mut g, &dir) && !detect_other_engine(&mut g, &dir) {
            if !is_exe {
                return Err("Pick the game's program file (.exe) or its folder.".into());
            }
            g.engine = Engine::Other;
            g.bin_dir = with_slash(&dir);
            g.install_dir.clone_from(&g.bin_dir);
            g.exe = p;
            other_engine_fill(&mut g);
        }
    } else if !is_dir(&p) {
        return Err("That path doesn't exist.".into());
    } else if !fill_unreal(&mut g, &p) && !detect_other_engine(&mut g, &p) {
        return Err("No Unreal Engine, Unity, Frostbite or RE Engine game was found in that folder. To add any other \
                    game, pick its program file (.exe)."
            .into());
    }
    g.store = Store::Manual;
    g.id = manual_id(&g.exe);
    g.name = file_part(&no_slash(&g.install_dir)).into();
    if g.unreal() {
        resolve_config(&mut g);
    }
    Ok(g)
}
/// The same ids as the normal version, so a settings file from there fits. That one lowers A to Z only.
fn manual_id(exe: &str) -> String {
    let hash = sys::sha256(exe.to_ascii_lowercase().as_bytes()).unwrap_or_default();
    format!("manual:{}", hash.get(..12).unwrap_or(&hash))
}

// ---- stores ----

/// A store's own small file; empty when it is missing or far too large to be one.
fn store_file(p: &str) -> String {
    if file_size(p) > 16 << 20 { String::new() } else { read_text(p) }
}
/// Every value of a key in Valve's format: "key" "value" pairs, { } around groups.
pub(crate) fn vdf_values(text: &str, key: &str) -> Vec<String> {
    let (mut out, mut last) = (Vec::new(), None::<String>);
    let mut it = text.chars();
    while let Some(c) = it.next() {
        if matches!(c, '{' | '}') {
            last = None;
        }
        if c != '"' {
            continue;
        }
        let mut s = String::new();
        loop {
            match it.next() {
                None => return out,
                Some('"') => break,
                Some('\\') => s.extend(it.next()),
                Some(c) => s.push(c),
            }
        }
        match last.take() {
            None => last = Some(s),
            Some(k) if ieq(&k, key) => out.push(s),
            _ => {}
        }
    }
    out
}
/// An attribute of the first tag with that name, empty if it has none.
pub(crate) fn xml_attr(xml: &str, tag: &str, attr: &str) -> String {
    let space = [' ', '\t', '\r', '\n'];
    let start = format!("<{tag}");
    let Some(mut rest) = xml.split(&start).skip(1).find(|r| r.starts_with(space)) else { return String::new() };
    while let Some((name, r)) = rest.split_once('=') {
        let name = name.trim();
        let r = r.trim_start();
        let Some(q) = r.chars().next().filter(|q| matches!(q, '"' | '\'')) else { break };
        let Some((value, after)) = r[1..].split_once(q) else { break };
        if name.contains(['<', '>']) {
            break;
        }
        if name == attr {
            let marks = [("&lt;", "<"), ("&gt;", ">"), ("&quot;", "\""), ("&apos;", "'"), ("&amp;", "&")]; // & last
            return marks.iter().fold(value.into(), |v, (from, to)| v.replace(from, to));
        }
        rest = after;
    }
    String::new()
}
/// Folders in an Xbox drive's .GamingRoot: "RGBX", a count, then zero-ended UTF-16 names.
pub(crate) fn gaming_root(raw: &[u8]) -> Vec<String> {
    let w: Vec<u16> =
        raw.get(8..).unwrap_or_default().as_chunks::<2>().0.iter().map(|c| u16::from_le_bytes(*c)).collect();
    String::from_utf16_lossy(&w).split('\0').map(|s| trim(s).to_string()).filter(|s| !s.is_empty()).collect()
}

struct Scan<'a> {
    say: &'a dyn Fn(&str),
    found: Vec<Game>,
}
impl Scan<'_> {
    /// Adds the game when an engine is found in the folder. `g` has its id: a settings folder picked by the user is saved under it.
    fn add(&mut self, store: &str, mut g: Game, dir: &str) -> Option<&mut Game> {
        if !is_dir(dir) {
            return None;
        }
        (self.say)(&format!("{store}: {}", g.name));
        if !(looks_unreal(dir) && fill_unreal(&mut g, dir) || detect_other_engine(&mut g, dir)) {
            return None;
        }
        if g.unreal() {
            resolve_config(&mut g);
        }
        self.found.push(g);
        self.found.last_mut()
    }

    fn steam(&mut self) {
        let mut root = reg_str(Root::User, "Software\\Valve\\Steam", "SteamPath", false);
        if root.is_empty() {
            root = reg_str(Root::Machine, "SOFTWARE\\Valve\\Steam", "InstallPath", true);
        }
        if root.is_empty() {
            return;
        }
        let root = no_slash(&root.replace('/', "\\"));
        let mut libs = vec![root.clone()];
        for p in vdf_values(&store_file(&join(&root, "steamapps\\libraryfolders.vdf")), "path") {
            let p = no_slash(&p);
            if !p.is_empty() && !libs.iter().any(|l| ieq(l, &p)) {
                libs.push(p);
            }
        }
        for lib in libs {
            let apps = join(&lib, "steamapps\\");
            for m in list_files(&apps, "appmanifest_*.acf") {
                let acf = store_file(&join(&apps, &m));
                if let Some((g, dir)) = steam_manifest(&acf)
                    && let Some(g) = self.add("Steam", g, &format!("{apps}common\\{dir}"))
                {
                    steam_art(g, &root);
                }
            }
        }
    }

    fn epic(&mut self) {
        let dir = join(&program_data(), "Epic\\EpicGamesLauncher\\Data\\Manifests\\");
        for f in list_files(&dir, "*.item") {
            if let Some((g, at)) = epic_manifest(&store_file(&join(&dir, &f))) {
                self.add("Epic", g, &at);
            }
        }
    }

    fn gog(&mut self) {
        const BASE: &str = "SOFTWARE\\GOG.com\\Games";
        let get = |id: &str, name| reg_str(Root::Machine, &join(BASE, id), name, true);
        let mut ids = reg_subkeys(Root::Machine, BASE, true);
        // Add-ons register the game's own folder: the game itself first, so it gives the name.
        ids.sort_by_cached_key(|id| !get(id, "dependsOn").is_empty());
        for id in ids {
            let g = Game { id: format!("gog:{id}"), name: get(&id, "gameName"), store: Store::Gog, ..Game::new() };
            self.add("GOG", g, &get(&id, "path"));
        }
    }

    fn xbox(&mut self) {
        // SAFETY: takes nothing, returns a number.
        let drives = unsafe { GetLogicalDrives() };
        for d in (0..26u8).filter(|d| drives & 1 << d != 0) {
            let root = format!("{}:\\", char::from(b'A' + d));
            const FIXED: u32 = 3;
            // SAFETY: the text outlives the call.
            if unsafe { GetDriveTypeW(Wide::new(&root).p()) } != FIXED {
                continue;
            }
            let marker = root.clone() + ".GamingRoot";
            let raw = if file_size(&marker) < 1 << 20 { read_file(&marker) } else { None };
            let mut bases = gaming_root(&raw.unwrap_or_default());
            if bases.is_empty() {
                bases.push("XboxGames".into());
            }
            for base in bases.iter().map(|b| join(&root, b)) {
                for folder in list_dirs(&base, "*") {
                    let content = format!("{base}\\{folder}\\Content");
                    let config = store_file(&join(&content, "MicrosoftGame.config"));
                    let mut g = xbox_config(&config, &folder);
                    let ident = xml_attr(&config, "Identity", "Name");
                    // The package's full name gives the link that starts it.
                    if !ident.is_empty()
                        && let Some(pk) = list_dirs(&join(&local_appdata(), "Packages"), &(ident + "_*")).first()
                    {
                        let app = xml_attr(&config, "Executable", "Id");
                        let app = if app.is_empty() { "Game" } else { &app };
                        g.epic_item = format!("shell:AppsFolder\\{pk}!{app}");
                    }
                    self.add("Xbox", g, &content);
                }
            }
        }
    }

    /// EA app: games write their folder in the registry.
    fn ea(&mut self) {
        for base in ["SOFTWARE\\EA Games", "SOFTWARE\\Electronic Arts"] {
            for wow in [true, false] {
                for name in reg_subkeys(Root::Machine, base, wow) {
                    let dir = no_slash(&reg_str(Root::Machine, &join(base, &name), "Install Dir", wow));
                    if self.found.iter().any(|o| ieq(&no_slash(&o.install_dir), &dir)) {
                        continue;
                    }
                    let id: String = name.chars().map(|c| if c.is_alphanumeric() { c } else { '_' }).collect();
                    self.add("EA app", Game { id: format!("ea:{id}"), name, store: Store::Ea, ..Game::new() }, &dir);
                }
            }
        }
    }

    fn manual(&mut self) {
        let ini = Ini::load(&app_ini());
        for k in ini.keys("ManualGames") {
            if let Ok(mut g) = game_from_path(ini.get("ManualGames", &k)) {
                let name = ini.get("ManualNames", &k);
                if !name.is_empty() {
                    g.name = name.into();
                }
                self.found.push(g);
            }
        }
    }
}
/// The game and its folder's name. None: not a game, or a file that was cut off.
pub(crate) fn steam_manifest(acf: &str) -> Option<(Game, String)> {
    let get = |key| vdf_values(acf, key).into_iter().next().filter(|v| !v.is_empty());
    let id = get("appid").filter(|i| i.bytes().all(|b| b.is_ascii_digit()))?;
    let name = get("name").unwrap_or_default();
    // A folder of its own under "common": without one it isn't a game.
    let dir = get("installdir")
        .filter(|d| !d.contains([':', '/']) && d.split('\\').all(|p| !matches!(p, "" | "." | "..")))?;
    // Servers and tools, not games. 228980: Steamworks redistributables.
    if id == "228980" || contains_i(&name, "Dedicated Server") || contains_i(&name, "Steamworks Common") {
        return None;
    }
    Some((Game { id: format!("steam:{id}"), name, store: Store::Steam, steam_appid: id, ..Game::new() }, dir))
}
fn steam_art(g: &mut Game, root: &str) {
    let cache = join(root, "appcache\\librarycache\\");
    let own = cache.clone() + &g.steam_appid;
    // Newer Steam versions keep a folder per game, some with one more folder inside.
    let dirs: Vec<String> =
        [own.clone()].into_iter().chain(list_dirs(&own, "*").iter().map(|d| join(&own, d))).collect();
    let art = |old: &str, new: &str| {
        [own.clone() + old]
            .into_iter()
            .chain(dirs.iter().map(|d| join(d, new)))
            .find(|p| is_file(p))
            .unwrap_or_default()
    };
    g.art_hero = art("_library_hero.jpg", "library_hero.jpg");
    g.art_capsule = art("_header.jpg", "header.jpg");
}
pub(crate) fn epic_manifest(text: &str) -> Option<(Game, String)> {
    let j = Json::parse(text).ok()?;
    let get = |key| j.get(key).str().unwrap_or("").to_string();
    let (app, main) = (get("AppName"), get("MainGameAppName"));
    let add_on = !main.is_empty() && main != app;
    if app.is_empty() || add_on || j.get("bIsIncompleteInstall").bool() == Some(true) {
        return None;
    }
    let g = Game {
        id: format!("epic:{app}"),
        name: get("DisplayName"),
        store: Store::Epic,
        epic_app: app,
        epic_ns: get("CatalogNamespace"),
        epic_item: get("CatalogItemId"),
        ..Game::new()
    };
    Some((g, get("InstallLocation").replace('/', "\\")))
}
pub(crate) fn xbox_config(config: &str, folder: &str) -> Game {
    let mut name = xml_attr(config, "ShellVisuals", "DefaultDisplayName");
    if name.is_empty() || starts_with_i(&name, "ms-resource") {
        name = folder.into();
    }
    Game { id: format!("xbox:{folder}"), name, store: Store::Xbox, ..Game::new() }
}
/// The same install found twice (for example added by hand and by a store): the store's stays. By engine, then name.
fn tidy(found: Vec<Game>) -> Vec<Game> {
    let mut seen = std::collections::HashSet::new();
    let mut out: Vec<Game> = found.into_iter().filter(|g| seen.insert(lower(&g.exe))).collect();
    out.sort_by_cached_key(|g| (game_group(g), lower(&g.name)));
    out
}
pub fn scan_games(progress: &dyn Fn(&str)) -> Vec<Game> {
    let mut s = Scan { say: progress, found: Vec::new() };
    progress("Looking in Steam");
    s.steam();
    progress("Looking in Epic Games");
    s.epic();
    progress("Looking in GOG");
    s.gog();
    progress("Looking in the Xbox app");
    s.xbox();
    progress("Looking in the EA app");
    s.ea();
    s.manual();
    tidy(s.found)
}

// ---- running and starting ----

pub fn game_running(g: &Game) -> bool {
    find_process(file_part(&g.exe)).is_some()
}
fn url_part(s: &str) -> String {
    s.bytes()
        .map(|b| match b {
            b'-' | b'_' | b'.' => char::from(b).to_string(),
            _ if b.is_ascii_alphanumeric() => char::from(b).to_string(),
            _ => format!("%{b:02X}"),
        })
        .collect()
}
/// The store's link that starts the game. None: start its program.
pub fn store_link(g: &Game, args: &str) -> Option<String> {
    match g.store {
        Store::Steam if g.steam_appid.is_empty() => None,
        Store::Steam if args.is_empty() => Some(format!("steam://rungameid/{}", g.steam_appid)),
        Store::Steam => Some(format!("steam://run/{}//{}/", g.steam_appid, url_part(args))),
        Store::Epic if args.is_empty() && !g.epic_app.is_empty() => Some(format!(
            "com.epicgames.launcher://apps/{}%3A{}%3A{}?action=launch&silent=true",
            url_part(&g.epic_ns),
            url_part(&g.epic_item),
            url_part(&g.epic_app)
        )),
        Store::Xbox => Some(g.epic_item.clone()),
        _ => None,
    }
}
pub fn launch_game(g: &Game, args: &str) -> Result<(), String> {
    if let Some(link) = store_link(g, args) {
        if !link.is_empty() && open_shell(&link, "") {
            return Ok(());
        }
        return Err(match g.store {
            Store::Steam => "Steam didn't open. Is it installed?",
            Store::Epic => "The Epic Games Launcher didn't open.",
            _ => "Start this game from the Xbox app.",
        }
        .into());
    }
    // The game's root launcher when there is one: it may set up things the shipping program needs.
    let root_exe = join(&g.install_dir, &format!("{}.exe", g.project));
    let exe = if is_file(&root_exe) { root_exe } else { g.exe.clone() };
    let dir = parent_of(&exe);
    match sys::start(exe.as_ref(), args, &[], false, Some(dir.as_ref())) {
        Ok(_) => Ok(()),
        // 740: the game asks for administrator rights, which only the shell can give.
        Err(e) if e.raw_os_error() == Some(740) && run_elevated(&exe, args, &dir) => Ok(()),
        Err(_) => Err(format!("The game didn't start ({exe}).")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn put(path: &str, data: &[u8]) {
        assert!(write_file(path, data), "{path}");
    }
    fn program(build: &str) -> Vec<u8> {
        let text = build.encode_utf16().flat_map(u16::to_le_bytes);
        [0x4D, 0x5A].into_iter().chain([0; 4001]).chain(text).chain([0; 2000]).collect()
    }
    fn version(build: &str) -> Option<(i32, i32)> {
        build_version(&program(build)[..], &mut vec![0; 4 << 20])
    }

    #[test]
    fn ids_match_the_normal_version() {
        for (exe, id) in [
            (r"C:\Games\Hellblade2\Hellblade2\Binaries\Win64\Hellblade2-Win64-Shipping.exe", "manual:c383ce3ae00f"),
            (r"C:\Games\High On Life\Oregon\Binaries\Win64\Oregon-Win64-Shipping.exe", "manual:8def512991de"),
            (r"C:\Games\FF7R\End\Binaries\Win64\ff7remake_.exe", "manual:36904a21f95f"),
            (r"C:\Games\Arena\Arena\Binaries\Win64\Arena-Win64-Shipping.exe", "manual:d1b136c8dd1d"),
        ] {
            assert_eq!(manual_id(exe), id);
        }
    }

    #[test]
    fn build_strings() {
        assert_eq!(version("++UE5+Release-5.3-CL-29314046"), Some((5, 3)));
        assert_eq!(version("++UE4+Release-4.27-CL-0"), Some((4, 27)));
        assert_eq!(version("++UE5+Main-CL-1"), None);
        assert_eq!(version("++UE4+Release-14.27"), None);
        assert_eq!(version("++UE4+Release-4."), None);
        assert_eq!(version("++UE"), None);
        // A first one without a version doesn't hide the next.
        assert_eq!(version("++UE5+Main ++UE5+Release-5.6"), Some((5, 6)));
        assert_eq!(build_version(&b""[..], &mut [0; 512]), None);
    }

    #[test]
    fn build_string_across_two_reads() {
        for before in 0..1200 {
            let text = "++UE4+Release-4.27".encode_utf16().flat_map(u16::to_le_bytes);
            // Letters of the marker in front try the steps too.
            let file: Vec<u8> = (0..before).map(|i| b"+\0U\0E\0Ux"[i % 8]).chain(text).collect();
            assert_eq!(build_version(&file[..], &mut [0; 512]), Some((4, 27)), "{before}");
        }
    }

    #[test]
    fn data_file_versions() {
        let footer = [&[0u8; 300][..], &0x5A6F12E1u32.to_le_bytes(), &3u32.to_le_bytes(), &[0; 36]].concat();
        assert_eq!(pak_footer(&footer), Some(3));
        assert_eq!((pak_footer(&footer[..306]), pak_footer(&[])), (None, None));
        assert_eq!(guess_version(0, 3, None), (4, 18, "pak"));
        assert_eq!(guess_version(5, 11, Some((5, 3))), (5, 3, "IoStore"));
        assert_eq!(guess_version(5, 11, Some((4, 2))), (5, 1, "IoStore"));
        assert_eq!(guess_version(8, 11, Some((5, 6))), (5, 6, "IoStore"));
        assert_eq!(guess_version(0, 11, Some((5, 2))), (5, 2, "file version"));
        assert_eq!(guess_version(0, 0, None), (4, 27, "guess"));
    }

    #[test]
    fn steam_files() {
        let libs = "\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Steam\"\n\t\t\"apps\"\n\t\t{\n\t\t\t\"1\"\t\t\"2\"\n\t\t}\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\Lib\"\n";
        assert_eq!(vdf_values(libs, "path"), ["C:\\Steam", "D:\\Lib"]);
        let acf =
            "\"AppState\"\n{\n\"appid\" \"1774580\"\n\"name\" \"A \\\"name\\\" game\"\n\"installdir\" \"Jedi\"\n}";
        let (g, dir) = steam_manifest(acf).unwrap();
        assert_eq!((&*g.id, &*g.name, &*dir), ("steam:1774580", "A \"name\" game", "Jedi"));
        // Cut off before the folder's name, a server, and an id that isn't a number.
        assert!(steam_manifest(&acf[..acf.len() - 5]).is_none());
        assert!(steam_manifest(&acf.replace("A ", "Dedicated Server ")).is_none());
        assert!(steam_manifest(&acf.replace("1774580", "1\\\" & calc")).is_none());
        for i in 0..acf.len() {
            _ = steam_manifest(&acf[..i]);
        }
    }

    #[test]
    fn epic_files() {
        let item = r#"{"AppName":"Fn","MainGameAppName":"Fn","DisplayName":"A game","CatalogNamespace":"n","CatalogItemId":"i","InstallLocation":"C:/Games/A","bIsIncompleteInstall":false}"#;
        let (g, dir) = epic_manifest(item).unwrap();
        assert_eq!((&*g.id, &*g.name, &*dir), ("epic:Fn", "A game", "C:\\Games\\A"));
        assert_eq!(store_link(&g, "").unwrap(), "com.epicgames.launcher://apps/n%3Ai%3AFn?action=launch&silent=true");
        assert!(store_link(&g, "-dx12").is_none());
        assert!(epic_manifest(&item.replace("false", "true")).is_none());
        assert!(epic_manifest(&item.replacen("\"Fn\"", "\"Dlc\"", 1)).is_none());
        assert!(epic_manifest(&item[..item.len() - 9]).is_none() && epic_manifest("[1]").is_none());
    }

    #[test]
    fn xbox_files() {
        let config = r#"<Game><Identity Name="Co.Game" Publisher="x"/><ExecutableList><Executable Name="a.exe" OverrideId="no" Id='App'/></ExecutableList>
            <ShellVisuals DefaultDisplayName="Tom &amp; Mia&apos;s &quot;Reach&quot; %PATH% ™"/></Game>"#;
        assert_eq!(xbox_config(config, "Reach").name, "Tom & Mia's \"Reach\" %PATH% ™");
        assert_eq!(xml_attr(config, "Executable", "Id"), "App");
        assert_eq!(xml_attr(config, "Identity", "Id"), "");
        assert_eq!(xbox_config("<ShellVisuals DefaultDisplayName=\"ms-resource:x\"/>", "Reach").name, "Reach");
        assert_eq!(xbox_config("<ShellVisuals DefaultDisplayName=\"cut", "Reach").id, "xbox:Reach");
        for (i, _) in config.char_indices() {
            _ = xml_attr(&config[..i], "ShellVisuals", "DefaultDisplayName");
        }
        let names = "XboxGames\0Más\0\0".encode_utf16().flat_map(u16::to_le_bytes);
        let raw: Vec<u8> = b"RGBX\x02\0\0\0".iter().copied().chain(names).chain([7]).collect();
        assert_eq!(gaming_root(&raw), ["XboxGames", "Más"]);
        assert!(gaming_root(b"RGBX").is_empty());
    }

    #[test]
    fn anticheat_names() {
        assert_eq!(anticheat_name("BEService_x64.exe"), Some("BattlEye"));
        assert_eq!(anticheat_name("ACE-Base.sys"), Some("Anti-Cheat Expert"));
        assert_eq!((anticheat_name("BEService.dll"), anticheat_name("EasyAntiCheatX")), (None, None));
        assert!(ANTICHEAT.iter().all(|m| lower(m.0) == m.0 && m.0.matches('*').count() < 2));
    }

    #[test]
    fn an_unreal_game_from_its_folder() {
        let _t = test_data();
        let root = data_dir().to_string() + "SurrealTest Game";
        let project = root.clone() + "\\SurrealTestProject";
        let exe = project.clone() + "\\Binaries\\Win64\\SurrealTestProject-Win64-Shipping.exe";
        put(&exe, &program("++UE5+Release-5.1"));
        put(&(project.clone() + "\\Binaries\\Win64\\CrashReportClient.exe"), &[0; 9000]);
        put(&(project.clone() + "\\Content\\Paks\\EasyAntiCheat"), b"assets aren't looked at");
        put(&(root.clone() + "\\SurrealTestProject.exe"), b"MZ");
        assert!(looks_unreal(&root));
        let g = game_from_path(&root).unwrap();
        assert_eq!((&g.exe, &*g.project, &*g.name), (&exe, "SurrealTestProject", "SurrealTest Game"));
        assert_eq!((g.ver(), g.ver_guessed, &*g.ver_source, &*g.anticheat), (501, false, "build string", ""));
        assert!(!g.config_confirmed && g.config_dir.ends_with("\\SurrealTestProject\\Saved\\Config\\Windows\\"));
        assert_eq!((engine_name(&g), store_text(&g), game_group(&g)), ("Unreal Engine 5.1".into(), "", 0));
        // The program itself, and the version from the cache.
        let again = game_from_path(&exe).unwrap();
        assert_eq!(again, g);

        // Settings next to the game, found by when they were written.
        let ini = project.clone() + "\\Saved\\Config\\WindowsNoEditor\\GameUserSettings.ini";
        let before = now_ft() - 10_000_000;
        put(&ini, b"[x]\r\n");
        put(&(root.clone() + "\\EasyAntiCheat\\Settings.json"), b"{}");
        let g = game_from_path(&root).unwrap();
        assert_eq!((g.config_confirmed, &*g.platform, &*g.anticheat), (true, "WindowsNoEditor", "Easy Anti-Cheat"));
        assert!(
            ieq(&g.config_dir, &with_slash(&parent_of(&ini))) && ieq(&g.saved_dir, &(project.clone() + "\\Saved\\"))
        );
        assert!(find_config_written_since(&g, before).is_some());
        assert_eq!(find_config_written_since(&g, u64::MAX), None);

        // A folder the user picked wins.
        let picked = data_dir().to_string() + "Chosen\\Saved\\Config\\WinGDK";
        mkdirs(&picked);
        app_set("ConfigFolders", &g.id, Some(&picked));
        let g = game_from_path(&root).unwrap();
        assert_eq!((g.config_dir, &*g.platform), (picked + "\\", "WinGDK"));

        assert_eq!(game_from_path(&(root + "\\nothing")).unwrap_err(), "That path doesn't exist.");
        assert_eq!(game_from_path("").unwrap_err(), "That path doesn't exist.");
    }

    #[test]
    fn no_build_string_means_a_guess() {
        let _t = test_data();
        let root = data_dir().to_string() + "Old\\End";
        put(&(root.clone() + "\\Binaries\\Win64\\old_.exe"), &[0; 5000]);
        put(&(root.clone() + "\\Content\\Paks\\a.utoc"), b"-==--==--==--==-\x06\0");
        put(&(root.clone() + "\\Content\\Paks\\b.utoc"), b"-==--==");
        let (exe, project) = find_ue_exe(&parent_of(&root), 0).unwrap();
        let mut g = Game { bin_dir: with_slash(&parent_of(&exe)), exe, project, ..Game::new() };
        detect_engine(&mut g);
        assert_eq!((g.ver(), g.ver_guessed, &*g.ver_source), (504, true, "IoStore"));
    }

    #[test]
    fn steam_pictures() {
        let _t = test_data();
        let cache = data_dir().to_string() + "Steam\\appcache\\librarycache\\";
        put(&(cache.clone() + "7\\abc\\library_hero.jpg"), b"x");
        put(&(cache.clone() + "7_header.jpg"), b"x");
        let mut g = Game { steam_appid: "7".into(), ..Game::new() };
        steam_art(&mut g, &(data_dir().to_string() + "Steam"));
        assert_eq!((g.art_hero, g.art_capsule), (cache.clone() + "7\\abc\\library_hero.jpg", cache + "7_header.jpg"));
    }

    #[test]
    fn one_entry_per_install_in_order() {
        let game = |id: &str, name: &str, exe: &str, engine, ue_major| Game {
            id: id.into(),
            name: name.into(),
            exe: exe.into(),
            engine,
            ue_major,
            ..Game::new()
        };
        let list = tidy(vec![
            game("1", "b", "C:\\1.exe", Engine::Other, 0),
            game("2", "b", "C:\\2.exe", Engine::Unreal, 4),
            game("3", "B", "C:\\3.exe", Engine::Unreal, 5),
            game("4", "a", "C:\\4.exe", Engine::Unreal, 5),
            game("5", "x", "c:\\4.EXE", Engine::Unreal, 5),
            game("6", "c", "C:\\6.exe", Engine::Unity, 0),
        ]);
        assert_eq!(list.iter().map(|g| &*g.id).collect::<String>(), "43261");
        assert_eq!((game_group(&list[3]), game_group(&list[4])), (2, 5));
    }

    #[test]
    fn links_that_start_games() {
        let g = Game { store: Store::Steam, steam_appid: "7".into(), ..Game::new() };
        assert_eq!(store_link(&g, "").unwrap(), "steam://rungameid/7");
        assert_eq!(store_link(&g, "-dx12 é").unwrap(), "steam://run/7//-dx12%20%C3%A9/");
        let g = Game { store: Store::Xbox, ..Game::new() };
        assert_eq!(launch_game(&g, "").unwrap_err(), "Start this game from the Xbox app.");
        let g = Game { exe: "C:\\not here\\x.exe".into(), ..Game::new() };
        assert_eq!(launch_game(&g, "").unwrap_err(), "The game didn't start (C:\\not here\\x.exe).");
        assert!(!game_running(&g));
    }
}
