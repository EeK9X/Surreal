//! SCSKiller (shader pre-compiling, a separate app driven through its command line), UUU (paid and closed: Surreal
//! finds it, hands it the commands and reads its dump) and the upscalers in a game's folder. Port of src/tools.cpp.
use std::collections::BTreeMap;
use std::sync::Mutex;

use appkit::sys;
use windows::Win32::UI::Shell::FOLDERID_Desktop;

use crate::base::*;
use crate::games::{entries, game_running};
use crate::types::*;

// ---- SCSKiller ----

/// Folder with cli\scskiller.exe, empty if none.
pub fn scs_folder() -> String {
    let local = local_appdata();
    let usual = ["SCSKiller\\current\\", "SCSKiller\\", "Programs\\SCSKiller\\"].map(|d| join(&local, d));
    let saved = with_slash(&app_get("Tools", "SCSKiller"));
    for d in [saved].into_iter().chain(usual).filter(|d| !d.is_empty()) {
        if is_file(&(d.clone() + "current\\cli\\scskiller.exe")) {
            return d + "current\\";
        }
        if is_file(&(d.clone() + "cli\\scskiller.exe")) || is_file(&(d.clone() + "SCSKiller.exe")) {
            return d;
        }
    }
    String::new()
}
pub fn scs_cli() -> String {
    cli_in(&scs_folder())
}
fn cli_in(folder: &str) -> String {
    let cli = join(folder, "cli\\scskiller.exe");
    if !folder.is_empty() && is_file(&cli) { cli } else { String::new() }
}
fn scs_console(command: &str, admin: bool) -> Result<(), String> {
    let args = format!("/k \"title SCSKiller & {command}\"");
    // With its folder: a cmd.exe lying around somewhere else must not run, least of all as administrator.
    let cmd = sys::system_folder().map_or("cmd.exe".into(), |d| join(&d.to_string_lossy(), "cmd.exe"));
    let ok = if admin { run_elevated(&cmd, &args, &scs_folder()) } else { open_shell(&cmd, &args) };
    if ok { Ok(()) } else { Err("Couldn't open SCSKiller.".into()) }
}
/// What the command window runs: a scan first, so a new install or a game update is known. Games SCSKiller can't find
/// by itself are added.
pub fn scs_command(g: &Game, cli: &str) -> String {
    let target = if g.store == Store::Steam && !g.steam_appid.is_empty() {
        format!("steam:{}", g.steam_appid)
    } else {
        // The store's files name the game, and it goes inside quotes here.
        g.name.chars().filter(|&c| c >= ' ' && c != '"' && c != '%').collect()
    };
    let add = if matches!(g.store, Store::Manual | Store::Xbox) {
        format!(" && \"{cli}\" add \"{}\" \"{}\"", g.exe, no_slash(&g.install_dir))
    } else {
        String::new()
    };
    format!("\"{cli}\" scan{add} && \"{cli}\" compile \"{target}\"")
}
pub fn scs_compile(g: &Game) -> Result<(), String> {
    let folder = scs_folder();
    let cli = cli_in(&folder);
    if cli.is_empty() {
        if folder.is_empty() {
            return Err("SCSKiller isn't installed.".into());
        }
        if !open_shell(&(folder + "SCSKiller.exe"), "") {
            return Err("Couldn't open SCSKiller.".into());
        }
        return Err(
            "This SCSKiller copy has no command-line tool, so its window opened instead. Queue the game there.".into(),
        );
    }
    if game_running(g) {
        return Err("Close the game first. SCSKiller compiles while the game is closed.".into());
    }
    scs_console(&scs_command(g, &cli), false)
}
pub fn scs_cache_size() -> Result<(), String> {
    let cli = scs_cli();
    if cli.is_empty() {
        return Err("SCSKiller isn't installed.".into());
    }
    scs_console(&format!("\"{cli}\" cache set 100"), true)
}
/// SCSKiller handles this engine.
pub fn scs_supports(g: &Game) -> bool {
    matches!(g.engine, Engine::Unreal | Engine::Unity | Engine::Re)
}

