// Surreal: what upscalers and frame generation a game ships, and stutter measurement.
//
// Stutter measurement uses PresentMon (MIT, Intel), the frame-timing tool reviewers use. Surreal downloads the official
// console build once, checks its SHA-256, and runs it with administrator rights (Windows needs them to read frame
// timing) for a fixed time against the game's process. The frame times are summarized as average FPS, 1% and 0.1%
// lows, stutters (a frame at least 2.5 times as long as the frames around it) and freezes (over 33 ms: the picture
// held for more than two refreshes at 60 Hz). Every result is kept with the settings that were in effect, so a run
// with the game's own settings and one with Surreal's can be compared.
#include "surreal.h"
#include <shellapi.h>
#include <algorithm>

// ---------------------------------------------------------------- upscalers in the game folder
struct Known { const wchar_t* file; const wchar_t* what; };
static const Known KNOWN[] = {
    { L"nvngx_dlss.dll", L"DLSS Super Resolution" },
    { L"nvngx_dlssg.dll", L"DLSS Frame Generation" },
    { L"nvngx_dlssd.dll", L"DLSS Ray Reconstruction" },
    { L"sl.interposer.dll", L"NVIDIA Streamline" },
    { L"sl.reflex.dll", L"NVIDIA Reflex" },
    { L"amd_fidelityfx_dx12.dll", L"AMD FSR" },
    { L"amd_fidelityfx_upscaler_dx12.dll", L"AMD FSR" },
    { L"amd_fidelityfx_framegeneration_dx12.dll", L"AMD FSR Frame Generation" },
    { L"ffx_fsr2_api_x64.dll", L"AMD FSR 2" },
    { L"libxess.dll", L"Intel XeSS" },
    { L"libxess_fg.dll", L"Intel XeSS Frame Generation" },
    { L"OptiScaler.ini", L"OptiScaler (a mod)" },
};
// Breadth-first, so the copy nearest the top (usually the game's own Binaries) wins. Junctions and symbolic links are
// skipped and the walk stops after 3000 folders, so a game added from a big library folder can't stall the window.
static void scan_tree(const wstr& root, std::vector<Upscaler>& out) {
    std::vector<std::pair<wstr, int>> queue = { { root, 0 } };
    for (size_t qi = 0; qi < queue.size() && qi < 3000; ++qi) {
        wstr dir = queue[qi].first; int depth = queue[qi].second;
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW((dir + L"*").c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            wstr n = fd.cFileName;
            if (n == L"." || n == L"..") continue;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) continue;
                if (depth >= 8 || ieq(n, L"Content") || ieq(n, L"Movies") || ieq(n, L"Saved") || ieq(n, L"Paks") || ieq(n, L"__Installer") || n[0] == L'.') continue;
                queue.push_back({ dir + n + L"\\", depth + 1 });
                continue;
            }
            for (auto& k : KNOWN)
                if (ieq(n, k.file)) {
                    bool dup = false;
                    for (auto& u : out) if (ieq(u.file, n)) dup = true;
                    if (!dup) { Upscaler u; u.what = k.what; u.file = k.file; u.path = dir + n; u.version = file_version(u.path); out.push_back(u); }
                }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
}
std::vector<Upscaler> game_upscalers(const Game& g, bool rescan) {
    static std::map<wstr, std::vector<Upscaler>> cache;
    auto it = cache.find(g.id);
    if (it != cache.end() && !rescan) return it->second;
    std::vector<Upscaler> v;
    if (!g.bin_dir.empty() && is_dir(g.bin_dir)) scan_tree(with_slash(g.bin_dir), v);   // the game's own copy first
    if (!g.install_dir.empty() && is_dir(g.install_dir)) scan_tree(with_slash(g.install_dir), v);
    std::stable_sort(v.begin(), v.end(), [](const Upscaler& a, const Upscaler& b) {
        auto rank = [](const Upscaler& u) { for (int i = 0; i < (int)(sizeof(KNOWN) / sizeof(KNOWN[0])); ++i) if (ieq(u.file, KNOWN[i].file)) return i; return 99; };
        return rank(a) < rank(b);
    });
    cache[g.id] = v;
    return v;
}
bool game_has_file(const Game& g, const wchar_t* file_name) {
    for (auto& u : game_upscalers(g)) if (ieq(u.file, file_name)) return true;
    return false;
}
bool nvidia_gpu() { return contains_i(gpu_name(), L"NVIDIA"); }

