//! The stutter check with PresentMon (MIT, Intel; downloaded once). Port of src/measure.cpp.
//!
//! PresentMon runs with administrator rights (Windows needs them to read frame timing), so only the official file,
//! known by its SHA-256, is ever started.
use std::collections::BTreeMap;
use std::fs::{self, File};
use std::io::Read;
use std::os::windows::fs::OpenOptionsExt;

use appkit::sys::{Wide, sha256};
use windows::Win32::Foundation::{CloseHandle, ERROR_CANCELLED};
use windows::Win32::Storage::FileSystem::FILE_SHARE_READ;
use windows::Win32::System::Threading::{GetExitCodeProcess, WaitForSingleObject};
use windows::Win32::UI::Shell::{SEE_MASK_NOASYNC, SEE_MASK_NOCLOSEPROCESS, SHELLEXECUTEINFOW, ShellExecuteExW};
use windows::Win32::UI::WindowsAndMessaging::SW_HIDE;
use windows::core::w;

use crate::base::*;
use crate::types::*;

pub const MEASURE_SECONDS: u32 = 60;
pub const MEASURE_LEAD: u32 = 10;

pub const PM_NAME: &str = "PresentMon-2.6.0-x64.exe";
const PM_URL: &str = "https://github.com/GameTechDev/PresentMon/releases/download/v2.6.0/PresentMon-2.6.0-x64.exe";
const PM_SHA: &str = "b2a706bc6ad475749e3b7e3409263aa1e6906d45bdcf993f6dbc0f660188f1af";
/// The file has about 1 MB.
const PM_MAX: usize = 32 << 20;

fn pm_dir() -> String {
    data_dir().to_string() + "Cache\\Surreal-PresentMon\\" // nothing else is ever put there
}
/// The copy in Data\Cache, empty until downloaded.
pub fn presentmon_exe() -> String {
    let p = pm_dir() + PM_NAME;
    if is_file(&p) { p } else { String::new() }
}
/// Opens the file if it has this SHA-256 and is alone in its folder (a program loads DLLs from its own folder first).
/// While the returned file stays open, Windows lets nobody change, replace or delete it.
fn open_genuine(p: &str, sha: &str) -> Option<File> {
    let mut f = File::options().read(true).share_mode(FILE_SHARE_READ.0).open(p).ok()?;
    let mut data = Vec::new();
    (&mut f).take(PM_MAX as u64 + 1).read_to_end(&mut data).ok()?;
    let alone = fs::read_dir(parent_of(p)).ok()?.count() == 1;
    (alone && sha256(&data)? == sha).then_some(f)
}
pub fn presentmon_ensure(progress: Progress) -> Result<(), String> {
    let p = pm_dir() + PM_NAME;
    if open_genuine(&p, PM_SHA).is_some() {
        return Ok(());
    }
    delete_tree(&no_slash(&pm_dir()));
    progress("Downloading PresentMon", 0.0);
    let data = http_get(PM_URL, PM_MAX, &|got, total| {
        let part = if total > 0 { got as f64 / total as f64 } else { -1.0 };
        progress(&format!("Downloading PresentMon ({:.1} MB)", got as f64 / 1048576.0), part);
    });
    if canceled() {
        return Err("Canceled.".into());
    }
    let data = data.map_err(|e| {
        let code = e.strip_prefix("The server answered with error ").and_then(|c| c.strip_suffix('.'));
        "Couldn't download PresentMon. Check your internet connection and try again.".to_string()
            + &code.map_or(String::new(), |c| format!(" (GitHub answered {c}.)"))
    })?;
    if sha256(&data).as_deref() != Some(PM_SHA) {
        return Err("The PresentMon download didn't match the official file, so Surreal didn't use it.".into());
    }
    if !write_file(&p, &data) {
        return Err("Couldn't save PresentMon in Surreal's Data folder.".into());
    }
    log_line("PresentMon downloaded and verified");
    Ok(())
}
/// The command line for PresentMon. The names come from files, so a quote in one must not start another option.
fn capture_args(exe_name: &str, csv: &str) -> String {
    format!(
        "--process_name \"{}\" --output_file \"{}\" --timed {} --terminate_after_timed --stop_existing_session \
         --session_name SurrealMeasure --no_console_stats",
        exe_name.replace('"', ""),
        csv.replace('"', ""),
        MEASURE_LEAD + MEASURE_SECONDS
    )
}
/// Asks for administrator rights; returns when the measurement is done. `started`: PresentMon runs now.
pub fn measure_capture(g: &Game, csv: &str, started: &dyn Fn()) -> Result<(), String> {
    let pm = pm_dir() + PM_NAME;
    let Some(held) = open_genuine(&pm, PM_SHA) else {
        delete_tree(&no_slash(&pm_dir()));
        return Err("PresentMon in Surreal's Data folder isn't the official file, so it wasn't run. Measure again to download it fresh.".into());
    };
    let dir = parent_of(csv);
    mkdirs(&dir);
    delete_file(csv);
    let name = file_part(&g.exe);
    let (file, args, dir) = (Wide::new(&pm), Wide::new(capture_args(name, csv)), Wide::new(&dir));
    let mut se = SHELLEXECUTEINFOW {
        cbSize: size_of::<SHELLEXECUTEINFOW>() as u32,
        fMask: SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC,
        lpVerb: w!("runas"),
        lpFile: file.p(),
        lpParameters: args.p(),
        lpDirectory: dir.p(),
        nShow: SW_HIDE.0,
        ..Default::default()
    };
    // SAFETY: the struct says its size and all texts outlive the call.
    if let Err(e) = unsafe { ShellExecuteExW(&mut se) } {
        return Err(if e.code() == ERROR_CANCELLED.to_hresult() {
            "Windows permission was declined, so nothing was measured.".into()
        } else {
            "Couldn't start PresentMon.".into()
        });
    }
    started(); // The countdown starts now, not before the permission prompt.
    let mut code = 0u32;
    if !se.hProcess.is_invalid() {
        // SAFETY: the process handle is ours (NOCLOSEPROCESS) and is closed once.
        unsafe {
            WaitForSingleObject(se.hProcess, (MEASURE_LEAD + MEASURE_SECONDS + 60) * 1000);
            _ = GetExitCodeProcess(se.hProcess, &mut code);
            _ = CloseHandle(se.hProcess);
        }
    }
    drop(held);
    if file_size(csv) < 64 {
        return Err(format!(
            "PresentMon didn't record any frames from {name} (code {code}). Keep the game running and switch to it within {MEASURE_LEAD} seconds."
        ));
    }
    Ok(())
}

