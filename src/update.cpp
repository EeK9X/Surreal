// Surreal: update check and install (the button in the sidebar, and Settings > About > Check at startup).
//
// Checks when the user clicks, and at most once a day about 10 seconds after a start, unless that is switched off. Only a
// click downloads or installs. Reads latest.json and the portable zip from
// the `builds` branch of Surreal's own GitHub repository (SURREAL_REPO) through the contents API, with WinHTTP.
// The repository is public, so no sign-in or token is needed. The API allows 60 requests an hour per internet address;
// once it says that limit is reached, the same file comes from raw.githubusercontent.com (up to 5 minutes behind).
//
// Install: download into Data\update, check the SHA-256 from latest.json, unpack with Windows' tar.exe, back up
// the settings to Data\settings.pre-update, rename each current file to <name>.old.<ext> (works while Surreal runs),
// move the new files in. The caller starts the new Surreal.exe with /updated and closes; the new copy removes the
// .old files. Any failure puts the old files back.
#include "surreal.h"
#include <algorithm>
#include <cwctype>

static wstr update_ini() { return g_data_dir + L"update.ini"; }
static wstr staging() { return g_data_dir + L"update\\"; }
static wstr swapped_list() { return staging() + L"swapped.txt"; }

// ---------------------------------------------------------------- versions and latest.json
static bool parse_version(const wstr& v, int out[3]) {
    out[0] = out[1] = out[2] = 0;
    wstr t = trim(v);
    if (!t.empty() && (t[0] == L'v' || t[0] == L'V')) t = t.substr(1);
    auto p = split(t, L'.');
    if (p.empty() || p.size() > 3) return false;
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i].empty() || p[i].size() > 6) return false;
        for (wchar_t c : p[i]) if (!iswdigit(c)) return false;
        out[i] = _wtoi(p[i].c_str());
    }
    return true;
}
int compare_versions(const wstr& a, const wstr& b) {
    int x[3], y[3];
    parse_version(a, x); parse_version(b, y);
    for (int i = 0; i < 3; ++i) if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}
// Only "Surreal-<version>-portable.zip": a plain file name, never a path.
static bool safe_zip_name(const wstr& z, const wstr& version) { return z == L"Surreal-" + version + L"-portable.zip"; }
static bool is_hex64(const wstr& h) { if (h.size() != 64) return false; for (wchar_t c : h) if (!iswxdigit(c)) return false; return true; }

bool parse_latest_json(const str& text, UpdateInfo& out, wstr& err) {
    Json j;
    if (!json_parse(text, j) || j.type != Json::OBJ) { err = L"The update information on GitHub couldn't be read."; return false; }
    int v[3];
    out.version = trim(widen(j.text("version")));
    out.notes = widen(j.text("notes"));
    out.zip = trim(widen(j.text("zip")));
    out.sha256 = lower(trim(widen(j.text("sha256"))));
    if (out.version.empty() || !parse_version(out.version, v)) { err = L"The update information on GitHub has no valid version."; return false; }
    if (!safe_zip_name(out.zip, out.version)) { err = L"The update information on GitHub names an unexpected file, so Surreal won't use it."; return false; }
    if (!is_hex64(out.sha256)) { err = L"The update information on GitHub has no valid checksum, so Surreal won't use it."; return false; }
    return true;
}

// Older versions kept an encrypted access token for the private repository in Data\update.ini. It isn't needed
// any more: remove it (and the file, if nothing else is in it).
void update_forget_token() {
    wstr f = update_ini();
    if (!is_file(f)) return;
    if (ini_read(f, L"Update", L"TokenEnc").empty() && ini_read(f, L"Update", L"Token").empty()) return;
    ini_write(f, L"Update", L"Token", nullptr);
    ini_write(f, L"Update", L"TokenEnc", nullptr);
    if (ini_keys(f, L"Update").empty()) delete_file(f);
    log_line(L"Removed the old update access token");
}

