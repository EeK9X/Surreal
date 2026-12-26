//! Random, changed and cut-off input for everything that reads outside data. Fixed seeds: each run is the same.

use std::hint::black_box;

use appkit::json::Json;

use crate::apply::{self, Doc};
use crate::base::*;
use crate::types::*;
use crate::{catalog, engines, games, live, measure, report, tools};

/// xorshift64
struct Rng(u64);
impl Rng {
    fn below(&mut self, n: usize) -> usize {
        self.0 ^= self.0 << 13;
        self.0 ^= self.0 >> 7;
        self.0 ^= self.0 << 17;
        (self.0 % n as u64) as usize
    }
    /// Half of them bytes that mean something to a parser.
    fn byte(&mut self) -> u8 {
        const SIGNS: &[u8] = b"\r\n\t \"'\\{}[]<>=:;,.|#^+-!&$?*()019aE\0\xEF\xBB\xBF\xFF\xFE\xD8\xE9";
        if self.below(2) == 0 { SIGNS[self.below(SIGNS.len())] } else { self.below(256) as u8 }
    }
    fn change(&mut self, sample: &[u8]) -> Vec<u8> {
        let mut v = sample.to_vec();
        for _ in 0..1 + self.below(6) {
            let at = self.below(v.len() + 1);
            let end = (at + 1 + self.below(12)).min(v.len());
            match self.below(5) {
                0 if at < v.len() => v[at] = self.byte(),
                1 if at < v.len() => _ = v.drain(at..end),
                2 if at < v.len() => _ = v.splice(at..at, v[at..end].to_vec()),
                3 => v.truncate(at),
                _ => v.insert(at, self.byte()),
            }
        }
        v
    }
}

/// The samples, each cut at every length, `n` changed copies of each and `n` inputs of random bytes.
fn inputs(seed: u64, n: usize, samples: &[&[u8]]) -> Vec<Vec<u8>> {
    let mut r = Rng(seed);
    let mut out = Vec::new();
    for s in samples {
        out.extend((0..=s.len()).map(|i| s[..i].to_vec()));
        out.extend((0..n).map(|_| r.change(s)));
    }
    out.extend((0..n).map(|_| (0..r.below(200)).map(|_| r.byte()).collect()));
    out
}
/// The same as UTF-8, UTF-8 with a mark, UTF-16 and UTF-16 the other way round.
fn encodings(text: &str) -> [Vec<u8>; 4] {
    let wide = encode_text(text, Enc::Utf16);
    let other = wide.chunks(2).flat_map(|c| [c[1], c[0]]).collect();
    [text.into(), encode_text(text, Enc::Utf8Bom), wide, other]
}
/// Text parsers get the samples in every encoding, decoded as the app does.
fn texts(seed: u64, n: usize, samples: &[&str]) -> impl Iterator<Item = String> {
    let all: Vec<Vec<u8>> = samples.iter().flat_map(|s| encodings(s)).collect();
    let all: Vec<&[u8]> = all.iter().map(Vec::as_slice).collect();
    inputs(seed, n, &all).into_iter().map(|b| decode_text(&b).0)
}
fn entry(file: &str, section: &str, key: &str, value: &str) -> Entry {
    apply::tests::entry(file, section, key, value)
}

const INI: &str = "; note\r\n[SystemSettings]\r\nr.FilmGrain=1\nr.X = \"é\"\r\r\n\r\n[/Script/Engine.InputSettings]\r\n+A=(B=1)\r\nbEnableMouseSmoothing=True";

#[test]
fn settings_files_come_back_byte_for_byte() {
    let mine = [
        entry("Engine", "SystemSettings", "r.FilmGrain", "0"),
        entry("Engine", "/Script/Engine.InputSettings", "bEnableMouseSmoothing", "False"),
        entry("Engine", "New", "r.X", "é€"),
    ];
    let mine: Vec<&Entry> = mine.iter().collect();
    let samples: Vec<Vec<u8>> = encodings(INI).into_iter().chain([b"[New]\ncaf\xe9=1\r[x]\r".to_vec()]).collect();
    let samples: Vec<&[u8]> = samples.iter().map(Vec::as_slice).collect();
    let mut checked = 0;
    for raw in inputs(1, 700, &samples) {
        let mut d = Doc::parse(&raw);
        assert_eq!(d.bytes(), raw, "{raw:?}");
        if d.texts().any(|t| contains_i(t, "SurrealRust")) {
            continue;
        }
        d.disable_conflicts(&mine);
        d.insert_blocks(&mine);
        d.add_proof(&Game::new(), "Engine");
        let mut back = Doc::parse(&d.bytes());
        back.without_surreal();
        assert_eq!(back.bytes(), raw, "{raw:?}");
        checked += 1;
    }
    assert!(checked > 3000);
}