// ---- UUU ----

/// UuuClient.exe chosen once or found where people unzip it, empty if none.
pub fn uuu_client() -> String {
    let saved = app_get("Tools", "UuuClient");
    if is_file(&saved) {
        return saved;
    }
    let desktop = sys::known_folder(&FOLDERID_Desktop).map_or(String::new(), |p| p.to_string_lossy().into_owned());
    [downloads_dir(), desktop, documents_dir(), "C:\\Tools".into(), "C:\\UUU".into()]
        .iter()
        .filter(|r| !r.is_empty())
        .find_map(|r| find_client(r))
        .unwrap_or_default()
}
fn find_client(root: &str) -> Option<String> {
    let client = |d: &str| Some(join(d, "UuuClient.exe")).filter(|p| is_file(p));
    client(root).or_else(|| {
        list_dirs(root, "*").iter().find_map(|name| {
            let d = join(root, name);
            client(&d).or_else(|| {
                let likely = contains_i(name, "UUU") || contains_i(name, "Unlocker");
                list_dirs(if likely { &d } else { "" }, "*").iter().find_map(|e| client(&join(&d, e)))
            })
        })
    })
}
pub fn set_uuu_client(path: &str) {
    app_set("Tools", "UuuClient", Some(path).filter(|p| !p.is_empty()));
}
/// Commands chained with '|'.
pub fn uuu_command_line(entries: &[Entry]) -> String {
    let console = |e: &&Entry| {
        ieq(&e.file, "Engine")
            && (ieq(&e.section, "SystemSettings") || ieq(&e.section, "ConsoleVariables"))
            && e.key.contains('.')
    };
    let all: Vec<String> = entries.iter().filter(console).map(|e| format!("{} {}", e.key, e.value)).collect();
    all.join(" | ")
}
/// UUU's "Dump CVars" writes its file next to the game's program. Empty if there is none.
pub fn uuu_dump_path(g: &Game) -> String {
    [&g.bin_dir, &g.install_dir]
        .into_iter()
        .filter(|d| !d.is_empty())
        .flat_map(|d| ["UUU_CVarsDump.txt", "UUU_CVarsDump.json"].map(|n| join(d, n)))
        .find(|p| is_file(p))
        .unwrap_or_default()
}
fn read_dump(p: &str) -> Option<String> {
    // Real ones are a few MB.
    if file_size(p) > 64 << 20 { None } else { read_file(p).map(|b| decode_text(&b).0) }
}
/// A line of the dump without quotes, commas and braces, and its setting's name. Lines look like "r.Name = 1",
/// "r.Name: 1", "r.Name 1" or JSON "\"r.Name\": \"1\"".
fn dump_line(line: &str) -> Option<(String, String)> {
    let clean = line.replace(['"', ',', '{', '}'], " ");
    let clean = trim(&clean);
    let name = clean.split([' ', '\t', '=', ':', '|']).next()?;
    name.contains('.').then(|| (name.into(), clean.into()))
}