// ---------------------------------------------------------------- GitHub
// Tests point this at a local server; only a loopback address is accepted. Empty: the real GitHub.
static wstr test_base() {
    wstr t = env(L"SURREAL_TEST_UPDATE_BASE");
    if (!starts_with_i(t, L"http://127.0.0.1:")) return L"";
    return t.back() == L'/' ? t : t + L"/";
}
static wstr api_url(const wstr& name) {
    wstr t = test_base();
    return (t.empty() ? wstr(L"https://api.github.com/repos/") + SURREAL_REPO + L"/" : t) + L"contents/" + name + L"?ref=builds";
}
static wstr plain_url(const wstr& name) {
    wstr t = test_base();
    return t.empty() ? wstr(L"https://raw.githubusercontent.com/") + SURREAL_REPO + L"/builds/" + name : t + L"plain/" + name;
}
using Progress = std::function<void(unsigned long long, unsigned long long)>;
// One GET. A redirect to GitHub's file host is followed (https only).
static int get_file(const wstr& url, const wchar_t* headers, str* body, const wstr& to_file, const Progress& progress, bool quick) {
    const unsigned long long limit = body ? (1ull << 20) : (200ull << 20);   // latest.json: 1 MB; the zip: 200 MB
    HttpOpts o;
    o.follow = false; o.timeouts = true; o.quick = quick; o.max_bytes = limit;
    wstr loc; o.location = &loc;
    o.headers = headers;
    if (body) body->clear();
    int st = http_request(url, o, body, to_file, progress);
    for (int hop = 0; hop < 3 && (st == 301 || st == 302 || st == 303 || st == 307 || st == 308) && !loc.empty(); ++hop) {
        HttpOpts p; p.follow = false; p.timeouts = true; p.quick = quick; p.max_bytes = limit; p.headers = L"Accept: application/octet-stream\r\n";
        wstr next = loc; loc.clear(); p.location = &loc;
        if (!starts_with_i(next, L"https://") && !(!test_base().empty() && starts_with_i(next, L"http://127.0.0.1:"))) return 0;
        if (body) body->clear();
        st = http_request(next, p, body, to_file, progress);
    }
    return st;
}
static bool github_limited(int st) { return st == 403 || st == 429; }
// A file on the builds branch, raw. The API comes first because it always has the newest file; the plain address is
// asked only at the API's limit. When that gives no answer either, the limit is the reason to show. A check and a
// download each read one file, so neither asks the API again after it said no.
static int get_builds_file(const wstr& name, str* body, const wstr& to_file, const Progress& progress, bool quick = false) {
    int st = get_file(api_url(name), L"Accept: application/vnd.github.raw+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n", body, to_file, progress, quick);
    if (!github_limited(st) || g_http_cancel) return st;
    log_line(fmt(L"Update: GitHub's API limit reached (HTTP %d), using the plain address", st));
    int plain = get_file(plain_url(name), L"", body, to_file, progress, quick);
    return plain ? plain : st;
}
static wstr problem(int st, const wchar_t* what) {
    if (st == 0) return L"Surreal couldn't reach GitHub. Check the internet connection and try again.";
    if (github_limited(st)) return L"GitHub is limiting requests right now. Try again in an hour.";
    if (st == 404) return wstr(L"No ") + what + L" was found on GitHub. No build may be published yet.";
    return fmt(L"GitHub answered with error %d.", st);
}

// Data\update.ini, [Update]: when GitHub last answered, and the newer version it named, so the button still shows it after a restart.
bool update_check_due() {
    unsigned long long last = _wcstoui64(ini_read(update_ini(), L"Update", L"LastCheck", L"0").c_str(), nullptr, 10), now = now_ft();
    return last > now || now - last >= 24ull * 3600 * 10000000;   // a time ahead of now: the clock was wrong
}
wstr update_known() {
    wstr v = ini_read(update_ini(), L"Update", L"Newer"); int n[3];
    return parse_version(v, n) && compare_versions(v, SURREAL_VERSION) > 0 ? v : wstr();
}
static void note_time() {
    if (!is_dir(g_data_dir)) return;   // uninstalled meanwhile
    wstr t = fmt(L"%llu", now_ft());
    ini_write(update_ini(), L"Update", L"LastCheck", &t);
}
static void note_newer(const wstr& newer) {
    if (is_dir(g_data_dir)) ini_write(update_ini(), L"Update", L"Newer", newer.empty() ? nullptr : &newer);
}

UpdateCheck update_check(bool quick) {
    UpdateCheck r;
    str body;
    int st = get_builds_file(L"latest.json", &body, L"", nullptr, quick);
    if (st) note_time();   // an error from GitHub is an answer too: the next start doesn't ask again
    if (st != 200) { r.message = problem(st, L"update information"); log_line(fmt(L"Update check: HTTP %d", st)); return r; }
    if (!parse_latest_json(body, r.info, r.message)) return r;
    r.state = compare_versions(r.info.version, SURREAL_VERSION) > 0 ? UpdateCheck::NEWER : UpdateCheck::UP_TO_DATE;
    note_newer(r.state == UpdateCheck::NEWER ? r.info.version : wstr());
    log_line(L"Update check: newest " + r.info.version + L", running " SURREAL_VERSION);
    return r;
}