// ---- analysis ----

fn csv_fields(line: &[u8]) -> Vec<Vec<u8>> {
    let (mut out, mut cur, mut quoted) = (Vec::new(), Vec::new(), false);
    for &c in line {
        match c {
            b'"' => quoted = !quoted,
            b',' if !quoted => out.push(std::mem::take(&mut cur)),
            b'\r' => {}
            _ => cur.push(c),
        }
    }
    out.push(cur);
    out
}
/// The number a field starts with (a row can be cut off anywhere).
fn number(field: &[u8]) -> Option<f64> {
    let f = field.trim_ascii_start();
    let n = f.iter().take(64).take_while(|c| c.is_ascii_digit() || b"+-.eE".contains(c)).count();
    let s = std::str::from_utf8(f.get(..n)?).ok()?;
    (1..=n).rev().find_map(|e| s.get(..e)?.parse().ok())
}
pub fn analyze_frames(csv: &str, exe_name: &str, skip_seconds: f64) -> Result<Run, String> {
    analyze(&read_file(csv).ok_or("Couldn't read the measurement.")?, exe_name, skip_seconds)
}
pub(crate) fn analyze(raw: &[u8], exe_name: &str, skip_seconds: f64) -> Result<Run, String> {
    let raw = raw.strip_prefix(b"\xEF\xBB\xBF").unwrap_or(raw);
    let mut lines = raw.split(|&c| c == b'\n');
    let head = csv_fields(lines.next().unwrap_or_default());
    if !raw.contains(&b'\n') {
        return Err("The measurement is empty.".into());
    }
    let column = |name: &str| head.iter().rposition(|h| h.trim_ascii().eq_ignore_ascii_case(name.as_bytes()));
    let (Some(app), Some(time)) = (column("application"), column("msbetweenpresents")) else {
        return Err("The measurement file isn't in PresentMon's format.".into());
    };
    let chain = column("swapchainaddress");
    // The game's swap chain with the most frames (menus or launchers can present on others).
    let mut chains: BTreeMap<Vec<u8>, Vec<f64>> = BTreeMap::new();
    for l in lines {
        let mut f = csv_fields(l);
        let (Some(a), Some(t)) = (f.get(app), f.get(time)) else { continue };
        if !a.trim_ascii().eq_ignore_ascii_case(exe_name.as_bytes()) {
            continue;
        }
        let Some(v) = number(t).filter(|v| *v > 0.0 && *v <= 10000.0) else { continue };
        let key = chain.and_then(|c| f.get_mut(c)).map(std::mem::take).unwrap_or_default();
        chains.entry(key).or_default().push(v);
    }
    let mut all = Vec::new();
    for v in chains.into_values() {
        if v.len() > all.len() {
            all = v;
        }
    }
    // Skip the first seconds (switching to the game).
    let mut t = 0.0;
    all.retain(|v| {
        t += v;
        t > skip_seconds * 1000.0
    });
    let ft = all;
    if ft.len() < 100 {
        return Err(format!(
            "Too few frames from {exe_name} were recorded ({}). Keep the game in front for the whole minute.",
            ft.len()
        ));
    }
    let total: f64 = ft.iter().fold(0.0, |a, v| a + v);
    let mut sorted = ft.clone();
    sorted.sort_by(f64::total_cmp);
    let pct = |p: f64| sorted[((p * sorted.len() as f64).ceil() as usize).clamp(1, sorted.len()) - 1];
    let seconds = total / 1000.0;
    let mut r = Run {
        frames: ft.len() as i32,
        seconds,
        avg_fps: ft.len() as f64 / seconds,
        low1: 1000.0 / pct(0.99),
        low01: 1000.0 / pct(0.999),
        worst_ms: sorted[sorted.len() - 1],
        ..Run::default()
    };
    // Stutters: at least 2.5x the median of the 30 frames before it, and 6 ms longer.
    // Freezes: over 33 ms (more than two refreshes at 60 Hz) and twice the median.
    let mut lost = 0.0;
    let mut win = Vec::new();
    for (i, &v) in ft.iter().enumerate().skip(10) {
        win.clear();
        win.extend_from_slice(&ft[i.saturating_sub(30)..i]);
        let mid = win.len() / 2;
        let med = *win.select_nth_unstable_by(mid, f64::total_cmp).1;
        if v >= 2.5 * med && v - med >= 6.0 {
            r.stutters += 1;
            lost += v - med;
        }
        if v > 33.4 && v >= 2.0 * med {
            r.freezes += 1;
        }
    }
    r.stutter_pct = lost / total * 100.0;
    Ok(r)
}