/// First parts of Unreal Engine's own setting names.
#[rustfmt::skip]
const ENGINE_PARTS: &[&str] = &[
    "r", "sg", "t", "s", "gc", "a", "p", "fx", "foliage", "grass", "au", "audio", "net", "d3d12", "d3d11", "rhi",
    "rhithread", "vulkan", "opengl", "sm", "tick", "slate", "ui", "ai", "landscape", "niagara", "chaos", "physics",
    "physx", "memory", "mem", "fs", "pak", "io", "log", "stat", "show", "showflag", "csv", "csvprofiler", "trace",
    "http", "online", "voice", "input", "media", "movie", "moviescene", "sequencer", "anim", "animation", "pcg", "wp",
    "vt", "tsr", "fsr", "dlss", "ngx", "xess", "streamline", "sl", "shadercompiler", "asset", "assetregistry", "cook",
    "streaming", "levelstreaming", "world", "camera", "controller", "enhancedinput", "geometrycollection", "cloth",
    "skeletalmesh", "staticmesh", "mesh", "particle", "texture", "material", "lumen", "nanite", "ray", "tm", "debug",
    "editor", "engine", "game", "gpu", "gpuprofiler", "profilegpu", "shaderpipelinecache", "pso", "mutable", "compat",
    "abtest", "automation", "concert", "crash", "bulkdata", "iostore", "zen", "ddc", "derived", "cvar", "console",
    "hmd", "vr", "xr", "openxr", "steam", "eos", "oss", "pixelstreaming", "replay", "demo", "bp", "blueprint",
    "kismet", "ik", "controlrig", "rigvm", "ml", "nne", "metasound", "soundclass", "water", "sky", "clouds",
    "volumetric", "hair", "groom", "widget", "umg", "commonui", "accessibility",
];
/// Lines of the dump whose names don't start like Unreal Engine's own, by name: the ones the game's developers added
/// (Digital Foundry found Jedi: Survivor's hidden respawn.InterpolatedRendering this way).
pub(crate) fn own_settings(dump: &str) -> BTreeMap<String, String> {
    let mut found = BTreeMap::new();
    for (name, line) in dump.lines().filter_map(dump_line) {
        let name = lower(&name);
        let first = name.split('.').next().unwrap_or("");
        if first.starts_with(char::is_alphabetic)
            && name.chars().all(|c| c.is_alphanumeric() || c == '.' || c == '_')
            && !ENGINE_PARTS.contains(&first)
        {
            found.entry(name).or_insert(line);
        }
    }
    found
}
/// Game-made settings from the dump, written to a text file: its path and how many.
pub fn uuu_game_settings(g: &Game) -> Result<(String, usize), String> {
    let p = uuu_dump_path(g);
    if p.is_empty() {
        return Err("No UUU dump yet. In UUU, inject into the running game and press Dump CVars.".into());
    }
    let found = own_settings(&read_dump(&p).ok_or_else(|| format!("Couldn't read {p}"))?);
    if found.is_empty() {
        return Err("Every setting in UUU's dump is a standard Unreal Engine one. This game didn't add its own.".into());
    }
    let mut o = format!(
        "Settings that {} added to the engine itself (from UUU's dump, {}).\r\n\
         Their names don't follow Unreal Engine's own. Digital Foundry found Jedi: Survivor's hidden camera and animation stutter fix (respawn.InterpolatedRendering) in a list like this.\r\n\
         They can be undocumented, unfinished or only meant for consoles: try one at a time.\r\n\
         To use one, copy its name into Surreal's Advanced tab as  name=value  and turn on the in-game check, or type it into UUU's console.\r\n\r\n",
        g.name,
        time_text(file_time(&p))
    );
    for line in found.values() {
        o += line;
        o += "\r\n";
    }
    // A report, not a setting: the settings copy leaves it out.
    let out = format!("{}Reports\\{}.hidden-settings.txt", data_dir(), safe_id(&g.id));
    if !write_file(&out, &encode_text(&o, Enc::Utf8Bom)) {
        return Err(format!("Couldn't write {out}"));
    }
    Ok((out, found.len()))
}
/// Lower-case name -> value.
pub(crate) fn dump_values(dump: &str) -> BTreeMap<String, String> {
    let one = |l: &str| {
        let (name, line) = dump_line(l)?;
        // Only a name: not a setting.
        let rest = line.get(name.len()..).filter(|r| !r.is_empty())?;
        let value = rest.trim_start_matches([' ', '\t', '=', ':', '|']).split([' ', '\t', '|']).next()?;
        Some((lower(&name), value.into()))
    };
    dump.lines().filter_map(one).collect()
}
pub(crate) fn compare(vals: &BTreeMap<String, String>, wanted: &[Entry]) -> Report {
    let mut r = Report { have: true, source: "UUU dump".into(), ..Report::default() };
    for e in wanted.iter().filter(|e| !ieq(&e.file, "DeviceProfiles")) {
        let mut row = VRow { name: e.key.clone(), wanted: e.value.clone(), tweak: e.tweak.clone(), ..VRow::default() };
        if !e.cvar {
            row.note = format!("Read from {}.ini at startup", e.file);
        } else if let Some(got) = vals.get(&lower(&e.key)) {
            let same = match (to_num(got), to_num(&e.value)) {
                (Some(a), Some(b)) => (a - b).abs() < 1e-3,
                _ => ieq(got, &e.value),
            };
            row.got.clone_from(got);
            row.stat = if same { VStat::Confirmed } else { VStat::Overridden };
        } else {
            row.stat = VStat::Absent;
            row.note = "This game doesn't have this setting".into();
        }
        *match row.stat {
            VStat::Confirmed => &mut r.confirmed,
            VStat::Overridden => &mut r.overridden,
            VStat::Absent => &mut r.absent,
            _ => &mut r.unchecked,
        } += 1;
        r.rows.push(row);
    }
    r
}
pub fn load_uuu_dump(g: &Game, wanted: &[Entry]) -> Report {
    let p = uuu_dump_path(g);
    let vals = read_dump(&p).map(|d| dump_values(&d)).unwrap_or_default();
    if vals.is_empty() {
        return Report::default();
    }
    Report { when: file_time(&p), ..compare(&vals, wanted) }
}