// ---------------------------------------------------------------- PresentMon
static const wchar_t* PM_VER = L"2.6.0";
static const wchar_t* PM_URL = L"https://github.com/GameTechDev/PresentMon/releases/download/v2.6.0/PresentMon-2.6.0-x64.exe";
static const char* PM_SHA = "b2a706bc6ad475749e3b7e3409263aa1e6906d45bdcf993f6dbc0f660188f1af";
const int MEASURE_SECONDS = 60, MEASURE_LEAD = 10;

static wstr pm_dir() { return g_data_dir + L"Cache\\Surreal-PresentMon\\"; }   // nothing else is ever put there
static wstr pm_path() { return pm_dir() + L"PresentMon-" + PM_VER + L"-x64.exe"; }
// Only the official file is ever run (it runs as administrator): checked when downloaded and again before every run.
static bool pm_genuine(const wstr& p) { str hex; return is_file(p) && sha256_file(p, hex) && lowera(hex) == PM_SHA; }
wstr presentmon_exe() { return is_file(pm_path()) ? pm_path() : wstr(); }
bool presentmon_ensure(const std::function<void(const wstr&, double)>& progress, wstr& err) {
    if (pm_genuine(pm_path())) return true;
    delete_file(pm_path());
    mkdirs(pm_dir());
    wstr part = pm_path() + L".part";
    if (progress) progress(L"Downloading PresentMon", 0);
    int st = http_get(PM_URL, nullptr, part, [&](unsigned long long got, unsigned long long total) {
        if (progress) progress(fmt(L"Downloading PresentMon (%.1f MB)", got / 1048576.0), total ? (double)got / total : -1);
    });
    if (g_http_cancel) { delete_file(part); err = L"Canceled."; return false; }
    if (st != 200) { delete_file(part); err = L"Couldn't download PresentMon. Check your internet connection and try again." + (st ? fmt(L" (GitHub answered %d.)", st) : wstr()); return false; }
    str hex;
    if (!sha256_file(part, hex) || lowera(hex) != PM_SHA) { delete_file(part); err = L"The PresentMon download didn't match the official file, so Surreal didn't use it."; return false; }
    if (!MoveFileExW(part.c_str(), pm_path().c_str(), MOVEFILE_REPLACE_EXISTING)) { delete_file(part); err = L"Couldn't save PresentMon in Surreal's Data folder."; return false; }
    log_line(L"PresentMon downloaded and verified");
    return true;
}
void delete_presentmon() {
    delete_tree(no_slash(pm_dir()));
    wstr old = g_data_dir + L"Cache\\PresentMon\\";   // up to 1.8.6
    delete_file(old + file_part(pm_path()));
    RemoveDirectoryW(no_slash(old).c_str());
}
bool measure_capture(const Game& g, const wstr& csv, const std::function<void()>& started, wstr& err) {
    wstr pm = presentmon_exe();
    // Kept open until it has started, so the file checked is the file that runs. Nothing else belongs in its folder, and
    // Windows would load a DLL found there.
    HANDLE hold = CreateFileW(pm.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    auto refuse = [&](const wstr& why) { if (hold != INVALID_HANDLE_VALUE) CloseHandle(hold); err = why; return false; };
    if (hold == INVALID_HANDLE_VALUE || !pm_genuine(pm)) {
        refuse(L"PresentMon in Surreal's Data folder isn't the official file, so it wasn't run. Measure again to download it fresh.");
        delete_file(pm);
        return false;
    }
    for (auto& n : list_dir(pm_dir(), L"*", true, true)) {
        wstr f = pm_dir() + n;
        if (ieq(f, pm)) continue;
        if (is_dir(f)) delete_tree(f); else delete_file(f);
        if (is_dir(f) || is_file(f)) return refuse(L"PresentMon wasn't run, because Surreal couldn't delete a file that doesn't belong in its folder: " + f);
    }
    mkdirs(parent_of(csv));
    wstr args = L"--process_name \"" + file_part(g.exe) + L"\" --output_file \"" + csv + L"\"" +
                fmt(L" --timed %d", MEASURE_LEAD + MEASURE_SECONDS) +
                L" --terminate_after_timed --stop_existing_session --session_name SurrealMeasure --no_console_stats";
    wstr dir = known_folder(FOLDERID_System);
    SHELLEXECUTEINFOW se = { sizeof(se) };
    se.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    se.lpVerb = L"runas"; se.lpFile = pm.c_str(); se.lpParameters = args.c_str(); se.lpDirectory = dir.c_str();
    se.nShow = SW_HIDE;
    bool ran = ShellExecuteExW(&se); DWORD why = GetLastError();
    CloseHandle(hold);
    if (!ran) {
        err = why == ERROR_CANCELLED ? L"Windows permission was declined, so nothing was measured." : L"Couldn't start PresentMon.";
        return false;
    }
    if (started) started();   // the countdown starts now, not before the permission prompt
    DWORD code = 0;
    if (se.hProcess) {
        WaitForSingleObject(se.hProcess, (MEASURE_LEAD + MEASURE_SECONDS + 60) * 1000);
        GetExitCodeProcess(se.hProcess, &code);
        CloseHandle(se.hProcess);
    }
    if (!is_file(csv) || file_size(csv) < 64) {
        err = fmt(L"PresentMon didn't record any frames from %s (code %lu). Keep the game running and switch to it within %d seconds.", file_part(g.exe).c_str(), code, MEASURE_LEAD);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- analysis
static std::vector<str> csv_fields(const str& line) {
    std::vector<str> f; str cur; bool q = false;
    for (char c : line) {
        if (c == '"') q = !q;
        else if (c == ',' && !q) { f.push_back(cur); cur.clear(); }
        else if (c != '\r') cur += c;
    }
    f.push_back(cur);
    return f;
}
bool analyze_frames(const wstr& csv, const wstr& exe_name, double skip_seconds, Run& r, wstr& err) {
    str raw;
    if (!read_file(csv, raw)) { err = L"Couldn't read the measurement."; return false; }
    auto lines = split_lines(raw);
    if (lines.size() < 2) { err = L"The measurement is empty."; return false; }
    auto head = csv_fields(lines[0]);
    int c_app = -1, c_ft = -1, c_sc = -1;
    for (int i = 0; i < (int)head.size(); ++i) {
        str h = lowera(trima(head[i]));
        if (h == "application") c_app = i;
        else if (h == "msbetweenpresents") c_ft = i;
        else if (h == "swapchainaddress") c_sc = i;
    }
    if (c_app < 0 || c_ft < 0) { err = L"The measurement file isn't in PresentMon's format."; return false; }
    str want = lowera(narrow(exe_name));
    // The game's swap chain with the most frames (menus or launchers can present on others).
    std::map<str, std::vector<double>> chains;
    for (size_t i = 1; i < lines.size(); ++i) {
        auto f = csv_fields(lines[i]);
        if ((int)f.size() <= std::max(c_app, c_ft)) continue;
        if (lowera(trima(f[c_app])) != want) continue;
        char* e = nullptr; double v = strtod(f[c_ft].c_str(), &e);
        if (e == f[c_ft].c_str() || !(v > 0) || v > 10000) continue;
        chains[c_sc >= 0 && c_sc < (int)f.size() ? f[c_sc] : str()].push_back(v);
    }
    std::vector<double> all;
    for (auto& kv : chains) if (kv.second.size() > all.size()) all = kv.second;
    // Skip the first seconds (switching to the game).
    std::vector<double> ft;
    double t = 0;
    for (double v : all) { t += v; if (t > skip_seconds * 1000) ft.push_back(v); }
    if (ft.size() < 100) { err = fmt(L"Too few frames from %s were recorded (%d). Keep the game in front for the whole minute.", exe_name.c_str(), (int)ft.size()); return false; }
    double total = 0, worst = 0;
    for (double v : ft) { total += v; worst = std::max(worst, v); }
    std::vector<double> s = ft;
    std::sort(s.begin(), s.end());
    auto pct = [&](double p) { size_t i = (size_t)std::ceil(p * s.size()); if (i < 1) i = 1; if (i > s.size()) i = s.size(); return s[i - 1]; };
    r.frames = (int)ft.size();
    r.seconds = total / 1000;
    r.avg_fps = r.frames / r.seconds;
    r.low1 = 1000 / pct(0.99);
    r.low01 = 1000 / pct(0.999);
    r.worst_ms = worst;
    // Stutters: a frame at least 2.5x the median of the 30 before it (and 6 ms longer); freezes: over 33 ms and twice the median.
    r.stutters = r.freezes = 0;
    double lost = 0;
    std::vector<double> win;
    for (size_t i = 0; i < ft.size(); ++i) {
        if (i >= 10) {
            win.assign(ft.begin() + (i > 30 ? i - 30 : 0), ft.begin() + i);
            std::nth_element(win.begin(), win.begin() + win.size() / 2, win.end());
            double med = win[win.size() / 2];
            if (ft[i] >= 2.5 * med && ft[i] - med >= 6) { ++r.stutters; lost += ft[i] - med; }
            if (ft[i] > 33.4 && ft[i] >= 2 * med) ++r.freezes;
        }
    }
    r.stutter_pct = total > 0 ? lost / total * 100 : 0;
    return true;
}

// ---------------------------------------------------------------- results
static wstr runs_file(const Game& g) { return game_file(g, L".runs.txt"); }
std::vector<Run> load_runs(const Game& g) {
    std::vector<Run> v;
    str raw;
    if (!read_file(runs_file(g), raw)) return v;
    int enc; wstr text = decode_text(raw, &enc);
    for (auto& l : split(replace_all(text, L"\r", L""), L'\n')) {
        auto f = split(l, L'\t');
        if (f.size() < 11) continue;
        Run r;
        r.when = wcstoull(f[0].c_str(), nullptr, 10); r.label = f[1];
        r.seconds = to_num(f[2]); r.frames = _wtoi(f[3].c_str()); r.avg_fps = to_num(f[4]); r.low1 = to_num(f[5]); r.low01 = to_num(f[6]);
        r.stutters = _wtoi(f[7].c_str()); r.freezes = _wtoi(f[8].c_str()); r.stutter_pct = to_num(f[9]); r.worst_ms = to_num(f[10]);
        v.push_back(r);
    }
    return v;
}
bool save_run(const Game& g, const Run& r) {
    if (str raw; is_file(runs_file(g)) && !read_file(runs_file(g), raw)) return false;
    auto v = load_runs(g);
    v.push_back(r);
    if (v.size() > 20) v.erase(v.begin(), v.end() - 20);
    wstr o;
    for (auto& x : v)
        o += fmt(L"%llu\t", x.when) + replace_all(x.label, L"\t", L" ") +
             fmt(L"\t%.2f\t%d\t%.2f\t%.2f\t%.2f\t%d\t%d\t%.3f\t%.2f\r\n", x.seconds, x.frames, x.avg_fps, x.low1, x.low01, x.stutters, x.freezes, x.stutter_pct, x.worst_ms);
    mkdirs(parent_of(runs_file(g)));
    bool ok = write_file(runs_file(g), encode_text(o, ENC_UTF8BOM));
    settings_changed();
    return ok;
}
void clear_runs(const Game& g) { delete_file(runs_file(g)); settings_changed(); }
wstr run_compare(const std::vector<Run>& runs, int* better) {
    if (better) *better = 0;
    if (runs.size() < 2) return wstr();
    const Run& a = runs.back();
    const Run* b = nullptr;
    for (int i = (int)runs.size() - 2; i >= 0 && !b; --i) if (runs[i].label != a.label) b = &runs[i];
    if (!b) b = &runs[runs.size() - 2];
    double spm_a = a.seconds > 0 ? a.stutters * 60 / a.seconds : 0, spm_b = b->seconds > 0 ? b->stutters * 60 / b->seconds : 0;
    long d = std::lround(spm_b) - std::lround(spm_a);
    wstr st = d == 0 ? wstr(L"the same number of stutters") : fmt(L"%ld %s stutter%s a minute", labs(d), d > 0 ? L"fewer" : L"more", labs(d) == 1 ? L"" : L"s");
    wstr low;
    if (b->low1 > 0) {
        double p = (a.low1 - b->low1) / b->low1 * 100;
        low = fabs(p) < 3 ? wstr(L"slowest 1% of frames about the same") : fmt(L"slowest 1%% of frames %d%% %s", (int)std::lround(fabs(p)), p > 0 ? L"faster" : L"slower");
    }
    if (better) *better = d > 0 ? 1 : d < 0 ? -1 : 0;
    return L"Compared with " + b->label + L": " + st + (low.empty() ? L"" : L", " + low) + L".";
}