// ---- results ----

fn runs_file(g: &Game) -> String {
    game_file(g, ".runs.txt")
}
pub(crate) fn parse_run(line: &str) -> Option<Run> {
    let f: Vec<&str> = line.split('\t').collect();
    let num = |i: usize| f.get(i).and_then(|s| to_num(s));
    let int = |i: usize| f.get(i).and_then(|s| s.parse().ok());
    Some(Run {
        when: f.first()?.parse().ok()?,
        label: f.get(1)?.to_string(),
        seconds: num(2)?,
        frames: int(3)?,
        avg_fps: num(4)?,
        low1: num(5)?,
        low01: num(6)?,
        stutters: int(7)?,
        freezes: int(8)?,
        stutter_pct: num(9)?,
        worst_ms: num(10)?,
    })
}
/// Oldest first.
pub fn load_runs(g: &Game) -> Vec<Run> {
    split_lines(&read_text(&runs_file(g))).iter().filter_map(|l| parse_run(l)).collect()
}
/// False: it couldn't, or the earlier ones can't be read and stay as they are.
pub fn save_run(g: &Game, r: &Run) -> bool {
    if read_or_missing(&runs_file(g)).is_err() {
        return false;
    }
    let mut v = load_runs(g);
    v.push(r.clone());
    let text: String = v[v.len().saturating_sub(20)..]
        .iter()
        .map(|x| {
            format!(
                "{}\t{}\t{:.2}\t{}\t{:.2}\t{:.2}\t{:.2}\t{}\t{}\t{:.3}\t{:.2}\r\n",
                x.when,
                x.label.replace(['\t', '\r', '\n'], " "),
                x.seconds,
                x.frames,
                x.avg_fps,
                x.low1,
                x.low01,
                x.stutters,
                x.freezes,
                x.stutter_pct,
                x.worst_ms
            )
        })
        .collect();
    let ok = write_file(&runs_file(g), &encode_text(&text, Enc::Utf8Bom));
    settings_changed();
    ok
}
pub fn clear_runs(g: &Game) {
    delete_file(&runs_file(g));
    settings_changed();
}
/// The latest run against the last one with other settings, or else the one before it (empty: only one run), and
/// whether it is better: 1, -1, 0 mixed.
pub fn run_compare(runs: &[Run]) -> (String, i32) {
    let Some((a, before)) = runs.split_last() else { return Default::default() };
    let Some(b) = before.iter().rfind(|r| r.label != a.label).or(before.last()) else { return Default::default() };
    let per_minute =
        |r: &Run| if r.seconds > 0.0 { (f64::from(r.stutters) * 60.0 / r.seconds).round() as i64 } else { 0 };
    let d = per_minute(b).saturating_sub(per_minute(a));
    let mut text = format!("Compared with {}: ", b.label);
    text += &match d.unsigned_abs() {
        0 => "the same number of stutters".to_string(),
        n => format!("{n} {} stutter{} a minute", if d > 0 { "fewer" } else { "more" }, if n == 1 { "" } else { "s" }),
    };
    if b.low1 > 0.0 {
        let p = (a.low1 - b.low1) / b.low1 * 100.0;
        text += &if p.abs() < 3.0 {
            ", slowest 1% of frames about the same".to_string()
        } else {
            format!(", slowest 1% of frames {}% {}", p.abs().round() as i64, if p > 0.0 { "faster" } else { "slower" })
        };
    }
    (text + ".", d.signum() as i32)
}