// ---- upscalers in the game folder ----

/// In the order they are shown.
const UPSCALERS: [(&str, &str); 12] = [
    ("nvngx_dlss.dll", "DLSS Super Resolution"),
    ("nvngx_dlssg.dll", "DLSS Frame Generation"),
    ("nvngx_dlssd.dll", "DLSS Ray Reconstruction"),
    ("sl.interposer.dll", "NVIDIA Streamline"),
    ("sl.reflex.dll", "NVIDIA Reflex"),
    ("amd_fidelityfx_dx12.dll", "AMD FSR"),
    ("amd_fidelityfx_upscaler_dx12.dll", "AMD FSR"),
    ("amd_fidelityfx_framegeneration_dx12.dll", "AMD FSR Frame Generation"),
    ("ffx_fsr2_api_x64.dll", "AMD FSR 2"),
    ("libxess.dll", "Intel XeSS"),
    ("libxess_fg.dll", "Intel XeSS Frame Generation"),
    ("OptiScaler.ini", "OptiScaler (a mod)"),
];
/// Level by level, so the copy nearest the top wins. Links are skipped and the walk stops after 3000 folders, so a game
/// added from a big library folder can't take forever.
fn scan_tree(root: &str, found: &mut [Option<String>; UPSCALERS.len()]) {
    let mut queue = vec![(no_slash(root), 0)];
    let mut at = 0;
    while let Some((dir, depth)) = queue.get(at).cloned() {
        at += 1;
        for (name, is_dir, link) in entries(&dir) {
            if is_dir {
                let skip = ["Content", "Movies", "Saved", "Paks", "__Installer"].iter().any(|s| ieq(&name, s));
                if !link && !skip && depth < 8 && !name.starts_with('.') && queue.len() < 3000 {
                    queue.push((join(&dir, &name), depth + 1));
                }
            } else if let Some(i) = UPSCALERS.iter().position(|k| name.eq_ignore_ascii_case(k.0)) {
                found[i].get_or_insert_with(|| join(&dir, &name));
            }
        }
    }
}
fn find_upscalers(g: &Game) -> Vec<Upscaler> {
    let mut found = Default::default();
    // The game's own copy first.
    for d in [&g.bin_dir, &g.install_dir].into_iter().filter(|d| !d.is_empty()) {
        scan_tree(d, &mut found);
    }
    let one = |((file, what), path): (&(&str, &str), Option<String>)| {
        let path = path?;
        Some(Upscaler { what: (*what).into(), file: (*file).into(), version: file_version(&path), path })
    };
    UPSCALERS.iter().zip(found).filter_map(one).collect()
}
static SEEN: Mutex<BTreeMap<String, Vec<Upscaler>>> = Mutex::new(BTreeMap::new());
/// Cached per game.
pub fn game_upscalers(g: &Game, rescan: bool) -> Vec<Upscaler> {
    if !rescan && let Some(v) = lock(&SEEN).get(&g.id) {
        return v.clone();
    }
    let v = find_upscalers(g);
    lock(&SEEN).insert(g.id.clone(), v.clone());
    v
}
/// From the same look at the folder.
pub fn game_has_file(g: &Game, file_name: &str) -> bool {
    let has = |v: &Vec<Upscaler>| v.iter().any(|u| ieq(&u.file, file_name));
    // Asked for every row the window draws: no copy when the folder was looked at before.
    if let Some(v) = lock(&SEEN).get(&g.id) {
        return has(v);
    }
    has(&game_upscalers(g, false))
}
pub fn nvidia_gpu() -> bool {
    contains_i(&gpu().1, "NVIDIA")
}