// ---------------------------------------------------------------- install
// "Surreal.exe" -> "Surreal.old.exe" (and .failed for a roll-back's leftovers)
static wstr renamed(const wstr& file, const wchar_t* tag) {
    size_t dot = file.find_last_of(L'.'), slash = file.find_last_of(L'\\');
    if (dot == wstr::npos || (slash != wstr::npos && dot < slash)) return file + tag;
    return file.substr(0, dot) + tag + file.substr(dot);
}
static wstr old_name(const wstr& file) { return renamed(file, L".old"); }
static wstr failed_name(const wstr& file) { return renamed(file, L".failed"); }
// Surreal.exe and the text files that come with it can sit in a folder with other programs' files (someone unzipped into Downloads).
// A README or license file there is Surreal's only when it says so; anything else is never replaced or deleted.
static const wchar_t* DOCS[] = { L"README.txt", L"LICENSE.txt", L"THIRD-PARTY-NOTICES.txt" };
static bool someone_elses(const wstr& path) {
    str raw;
    return is_file(path) && (!read_file(path, raw) || (raw.find("Surreal") > 200 && raw.find("GNU GENERAL PUBLIC LICENSE") > 200));   // how each of them starts
}
static bool move_file(const wstr& from, const wstr& to) { return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_COPY_ALLOWED | MOVEFILE_WRITE_THROUGH) != 0; }

// One install at a time, across processes; a second Surreal started meanwhile leaves the update folder alone.
static const wchar_t* MUTEX = L"Local\\SurrealUpdateInstall";
struct InstallLock {
    HANDLE h = nullptr; bool owned = false;
    InstallLock() { h = CreateMutexW(nullptr, FALSE, MUTEX); if (h) { DWORD w = WaitForSingleObject(h, 0); owned = w == WAIT_OBJECT_0 || w == WAIT_ABANDONED; } }
    ~InstallLock() { if (owned) ReleaseMutex(h); if (h) CloseHandle(h); }
};

// Only Surreal's own files: another program in the same folder can have a Data\update too. The list of swapped files goes first,
// so a swap that's done can't look interrupted.
static const wchar_t* FRESH = L"surreal-new";
static void clear_staging() {
    wstr d = staging(), old = d + L"new\\";
    if (!delete_file(swapped_list())) return;
    delete_file(d + L"version.txt");
    for (auto& f : list_dir(d, L"Surreal-*")) if (wild(L"*-portable.zip", f.c_str()) || wild(L"*-portable.zip.part", f.c_str())) delete_file(d + f);
    delete_tree(d + FRESH);
    if (is_file(old + L"Surreal.exe") || is_file(old + L"Surreal\\Surreal.exe")) delete_tree(no_slash(old));   // up to 1.8.6
    else RemoveDirectoryW(no_slash(old).c_str());
    RemoveDirectoryW(no_slash(d).c_str());
}
static wstr pre_update() { return g_data_dir + L"settings.pre-update\\"; }
static void clear_pre_update() {
    wstr d = pre_update();
    for (auto& f : game_files_in(d)) delete_file(d + L"Games\\" + f);
    delete_file(d + L"Surreal.ini");
    for (auto& p : { d + L"Games", no_slash(d) }) RemoveDirectoryW(p.c_str());
}
void update_delete_files() { clear_staging(); clear_pre_update(); delete_file(update_ini()); }
static void backup_settings() {
    wstr dst = pre_update();
    clear_pre_update();
    mkdirs(dst + L"Games");
    copy_file(app_ini(), dst + L"Surreal.ini");
    for (auto& f : game_files_in(g_data_dir)) copy_file(g_data_dir + L"Games\\" + f, dst + L"Games\\" + f);
}
static wstr version_of(const wstr& exe) {
    auto p = split(file_version(exe), L'.');   // "1.3.0.0"
    return p.size() >= 3 ? p[0] + L"." + p[1] + L"." + p[2] : wstr();
}