#[cfg(test)]
mod tests {
    use super::*;

    const HEAD: &str = "Application,ProcessID,SwapChainAddress,PresentRuntime,SyncInterval,PresentFlags,AllowsTearing,PresentMode,CPUStartTime,MsBetweenPresents";

    /// The file tests/run_tests.py makes.
    fn pm_csv(mut spikes: i32) -> String {
        let (mut out, mut t, mut n) = (HEAD.to_string() + "\n", 0.0, 0);
        while t < 70.0 {
            let mut ft = 10.0;
            if t > 12.0 && n % 500 == 0 && spikes > 0 {
                ft = 60.0;
                spikes -= 1;
            }
            out += &format!("JediSurvivor.exe,100,0x1,DXGI,0,0,1,Hardware: Independent Flip,{t:.4},{ft:.3}\n");
            out += &format!("dwm.exe,50,0x2,DXGI,1,0,0,Composed: Flip,{t:.4},250.000\n");
            t += ft / 1000.0;
            n += 1;
        }
        out
    }
    fn line(r: &Run) -> String {
        format!(
            "frames {} seconds {:.1} avg {:.1} low1 {:.1} low01 {:.1} stutters {} freezes {} pct {:.2} worst {:.1}",
            r.frames, r.seconds, r.avg_fps, r.low1, r.low01, r.stutters, r.freezes, r.stutter_pct, r.worst_ms
        )
    }

    #[test]
    fn analyze_known_files() {
        let mut a = analyze(pm_csv(10).as_bytes(), "JediSurvivor.exe", 10.0).unwrap();
        let mut b = analyze(pm_csv(2).as_bytes(), "jedisurvivor.EXE", 10.0).unwrap();
        assert_eq!(
            line(&a),
            "frames 5951 seconds 60.0 avg 99.2 low1 100.0 low01 16.7 stutters 10 freezes 10 pct 0.83 worst 60.0"
        );
        assert_eq!(
            line(&b),
            "frames 5991 seconds 60.0 avg 99.8 low1 100.0 low01 100.0 stutters 2 freezes 2 pct 0.17 worst 60.0"
        );
        a.label = "Game's own".into();
        b.label = "Recommended".into();
        let (text, better) = run_compare(&[a, b]);
        assert_eq!(better, 1);
        assert!(text.starts_with("Compared with Game's own: 8 fewer stutters a minute"), "{text}");
    }

    #[test]
    fn analyze_broken_files() {
        let err = |raw: &[u8]| analyze(raw, "a.exe", 0.0).unwrap_err();
        assert_eq!(err(b""), "The measurement is empty.");
        assert_eq!(err(HEAD.as_bytes()), "The measurement is empty.");
        assert_eq!(err(b"a,b\nc,d\n"), "The measurement file isn't in PresentMon's format.");
        assert!(err(b"\0\xFF\"\n\xFE").contains("format"));
        assert!(err((HEAD.to_string() + "\n").as_bytes()).starts_with("Too few frames from a.exe were recorded (0)"));
        // Cut-off rows, odd numbers and bytes that aren't text are left out; the good rows count.
        let mut raw = b"\xEF\xBB\xBF\"Application\",SwapChainAddress,MsBetweenPresents\r\n".to_vec();
        raw.extend(b"a.exe,0x1\r\na.exe\r\n,,\r\na.exe,0x1,\r\na.exe,0x1,nan\r\na.exe,0x1,inf\r\na.exe,0x1,-5\r\na.exe,0x1,1e9\r\n\xFF\xFE,\xFF,\xFF\r\n");
        raw.extend(b"A.EXE ,0x1,10.0\r\n".repeat(120));
        raw.extend(b"\"a.exe\",0x2,5\r\n".repeat(90));
        raw.extend(b"a.exe,0x1,10.");
        let r = analyze(&raw, "a.exe", 0.0).unwrap();
        assert_eq!((r.frames, r.avg_fps, r.stutters), (121, 100.0, 0));
        // Cut anywhere: never a panic.
        let whole = pm_csv(3);
        for cut in (0..whole.len()).step_by(4999).chain(0..200) {
            _ = analyze(&whole.as_bytes()[..cut], "JediSurvivor.exe", 1.0);
        }
        assert_eq!(analyze_frames("C:\\no\\such.csv", "a.exe", 0.0).unwrap_err(), "Couldn't read the measurement.");
    }