/// Writes the entries into the file, takes them out again from the record, and compares.
fn there_and_back(g: &Game, path: &str, raw: &[u8], es: &[&Entry]) -> bool {
    assert!(write_file(path, raw));
    let record = game_file(g, ".orig.txt");
    let wrote = engines::write_entries(g, es, &record);
    if wrote.is_ok() {
        engines::revert(g, &engines::load_orig(&record).unwrap()).unwrap();
    }
    assert_eq!(read_file(path).as_deref(), Some(raw), "{raw:?}");
    wrote.is_ok()
}

#[test]
fn text_files_come_back_byte_for_byte() {
    let _t = test_data();
    let dir = data_dir().to_string() + "Game\\";
    let unity = Game { id: "manual:u".into(), engine: Engine::Unity, data_dir: dir.clone(), ..Game::new() };
    let dead = Game { id: "manual:d".into(), engine: Engine::Frostbite, bin_dir: dir.clone(), ..Game::new() };
    assert!(write_file(&(dir.clone() + "ishimurapatch.asi"), b"x"));
    let boot = [
        entry("Boot", "", "gfx-enable-gfx-jobs", "1"),
        entry("Boot", "", "new-key", "é€"),
        entry("Boot", "", "new-key", "2"),
    ];
    let user = [entry("UserCfg", "", "RenderDevice.RenderAheadLimit", "1"), entry("UserCfg", "", "A.B", "1")];
    let patch = [
        entry("Ishimura", "Fix", "Suballocate", "0"),
        entry("Ishimura", "Fix", "New", "1"),
        entry("Ishimura", "Added", "Key", "é"),
    ];
    let cases: [(&Game, &str, &[Entry], &str); 3] = [
        (&unity, "boot.config", &boot, "gfx-enable-gfx-jobs=0\r\nhdr=0\n\nname=café\r\n"),
        (&dead, "user.cfg", &user, "// c\nRenderDevice.RenderAheadLimit 2\r\nPerfOverlay.DrawFps 0"),
        (&dead, "ishimurapatch.ini", &patch, "[Fix]\r\nSuballocate=1\n\r\n[Added2]\r\nLogging=2\r\n\r\n"),
    ];
    for (i, (g, name, es, text)) in cases.into_iter().enumerate() {
        let es: Vec<&Entry> = es.iter().collect();
        let mut samples = encodings(text).to_vec();
        samples.push([text.as_bytes(), b"\r\ncaf\xe9\r"].concat());
        let mut r = Rng(20 + i as u64);
        let mut all = samples.clone();
        for s in &samples {
            all.extend((0..=s.len()).step_by(7).map(|i| s[..i].to_vec()));
            all.extend((0..25).map(|_| r.change(s)));
        }
        let done = all.iter().filter(|raw| there_and_back(g, &(dir.clone() + name), raw, &es)).count();
        assert!(done > all.len() / 2, "{name}: {done} of {}", all.len());
    }
}

#[test]
fn a_utf16_file_that_would_change_is_left_alone() {
    let _t = test_data();
    let dir = data_dir().to_string() + "Game\\";
    let g = Game { id: "manual:u".into(), engine: Engine::Unity, data_dir: dir.clone(), ..Game::new() };
    let e = entry("Boot", "", "a", "1");
    // Half a character at the end, and half of a pair.
    for raw in [&b"\xFF\xFEa\0=\x000\0\n"[..], b"\xFF\xFEa\0\x00\xD8\n\0"] {
        assert!(!there_and_back(&g, &(dir.clone() + "boot.config"), raw, &[&e]));
    }
}