bool update_install(const UpdateInfo& info, wstr& err, const std::function<void(const wstr&, double)>& progress) {
    if (!safe_zip_name(info.zip, info.version) || !is_hex64(info.sha256)) { err = L"The update information is incomplete, so Surreal won't use it."; return false; }
    InstallLock lock;
    if (!lock.owned) { err = L"Another Surreal window is installing an update."; return false; }
    wstr st_dir = staging(), zip = st_dir + info.zip, fresh = st_dir + FRESH + L"\\";
    clear_staging();
    if (!mkdirs(fresh)) { err = L"Surreal couldn't create its update folder in " + g_data_dir + L"."; return false; }
    auto give_up = [&](const wstr& e) { clear_staging(); err = e; return false; };
    // 1. Download.
    if (progress) progress(L"Downloading", 0);
    int st = get_builds_file(info.zip, nullptr, zip, [&](unsigned long long got, unsigned long long total) {
        if (progress) progress(total ? fmt(L"Downloading  \x00B7  %.1f of %.1f MB", got / 1048576.0, total / 1048576.0) : fmt(L"Downloading  \x00B7  %.1f MB", got / 1048576.0),
                               total ? 0.8 * got / (double)total : -1);
    });
    if (g_http_cancel) return give_up(L"Canceled.");
    // Each publish replaces the zip, so a missing one means the offer was already out of date.
    if (st == 404) return give_up(L"A newer version has just replaced this one. Check for updates again in 5 minutes.");
    if (st != 200 || !is_file(zip)) return give_up(problem(st, L"portable zip"));
    // 2. Verify.
    if (progress) progress(L"Checking the download", 0.82);
    str hex;
    if (!sha256_file(zip, hex) || widen(lowera(hex)) != info.sha256) {
        log_line(L"Update refused: SHA-256 mismatch for " + info.zip);
        return give_up(L"The download doesn't match its published SHA-256 checksum, so it wasn't installed. Nothing was changed.");
    }
    // 3. Unpack and check that it is Surreal of the promised version.
    if (progress) progress(L"Unpacking", 0.86);
    if (wstr said; !unpack_zip(zip, fresh, said)) return give_up(L"The update couldn't be unpacked. Windows' tar.exe and PowerShell both failed.");
    wstr src = is_file(fresh + L"Surreal.exe") ? fresh : is_file(fresh + L"Surreal\\Surreal.exe") ? fresh + L"Surreal\\" : wstr();
    if (src.empty()) return give_up(L"The update has no Surreal.exe, so it wasn't installed.");
    wstr fv = version_of(src + L"Surreal.exe");
    if (fv.empty() || compare_versions(fv, info.version) != 0)
        return give_up(L"The downloaded Surreal.exe is version " + (fv.empty() ? wstr(L"unknown") : fv) + L", not " + info.version + L", so it wasn't installed.");
    // Only plain files at the top of the package are installed (never a Data folder). Surreal.exe goes last.
    std::vector<wstr> files;
    for (auto& f : list_dir(src, L"*", false, true)) if (!ieq(f, L"Surreal.exe")) files.push_back(f);
    files.erase(std::remove_if(files.begin(), files.end(), [](const wstr& f) { return someone_elses(g_app_dir + f) || someone_elses(g_app_dir + old_name(f)); }), files.end());
    files.push_back(L"Surreal.exe");
    if (g_http_cancel) return give_up(L"Canceled.");
    // 4. Back up the settings. From here on the install can't be canceled.
    if (progress) progress(L"Backing up your settings", 0.9);
    backup_settings();
    // 5. Swap. Each step is written down before it happens, so an interrupted swap can be undone at the next start.
    if (progress) progress(L"Installing", 0.95);
    wstr list;
    for (auto& name : files) {
        wstr target = g_app_dir + name, old = old_name(target);
        delete_file(old);
        bool had_file = is_file(target);
        list += name + (had_file ? L"|old\r\n" : L"|new\r\n");
        if (!write_file(swapped_list(), encode_text(list, ENC_UTF8BOM))) { err = L"Surreal couldn't write in its Data folder."; update_rollback(); return false; }
        if (had_file && !MoveFileExW(target.c_str(), old.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            err = L"Surreal couldn't replace " + name + L". Is its folder read-only?";
            update_rollback();
            return false;
        }
        if (!move_file(src + name, target)) { err = L"Surreal couldn't install " + name + L"."; update_rollback(); return false; }
    }
    write_file(staging() + L"version.txt", narrow(info.version));   // the swap is complete
    delete_file(zip);
    delete_tree(no_slash(fresh));
    log_line(L"Update installed: " + info.version + L" (was " SURREAL_VERSION L")");
    return true;
}

static std::vector<std::pair<wstr, bool>> read_swapped() {
    std::vector<std::pair<wstr, bool>> v; str raw;
    if (!read_file(swapped_list(), raw)) return v;
    int enc; wstr w = decode_text(raw, &enc);
    for (auto& l : split(replace_all(w, L"\r", L""), L'\n')) {
        size_t bar = l.find(L'|');
        if (bar == wstr::npos) continue;
        wstr name = l.substr(0, bar);
        if (name.empty() || name.find(L'\\') != wstr::npos || name.find(L'/') != wstr::npos || name.find(L"..") != wstr::npos || name.find(L':') != wstr::npos) continue;
        v.push_back({ name, l.substr(bar + 1) == L"old" });
    }
    return v;
}
void update_rollback() {
    auto v = read_swapped();
    for (auto it = v.rbegin(); it != v.rend(); ++it) {
        wstr target = g_app_dir + it->first, old = old_name(target);
        if (it->second) {
            if (!is_file(old)) continue;                                  // never renamed: the original is still in place
            if (is_file(target)) move_file(target, failed_name(target));  // the new file (renaming works even while it runs)
            move_file(old, target);
        } else if (is_file(target)) move_file(target, failed_name(target));
        delete_file(failed_name(target));                                 // fails only while it still runs: removed at the next start
    }
    clear_staging();
    log_line(L"Update rolled back");
}
static wstr started_event(DWORD pid) { return fmt(L"Local\\SurrealUpdated-%lu", pid); }
bool update_start_new(wstr& err) {
    wstr exe = g_app_dir + L"Surreal.exe";
    DWORD me = GetCurrentProcessId();
    HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, started_event(me).c_str());
    wstr cmd = L"\"" + exe + L"\" /updated " + fmt(L"%lu", me);
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    std::vector<wchar_t> cl(cmd.begin(), cmd.end()); cl.push_back(0);
    bool ok = CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, FALSE, 0, nullptr, g_app_dir.c_str(), &si, &pi) != 0;
    if (ok) {
        // The new version says it is up by setting the event once its window shows. Exiting or hanging instead means it's broken.
        HANDLE waits[2] = { ev, pi.hProcess };
        DWORD w = ev ? WaitForMultipleObjects(2, waits, FALSE, 30000) : WAIT_OBJECT_0;
        ok = w == WAIT_OBJECT_0;
        if (!ok) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 5000); }
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    }
    if (ev) CloseHandle(ev);
    if (!ok) {
        update_rollback();
        err = L"The new version didn't start properly, so Surreal put " SURREAL_VERSION L" back.";
        log_line(L"Update: new version failed to start, rolled back");
        return false;
    }
    return true;
}
DWORD update_started_by(int argc, wchar_t** argv) { return argc >= 3 && !wcscmp(argv[1], L"/updated") ? wcstoul(argv[2], nullptr, 10) : 0; }
void update_signal_started(DWORD old_pid) {
    if (HANDLE ev = OpenEventW(EVENT_MODIFY_STATE, FALSE, started_event(old_pid).c_str())) { SetEvent(ev); CloseHandle(ev); }
}
void update_wait_for(DWORD old_pid) {
    if (HANDLE h = old_pid ? OpenProcess(SYNCHRONIZE, FALSE, old_pid) : nullptr) { WaitForSingleObject(h, 60000); CloseHandle(h); }
}
wstr update_finish() {
    if (!is_file(swapped_list())) {
        for (auto& f : update_leftovers()) if (is_file(f)) delete_file(f);   // .failed files from a roll-back
        return wstr();
    }
    InstallLock lock;
    if (!lock.owned) return wstr();   // another Surreal is installing right now
    str ver;
    if (!read_file(staging() + L"version.txt", ver)) { update_rollback(); return wstr(); }   // the swap was interrupted: undo it
    bool left = false;
    for (auto& [name, had] : read_swapped()) {
        wstr old = old_name(g_app_dir + name);
        if (had && is_file(old) && !delete_file(old)) left = true;   // still in use: next start
    }
    if (!left) clear_staging();
    return trim(widen(ver));
}
// Files an update may leave behind, for uninstall and clean-up.
std::vector<wstr> update_leftovers() {
    std::vector<wstr> v = { g_app_dir + old_name(L"Surreal.exe"), g_app_dir + failed_name(L"Surreal.exe") };
    for (auto f : DOCS) for (auto& p : { g_app_dir + old_name(f), g_app_dir + failed_name(f) }) if (is_file(p) && !someone_elses(p)) v.push_back(p);
    return v;
}
std::vector<wstr> surreal_docs() {
    std::vector<wstr> v;
    for (auto f : DOCS) if (is_file(g_app_dir + f) && !someone_elses(g_app_dir + f)) v.push_back(g_app_dir + f);
    return v;
}