    #[test]
    fn numbers_as_far_as_they_go() {
        for (s, v) in [("16.6", Some(16.6)), (" 1.", Some(1.0)), ("2e", Some(2.0)), ("3x", Some(3.0)), ("x", None)] {
            assert_eq!(number(s.as_bytes()), v, "{s}");
        }
        assert_eq!(number(&[b'9'; 5000]).map(|v| v > 1e60), Some(true));
    }

    #[test]
    fn runs_are_kept() {
        let _t = test_data();
        let g = Game { id: "manual:1".into(), ..Game::new() };
        assert!(load_runs(&g).is_empty());
        let mut r = Run { label: "a\tb".into(), seconds: 60.25, frames: 6000, avg_fps: 99.5, ..Run::default() };
        for i in 0..25 {
            r.when = i;
            save_run(&g, &r);
        }
        let v = load_runs(&g);
        assert_eq!((v.len(), v[0].when, v[19].when), (20, 5, 24));
        assert_eq!(v[19], Run { label: "a b".into(), ..r });
        let p = runs_file(&g);
        let mut raw = read_file(&p).unwrap();
        raw.truncate(raw.len() - 20);
        raw.extend(b"\nx\ty\n\xFF\xFE");
        assert!(write_file(&p, &raw));
        assert_eq!(load_runs(&g).len(), 19);
        clear_runs(&g);
        assert!(load_runs(&g).is_empty());
    }

    #[test]
    fn compare_texts() {
        let run =
            |label: &str, stutters, low1| Run { label: label.into(), seconds: 60.0, stutters, low1, ..Run::default() };
        assert_eq!(run_compare(&[run("A", 1, 1.0)]), (String::new(), 0));
        let v = [run("A", 3, 100.0), run("B", 9, 50.0), run("B", 4, 90.0)];
        let want = "Compared with A: 1 more stutter a minute, slowest 1% of frames 10% slower.";
        assert_eq!(run_compare(&v), (want.into(), -1));
        let v = [run("A", 3, 100.0), run("A", 3, 101.0)];
        let want = "Compared with A: the same number of stutters, slowest 1% of frames about the same.";
        assert_eq!(run_compare(&v), (want.into(), 0));
        // Odd numbers from a damaged file.
        let mut odd = [run("A", i32::MIN, 0.0), run("B", i32::MAX, 0.0)];
        odd.iter_mut().for_each(|r| r.seconds = 1e-300);
        assert_eq!(run_compare(&odd).1, -1);
    }

    #[test]
    fn only_the_genuine_file_opens_and_stays_the_same() {
        let _t = test_data();
        let p = pm_dir() + PM_NAME;
        assert!(presentmon_exe().is_empty() && open_genuine(&p, PM_SHA).is_none());
        assert!(write_file(&p, b"tool"));
        assert_eq!(presentmon_exe(), p);
        assert!(open_genuine(&p, PM_SHA).is_none());
        let sha = sha256(b"tool").unwrap();
        let held = open_genuine(&p, &sha).unwrap();
        assert!(!write_file(&p, b"evil") && !delete_file(&p) && fs::write(&p, "evil").is_err());
        assert_eq!(read_file(&p).as_deref(), Some(&b"tool"[..]));
        drop(held);
        assert!(write_file(&(pm_dir() + "version.dll"), b"x") && open_genuine(&p, &sha).is_none());
        // A file that isn't the official one is never started.
        let e = measure_capture(&Game::new(), &(data_dir().to_string() + "a.csv"), &|| panic!("started")).unwrap_err();
        assert!(e.contains("isn't the official file") && presentmon_exe().is_empty());
    }

    #[test]
    fn a_quote_in_a_name_starts_no_option() {
        let a = capture_args("x.exe\" --output_file \"C:\\y", "C:\\d\\run.csv");
        assert_eq!(a.matches('"').count(), 4);
        assert!(a.contains("--timed 70 "));
    }
}