#[test]
fn logs_and_records_take_anything() {
    let _t = test_data();
    let dir = data_dir().to_string() + "Game\\";
    let g = Game { engine: Engine::Frostbite, bin_dir: dir.clone(), ..Game::new() };
    assert!(write_file(&(dir.clone() + "ishimurapatch.asi"), b"x"));
    for raw in inputs(30, 20, &[b"12:00 Hitch 20 ms\r\nok\n"]) {
        assert!(write_file(&(dir.clone() + "ishimurapatch.log"), &raw));
        black_box(engines::ishimura_state(&g).hitches);
    }
    let unity = b"Initialize engine version: 2022.3.20f1 (x)\nGfxDevice: creating device client; threaded=1; jobified=1\nDirect3D:\n    Version:  Direct3D 12 [level 12.1]\n";
    for raw in inputs(31, 500, &[unity]) {
        black_box((engines::parse_unity_log(&raw, 1), engines::find_unity_version(&raw)));
    }
    for raw in inputs(32, 100, &[b"\0\x002022.3.20f1\x006000.0.23f1", b"5.6.7p4"]) {
        black_box(engines::find_unity_version(&raw));
    }
    for t in texts(33, 200, &["UserCfg\t\tA.B\tL\tA.B 2\\r\tA.B\\t1\\\\", "Boot\t\t\tC\t\t"]) {
        black_box(engines::parse_orig(&t));
    }
}

#[test]
fn store_files_take_anything() {
    let vdf = "\"AppState\"\n{\n\t\"appid\"\t\t\"1\"\n\t\"name\"\t\"A \\\"B\\\"\"\n\t\"installdir\"\t\"Ab é\"\n}\n";
    for t in texts(40, 250, &[vdf]) {
        black_box((games::steam_manifest(&t).is_some(), games::vdf_values(&t, "path")));
    }
    let epic = r#"{"AppName":"a","DisplayName":"D é \ud83d\ude00","InstallLocation":"C:/G","bIsIncompleteInstall":false,"n":[1.5e3,-0,null,{}]}"#;
    for t in texts(41, 250, &[epic]) {
        black_box(games::epic_manifest(&t).is_some());
        if let Ok(j) = Json::parse(&t) {
            assert!(Json::parse(&j.compact()).is_ok() && Json::parse(&j.pretty()).is_ok(), "{t:?}");
        }
    }
    black_box((Json::parse(&"[".repeat(100_000)).is_err(), Json::parse(&"{\"a\":".repeat(100_000)).is_err()));
    let xbox = "<Game><Identity Name=\"A.B\"/><ExecutableList><Executable Name='g.exe' Id=\"Game\"/></ExecutableList><ShellVisuals DefaultDisplayName=\"A &amp; é\"/></Game>";
    for t in texts(42, 250, &[xbox]) {
        black_box((games::xbox_config(&t, "F").name, games::xml_attr(&t, "Executable", "Id")));
    }
    let root: &[u8] = b"RGBX\x01\0\0\0X\0b\0o\0x\0\0\0";
    let pak: &[u8] = b"data\xE1\x12\x6F\x5A\x0B\0\0\0more";
    for raw in inputs(43, 300, &[root, pak]) {
        black_box((games::gaming_root(&raw), games::pak_footer(&raw)));
    }
}

#[test]
fn the_build_string_scan_takes_anything() {
    let build: Vec<u8> = "xx++UE5+Release-5.3-Studio\0yy".encode_utf16().flat_map(u16::to_le_bytes).collect();
    let mut r = Rng(50);
    for mut raw in inputs(51, 500, &[&build, &build[1..]]) {
        // Also away from the start, so it crosses the ends of the parts that are read.
        if r.below(2) == 0 {
            raw.splice(..0, vec![0; r.below(400)]);
        }
        let mut buf = vec![0; 128 + r.below(200)];
        if let Some((major, minor)) = games::build_version(raw.as_slice(), &mut buf) {
            assert!((4..=9).contains(&major) && minor < 40);
        }
    }
}