#[cfg(test)]
mod tests {
    use super::*;

    fn entry(file: &str, key: &str, value: &str, cvar: bool) -> Entry {
        let (file, key, value) = (file.into(), key.into(), value.into());
        Entry { file, section: "SystemSettings".into(), key, value, cvar, ..Entry::default() }
    }

    #[test]
    fn a_name_stays_inside_its_quotes() {
        let mut g = Game {
            name: "Tom & Mia's \"Reach\" %PATH%\r\n \u{2122}".into(),
            store: Store::Xbox,
            exe: "C:\\G\\a.exe".into(),
            install_dir: "C:\\G\\".into(),
            ..Game::new()
        };
        assert_eq!(
            scs_command(&g, "scskiller.exe"),
            "\"scskiller.exe\" scan && \"scskiller.exe\" add \"C:\\G\\a.exe\" \"C:\\G\" && \"scskiller.exe\" compile \"Tom & Mia's Reach PATH \u{2122}\""
        );
        (g.store, g.steam_appid) = (Store::Steam, "7".into());
        assert_eq!(scs_command(&g, "s"), "\"s\" scan && \"s\" compile \"steam:7\"");
    }

    #[test]
    fn dump_forms() {
        let d = "r.A = 1\r\nr.B: 2,\n  \"r.C\": \"3\",\nr.D 4 | help\nr.E\nr.F =\n{\nnodot 1\n= 1\nr.\u{e9} \u{e9}\n";
        let v = dump_values(d);
        let all: Vec<String> = v.iter().map(|(k, v)| format!("{k}={v}")).collect();
        assert_eq!(all, ["r.a=1", "r.b=2", "r.c=3", "r.d=4", "r.f=", "r.\u{e9}=\u{e9}"]);
        assert!(dump_values("").is_empty());
    }

    #[test]
    fn dump_against_the_wanted_values() {
        let v = dump_values("r.A = 1.0\nr.B = 0\nr.C = 1\nr.D = High");
        let wanted = [
            entry("Engine", "R.a", "1", true),
            entry("Engine", "r.B", "1", true),
            entry("Engine", "r.C", "True", true),
            entry("Engine", "r.D", "high", true),
            entry("Engine", "r.E", "1", true),
            entry("Input", "bX", "1", false),
            entry("DeviceProfiles", "r.A", "1", true),
        ];
        let r = compare(&v, &wanted);
        assert_eq!((r.confirmed, r.overridden, r.absent, r.unchecked, r.rows.len()), (3, 1, 1, 1, 6));
        assert_eq!(r.rows[5].note, "Read from Input.ini at startup");
    }

    #[test]
    fn commands_for_uuu() {
        let list = [
            entry("Engine", "r.A", "1", true),
            entry("Engine", "bB", "1", false),
            entry("Input", "r.C", "1", false),
            entry("engine", "r.D", "0.5", true),
        ];
        assert_eq!(uuu_command_line(&list), "r.A 1 | r.D 0.5");
    }