#[test]
fn settings_and_text_helpers_take_anything() {
    let g = Game { engine: Engine::Frostbite, ..Game::new() };
    for t in texts(60, 250, &[INI, "[App]\nTheme=\"dark\"\n[ManualGames]\n1='C:\\a b\\g.exe'\n"]) {
        let mut i = Ini::parse(&t);
        for sec in ["SystemSettings", "App", ""] {
            black_box((i.pairs(sec), i.int(sec, "1"), i.u64(sec, "1"), i.yes(sec, "1", true)));
            for v in ["1", " a ", "\"q\"", "'"] {
                i.set(sec, "K", Some(v));
                assert_eq!(Ini::parse(&i.text()).find(sec, "K"), Some(v), "{t:?}");
            }
            i.set_section(sec, &[]);
        }
        for l in split_lines(&t) {
            assert_eq!(lower(&l).len(), l.len());
            black_box((atoi(&l), to_num(&l), trim(&l), wild(&l, "a.ini"), wild("*a?=*", &l), contains_i(&l, "é")));
            black_box((starts_with_i(&l, "[é"), ends_with_i(&l, "é]"), parent_of(&l), no_slash(&l), file_part(&l)));
            black_box((apply::header(&l), report::same_value(&l, "1")));
        }
    }
    let custom = "# c\n[Engine:SystemSettings]\n{500-503}^r.A {POOL}\n[Game:/Script/X]+B=1\n[Fix]\nr.C={CAP}\n[Ishimura:Fix]a=1\n-force-d3d11\n";
    let unreal = Game { ue_major: 5, ue_minor: 1, ..Game::new() };
    for t in texts(61, 250, &[custom]) {
        for g in [&unreal, &g] {
            black_box(catalog::parse_lines(&t, g, "custom", &mut Vec::new()));
        }
    }
}

#[test]
fn reports_and_lists_take_anything() {
    let _t = test_data();
    let wanted = [entry("Engine", "SystemSettings", "r.A", "1"), entry("Game", "S", "B", "x")];
    let check = "E\t5.3\nR\tr.A\t1\t1\tok\nB\t1\nC\tr.RayTracing\t0\tours\n";
    let log = "LogConfig: Setting CVar [[r.A:1.0]]\nSetting the console variable 'r.A' with 'SetByDeviceProfile' was ignored as it is lower priority than the previous 'SetByCode'\nRay tracing is enabled\n";
    let dump = "r.A = 1\n\"respawn.X\": \"2\",\nsg.B | 3 | Cvar\n{ \"é.c\" 4 }\n";
    for t in texts(70, 200, &[check, log, dump]) {
        black_box((report::from_live(&t, &wanted), report::from_log(&t, &wanted), report::ray_tracing(&t)));
        black_box((live::caps_from_report(&t, &mut Caps::default()), live::other_mods(&t, |n| n.len() > 3)));
        black_box((tools::compare(&tools::dump_values(&t), &wanted), tools::own_settings(&t)));
    }
    black_box(live::list_text(&wanted));
    let mods = data_dir().to_string();
    for raw in inputs(71, 30, &[b"A : 1\r\nSurrealRustLive : 1\r\n\r\n; Built-in keybinds\r\nKeybinds : 1\r\n"]) {
        assert!(write_file(&(mods.clone() + "mods.txt"), &raw));
        assert!(live::write_mods_txt(&mods, true, (raw.len() % 3 > 0).then_some(true)));
        if let Some(on) = live::with_mod(&raw, true) {
            let clean = live::with_mod(&raw, false).unwrap();
            assert_eq!(live::with_mod(&on, false).unwrap(), clean);
        }
    }
}

#[test]
fn measurements_take_anything() {
    let head = "Application,SwapChainAddress,msBetweenPresents\r\n";
    let csv = head.to_string() + &"g.exe,0x1,16.6\r\n\"g.exe\",0x1,90\r\n".repeat(60);
    let mut r = Rng(80);
    assert!(measure::analyze(csv.as_bytes(), "g.exe", 0.0).is_ok());
    for _ in 0..1500 {
        let raw = r.change(csv.as_bytes());
        black_box(measure::analyze(&raw, "g.exe", r.below(3) as f64).is_ok());
    }
    for raw in inputs(81, 100, &[(head.to_string() + "g.exe,1,5e999\n").as_bytes()]) {
        black_box(measure::analyze(&raw, "g.exe", 0.0).is_ok());
    }
    let runs = "1\tA\t60.00\t3600\t60.00\t50.00\t40.00\t2147483647\t0\t0.5\t20";
    let all: Vec<Run> = texts(82, 500, &[runs]).filter_map(|t| measure::parse_run(&t)).collect();
    for w in all.windows(2) {
        black_box(measure::run_compare(w));
    }
}