    #[test]
    fn settings_the_game_added() {
        let _t = test_data();
        let dir = data_dir().to_string() + "Game\\";
        let g = Game { id: "manual:x1".into(), name: "Jedi".into(), bin_dir: dir.clone(), ..Game::new() };
        assert!(uuu_game_settings(&g).unwrap_err().starts_with("No UUU dump yet."));
        assert!(!load_uuu_dump(&g, &[]).have);
        let dump = dir + "UUU_CVarsDump.txt";
        assert!(write_file(&dump, b"r.X = 1\nfoliage.LODDistanceScale = 1"));
        assert!(uuu_game_settings(&g).unwrap_err().starts_with("Every setting"));
        let text = "respawn.InterpolatedRendering = 0\nr.ScreenPercentage = 100\nsw.Camera.Smoothing 1\n.x 1\n1.5 = 2\nRespawn.interpolatedRendering 5\n";
        assert!(write_file(&dump, &encode_text(text, Enc::Utf16)));
        let (file, n) = uuu_game_settings(&g).unwrap();
        assert_eq!((file.ends_with("Reports\\manual_x1.hidden-settings.txt"), n), (true, 2));
        let out = read_text(&file);
        assert!(out.ends_with("\r\n\r\nrespawn.InterpolatedRendering = 0\r\nsw.Camera.Smoothing 1\r\n"));
        assert!(load_uuu_dump(&g, &[]).have);
    }

    #[test]
    fn upscalers_in_a_game() {
        let _t = test_data();
        let root = data_dir().to_string() + "Jedi\\";
        let bin = root.clone() + "SwGame\\Binaries\\Win64\\";
        let deep = "Engine\\Plugins\\Runtime\\Nvidia\\DLSS\\Binaries\\ThirdParty\\Win64\\";
        for f in [
            root.clone() + deep + "NVNGX_dlssd.dll",
            root.clone() + deep + "nvngx_dlss.dll",
            root.clone() + "SwGame\\Content\\libxess.dll",
            root.clone() + "nvngx_dlss.dll",
            bin.clone() + "nvngx_dlss.dll",
            bin.clone() + "amd_fidelityfx_dx12.dll",
        ] {
            assert!(write_file(&f, b"MZ fake"));
        }
        let g = Game { id: "test:upscalers".into(), bin_dir: bin.clone(), install_dir: root, ..Game::new() };
        assert!(game_has_file(&g, "nvngx_dlssd.dll") && !game_has_file(&g, "libxess.dll"));
        let v = game_upscalers(&g, false);
        assert_eq!(
            v.iter().map(|u| &*u.what).collect::<Vec<_>>(),
            ["DLSS Super Resolution", "DLSS Ray Reconstruction", "AMD FSR"]
        );
        assert_eq!(v[0].path, bin.clone() + "nvngx_dlss.dll");
        delete_file(&(bin + "amd_fidelityfx_dx12.dll"));
        assert_eq!((game_upscalers(&g, false).len(), game_upscalers(&g, true).len()), (3, 2));
    }

    #[test]
    fn tools_chosen_by_the_user() {
        let _t = test_data();
        let dir = data_dir().to_string();
        assert!(write_file(&(dir.clone() + "Tools\\My UUU 5\\v5\\UuuClient.exe"), b"MZ"));
        let client = find_client(&(dir.clone() + "Tools")).unwrap();
        set_uuu_client(&client);
        assert_eq!(uuu_client(), client);
        set_uuu_client("");
        assert_eq!(app_get("Tools", "UuuClient"), "");
        assert!(write_file(&(dir.clone() + "Scs\\current\\cli\\scskiller.exe"), b"MZ"));
        app_set("Tools", "SCSKiller", Some(&(dir.clone() + "Scs")));
        assert_eq!(scs_cli(), dir + "Scs\\current\\cli\\scskiller.exe");
    }
}
