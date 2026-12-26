// Surreal: engines other than Unreal.
//
//  * Unity: <Game>_Data\boot.config (key=value, read by the player at startup) and the player's documented
//    command-line options, which reach the game when Surreal starts it. Verified from the game's Player.log.
//  * Frostbite: user.cfg next to the game (console lines "Name Value", read at startup by Frostbite games that
//    still honour it). Dead Space also gets Ishimura Patch's ishimurapatch.ini when that mod is installed.
//  * RE Engine and other games: nothing is written; Surreal measures stutter and points to tools.
//
// Surreal never adds comment markers to these files (the engines' parsers aren't documented). Instead every line it
// changes is recorded in Data\Games\<id>.orig.txt with the original line, so Apply can be undone exactly.
#include "surreal.h"
#include <algorithm>
#include <cwctype>

const wchar_t* engine_label(int e) {
    switch (e) { case E_UNREAL: return L"Unreal Engine"; case E_UNITY: return L"Unity"; case E_FROSTBITE: return L"Frostbite"; case E_RE: return L"RE Engine"; }
    return L"Other games";
}
wstr Game::engine_name() const {
    switch (engine) {
    case E_UNREAL: return L"Unreal Engine " + ver_text();
    case E_UNITY: {
        if (eng_text.empty()) return L"Unity";
        auto p = split(eng_text, L'.');
        return p.size() >= 2 ? L"Unity " + p[0] + L"." + p[1] : L"Unity " + eng_text;
    }
    case E_FROSTBITE: return L"Frostbite";
    case E_RE: return L"RE Engine";
    }
    return L"Other engine";
}
bool scs_supports(const Game& g) { return g.engine == E_UNREAL || g.engine == E_UNITY || g.engine == E_RE; }

// ---------------------------------------------------------------- detection
static bool skip_name(const wstr& n) {
    static const wchar_t* bad[] = { L"*Uninstall*", L"unins*", L"*Launcher*", L"*Redist*", L"vc_redist*", L"dxsetup*", L"*CrashHandler*", L"*CrashReport*",
        L"*Setup*", L"UnityCrashHandler*", L"EAAntiCheat*", L"EasyAntiCheat*", L"BEService*", L"*Installer*", L"Cleanup*", L"Touchup*", L"*Benchmark*",
        L"*Helper*", L"*Updater*", L"*Bootstrap*", L"dotNetFx*", L"*Config*", L"*Settings*", L"*Trial*", L"*Server*" };
    for (auto b : bad) if (wild(b, n.c_str())) return true;
    return false;
}
static wstr largest_exe(const wstr& dir) {
    wstr best; unsigned long long bs = 0;
    for (auto& e : list_dir(dir, L"*.exe")) {
        if (skip_name(e)) continue;
        unsigned long long s = file_size(join(dir, e));
        if (s > bs) { bs = s; best = join(dir, e); }
    }
    return best;
}
// The first n bytes of a file that may still be open in the game; from_end: the last n.
static str read_part(const wstr& p, size_t n, bool from_end = false) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return str();
    LARGE_INTEGER size = {}, at = {}; GetFileSizeEx(h, &size);
    n = (size_t)std::min(size.QuadPart, (long long)n);
    if (from_end) { at.QuadPart = size.QuadPart - (long long)n; SetFilePointerEx(h, at, nullptr, FILE_BEGIN); }
    str b(n, '\0'); DWORD got = 0;
    if (n && !ReadFile(h, &b[0], (DWORD)n, &got, nullptr)) got = 0;
    CloseHandle(h);
    b.resize(got);
    return b;
}
// "2022.3.20f1" / "5.6.7p4" / "6000.0.23f1" inside the first bytes of a Unity data file.
static str find_unity_version(const str& b) {
    for (size_t i = 0; i + 6 < b.size(); ++i) {
        if (!isdigit((unsigned char)b[i]) || (i > 0 && (isdigit((unsigned char)b[i - 1]) || b[i - 1] == '.'))) continue;
        size_t j = i; int parts = 0; bool ok = true;
        for (; parts < 3 && ok; ++parts) {
            size_t s = j;
            while (j < b.size() && isdigit((unsigned char)b[j])) ++j;
            if (j == s || j - s > 4) { ok = false; break; }
            if (parts < 2) { if (j < b.size() && b[j] == '.') ++j; else { ok = false; break; } }
        }
        if (!ok || parts < 3) continue;
        if (j < b.size() && strchr("abfpx", b[j])) {
            size_t s = ++j;
            while (j < b.size() && isdigit((unsigned char)b[j])) ++j;
            if (j == s) continue;
        } else continue;
        str v = b.substr(i, j - i);
        int major = atoi(v.c_str());
        if ((major >= 3 && major <= 5) || (major >= 2017 && major <= 2030) || (major >= 6000 && major <= 7100)) return v;
    }
    return str();
}
static void unity_version(Game& g) {
    for (const wchar_t* f : { L"globalgamemanagers", L"data.unity3d", L"mainData", L"level0" }) {
        str v = find_unity_version(read_part(g.data_dir + f, 4096));
        if (!v.empty()) { g.eng_text = widen(v); break; }
    }
    if (g.eng_text.empty()) {
        wstr fv = file_version(g.bin_dir + L"UnityPlayer.dll");
        auto p = split(fv, L'.');
        if (p.size() >= 3 && _wtoi(p[0].c_str()) > 0) g.eng_text = p[0] + L"." + p[1] + L"." + p[2];
    }
    auto p = split(g.eng_text, L'.');
    if (p.size() >= 2) g.eng_ver = _wtoi(p[0].c_str()) * 100 + _wtoi(p[1].c_str());
}
static bool unity_in(Game& g, const wstr& dir) {
    for (auto& d : list_dir(dir, L"*_Data", true, false)) {
        wstr name = d.substr(0, d.size() - 5);
        wstr exe = join(dir, name + L".exe");
        if (!is_file(exe) || contains_i(name, L"server")) continue;   // a dedicated server next to the game isn't the game
        wstr dd = with_slash(join(dir, d));
        bool unity = is_file(join(dir, L"UnityPlayer.dll")) || is_file(dd + L"globalgamemanagers") || is_file(dd + L"data.unity3d") || is_file(dd + L"mainData")
                     || is_dir(dd + L"Managed") || is_dir(dd + L"il2cpp_data");
        if (!unity) continue;
        g.engine = E_UNITY;
        g.exe = exe; g.bin_dir = with_slash(dir); g.data_dir = dd;
        g.il2cpp = is_file(join(dir, L"GameAssembly.dll"));
        unity_version(g);
        return true;
    }
    return false;
}
static bool frostbite_in(const wstr& dir) {
    for (const wchar_t* base : { L"Data", L"Patch" }) {
        wstr d = join(dir, base);
        if (is_file(join(d, L"initfs_Win32")) || is_file(join(d, L"initfs_win32"))) return true;
        if (is_file(join(d, L"layout.toc")) && (is_dir(join(d, L"Win32")) || is_file(join(d, L"cas.cat")))) return true;
    }
    return false;
}
void other_engine_fill(Game& g) {
    if (g.bin_dir.empty()) g.bin_dir = with_slash(parent_of(g.exe));
    g.project.clear(); g.platform.clear(); g.saved_dir.clear();
    g.ue_major = g.ue_minor = 0; g.ver_guessed = false; g.ver_source.clear();
    g.config_dir = g.engine == E_UNITY ? g.data_dir : g.install_dir;
    g.config_confirmed = true;
    g.anticheat = detect_anticheat(g.install_dir, g.bin_dir);
}
bool detect_other_engine(Game& g, const wstr& root) {
    wstr r = no_slash(root);
    if (!is_dir(r)) return false;
    g.install_dir = with_slash(r);
    std::vector<wstr> dirs = { r };
    for (auto& s : list_dir(r, L"*", true, false)) {
        if (s[0] == L'.' || ieq(s, L"_CommonRedist") || ieq(s, L"Redist") || ieq(s, L"__Installer") || ieq(s, L"EasyAntiCheat") || wild(L"*_Data", s.c_str())) continue;
        dirs.push_back(join(r, s));
    }
    for (auto& d : dirs) if (unity_in(g, d)) { other_engine_fill(g); return true; }
    for (auto& d : dirs) {
        int e = frostbite_in(d) ? E_FROSTBITE : is_file(join(d, L"re_chunk_000.pak")) ? E_RE : -1;
        if (e < 0) continue;
        wstr exe = largest_exe(d);
        if (exe.empty()) continue;
        g.engine = e; g.exe = exe; g.bin_dir = with_slash(d);
        other_engine_fill(g);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- display
int refresh_rate() {
    wstr t = env(L"SURREAL_TEST_HZ");
    if (!t.empty()) return _wtoi(t.c_str());
    DEVMODEW dm = {}; dm.dmSize = sizeof(dm);
    if (EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &dm) && dm.dmDisplayFrequency > 1) return (int)dm.dmDisplayFrequency;
    return 60;
}

// ---------------------------------------------------------------- launch options
wstr launch_args_for(const Selection& s, const std::vector<Entry>& entries) {
    wstr a;
    for (auto& e : entries) if (ieq(e.file, L"Args")) { if (!a.empty()) a += L" "; a += e.key; if (!e.value.empty()) a += L" " + e.value; }
    if (!s.launch_args.empty()) { if (!a.empty()) a += L" "; a += s.launch_args; }
    return a;
}

static const wchar_t* NO_RECORD = L"Surreal couldn't save its record of the original lines, so it stopped. Is the disk full?";

// ---------------------------------------------------------------- Ishimura Patch
bool ishimura_game(const Game& g) { return g.engine == E_FROSTBITE && ieq(file_part(g.exe), L"Dead Space.exe"); }
Ishimura ishimura_state(const Game& g) {
    Ishimura s;
    if (g.engine != E_FROSTBITE) return s;
    wstr d = g.bin_dir.empty() ? g.install_dir : g.bin_dir;
    s.asi = d + L"ishimurapatch.asi";
    if (!is_file(s.asi)) { s.asi.clear(); return s; }
    s.installed = true;
    if (is_file(d + L"ishimurapatch.ini")) s.ini = d + L"ishimurapatch.ini";
    if (is_file(d + L"winmm.dll")) s.loader = L"winmm.dll";
    else if (is_file(d + L"dinput8.dll")) s.loader = L"dinput8.dll";
    wstr log = d + L"ishimurapatch.log";
    if (is_file(log)) {
        s.log = log; s.log_time = file_time(log);
        s.ran = s.log_time >= file_time(s.asi);
        str raw = read_part(log, 4u << 20, true);   // the newest part is enough to count hitches
        if (!raw.empty()) {
            for (auto& l : split_lines(raw)) {
                str u = l; for (auto& c : u) c = (char)toupper((unsigned char)c);
                if (u.find("HITCH") != str::npos) ++s.hitches;
            }
        }
    }
    return s;
}
bool ishimura_installed_cached(const Game& g) {
    static wstr id; static ULONGLONG at = 0; static bool v = false;
    ULONGLONG now = GetTickCount64();
    if (id != g.id || now - at > 2000) { id = g.id; at = now; wstr d = g.bin_dir.empty() ? g.install_dir : g.bin_dir; v = g.engine == E_FROSTBITE && is_file(d + L"ishimurapatch.asi"); }
    return v;
}
bool ishimura_switch_loader(const Game& g, wstr& err) {
    if (game_running(g)) { err = L"Close the game first."; return false; }
    Ishimura s = ishimura_state(g);
    if (!s.installed) { err = L"Ishimura Patch isn't installed."; return false; }
    wstr d = g.bin_dir, gf = game_file(g, L".ini"), one = L"1";
    bool switched = ini_read(gf, L"Ishimura", L"Switched") == L"1";
    if (s.loader == L"winmm.dll" && !is_file(d + L"dinput8.dll")) {
        // Written down first, so uninstall can always rename it back.
        if (!remember_game(g, err)) return false;
        if (!ini_write(gf, L"Ishimura", L"Switched", &one)) { err = NO_RECORD; return false; }
        if (!MoveFileExW((d + L"winmm.dll").c_str(), (d + L"dinput8.dll").c_str(), 0)) {
            ini_write(gf, L"Ishimura", L"Switched", nullptr);
            err = L"Couldn't rename winmm.dll. Is the game folder read-only?"; return false;
        }
        log_line(L"Ishimura Patch: winmm.dll renamed to dinput8.dll in " + d);
        return true;
    }
    if (switched && s.loader == L"dinput8.dll") {
        if (!MoveFileExW((d + L"dinput8.dll").c_str(), (d + L"winmm.dll").c_str(), 0)) { err = L"Couldn't rename dinput8.dll back."; return false; }
        ini_write(gf, L"Ishimura", L"Switched", nullptr);
        log_line(L"Ishimura Patch: dinput8.dll renamed back to winmm.dll in " + d);
        return true;
    }
    err = s.loader.empty() ? L"Ishimura Patch's loader (winmm.dll) isn't in the game folder. Install the patch again from its page."
                           : L"The patch already uses " + s.loader + L", and Surreal didn't rename it, so it leaves it alone.";
    return false;
}

// ---------------------------------------------------------------- RE Engine
bool reframework_installed(const Game& g) {
    wstr d = g.bin_dir.empty() ? g.install_dir : g.bin_dir;
    return is_dir(d + L"reframework") || (is_file(d + L"dinput8.dll") && is_file(d + L"re2_fw_config.txt"));
}
wstr re_shader_cache(const Game& g) {
    wstr d = g.bin_dir.empty() ? g.install_dir : g.bin_dir;
    for (const wchar_t* f : { L"shader.cache2", L"shader.cache" }) if (is_file(d + f)) return d + f;
    return wstr();
}
bool re_rebuild_shader_cache(const Game& g, wstr& err) {
    if (game_running(g)) { err = L"Close the game first."; return false; }
    wstr src = re_shader_cache(g);
    if (src.empty()) { err = L"The game hasn't made a shader cache yet."; return false; }
    wstr dir = backups_dir(g) + L"ShaderCache\\", in = backups_dir(g) + L"ShaderCache.new\\";
    // Move the cache in first; Surreal's copy from an earlier rebuild is replaced only once that worked.
    delete_tree(in);
    mkdirs(in);
    if (!MoveFileExW(src.c_str(), (in + file_part(src)).c_str(), MOVEFILE_COPY_ALLOWED)) { delete_tree(in); err = L"Couldn't move " + src + L". Is it in use?"; return false; }
    write_file(in + L"where.txt", narrow(src));
    delete_tree(dir);
    if (!MoveFileExW(no_slash(in).c_str(), no_slash(dir).c_str(), 0)) { err = L"Moved the cache, but couldn't file it in Surreal's backups: it's in " + in; return false; }
    log_line(L"Shader cache moved to backups: " + src);
    return true;
}

// ---------------------------------------------------------------- files Surreal changes
wstr other_file_path(const Game& g, const wstr& file) {
    if (ieq(file, L"Boot")) return g.data_dir.empty() ? wstr() : g.data_dir + L"boot.config";
    if (ieq(file, L"UserCfg")) return g.engine == E_FROSTBITE ? g.bin_dir + L"user.cfg" : wstr();
    if (ieq(file, L"Ishimura")) return g.engine == E_FROSTBITE && is_file(g.bin_dir + L"ishimurapatch.asi") ? g.bin_dir + L"ishimurapatch.ini" : wstr();   // no log read: called while drawing
    return wstr();
}
std::vector<std::pair<wstr, wstr>> backup_files(const Game& g) {
    std::vector<std::pair<wstr, wstr>> v;
    if (g.unreal()) {
        for (const wchar_t* f : { L"Engine", L"Game", L"Input", L"Scalability", L"DeviceProfiles" }) v.push_back({ wstr(f) + L".ini", config_file(g, f) });
        return v;
    }
    for (const wchar_t* f : { L"Boot", L"UserCfg", L"Ishimura" }) { wstr p = other_file_path(g, f); if (!p.empty()) v.push_back({ file_part(p), p }); }
    return v;
}

static bool save_text(const wstr& path, const str& raw) {   // a read-only file stays read-only
    bool ro = is_readonly(path);
    bool ok = is_dir(parent_of(path)) && write_file(path, raw);
    if (ro) set_readonly(path, true);
    return ok;
}
// Why a file in the game folder couldn't be written, in words the player can act on.
static wstr write_failed(const Game& g, const wstr& path) {
    if (g.store == ST_XBOX || contains_i(path, L"\\WindowsApps\\"))
        return L"Couldn't write " + path + L". Xbox app games are locked by Windows, so Surreal can't change their files.";
    if (contains_i(path, L"\\Program Files"))
        return L"Couldn't write " + path + L". Games under Program Files need administrator rights: close Surreal, right-click Surreal.exe, choose \"Run as administrator\" and try again.";
    return L"Couldn't write " + path + L". Is the file open in another program, or marked read-only?";
}
// Key of a line in this file's format; empty for comments, headers and blanks.
static wstr line_key(const wstr& file, const wstr& l) {
    wstr t = trim(l);
    if (t.empty() || t[0] == L';' || t[0] == L'#' || starts_with_i(t, L"//") || t[0] == L'[') return wstr();
    size_t e = ieq(file, L"UserCfg") ? t.find_first_of(L" \t=") : t.find(L'=');
    return trim(e == wstr::npos ? t : t.substr(0, e));
}
static wstr format_line(const Entry& e) { return ieq(e.file, L"UserCfg") ? e.key + L" " + e.value : e.key + L"=" + e.value; }
// Index of the last line holding key in section (section "" = the whole file, for files without sections). -1 if none.
// The last one: these files are read top to bottom, so a later duplicate is the one the game uses.
static int find_key(const std::vector<wstr>& lines, const wstr& file, const wstr& section, const wstr& key) {
    wstr cur; int found = -1;
    for (size_t i = 0; i < lines.size(); ++i) {
        wstr t = trim(lines[i]);
        if (!t.empty() && t[0] == L'[' && t.back() == L']') { cur = t.substr(1, t.size() - 2); continue; }
        if (!section.empty() && !ieq(cur, section)) continue;
        if (ieq(line_key(file, lines[i]), key)) found = (int)i;
    }
    return found;
}
static bool starts_section(const wstr& l) { return trim(l)[0] == L'['; }
// The last section with this name: its header and the line after its end. False: there is none.
static bool find_section(const TextFile& t, const wstr& section, size_t& from, size_t& to) {
    bool found = false;
    for (size_t i = 0; i < t.lines.size(); ++i) if (ieq(trim(t.lines[i]), L"[" + section + L"]")) { from = i; found = true; }
    if (found) for (to = from + 1; to < t.lines.size() && !starts_section(t.lines[to]); ) ++to;
    return found;
}
// After the last line with text of the section. True: the section wasn't there, and its header is new too.
static bool insert_in_section(TextFile& t, const wstr& section, const wstr& text) {
    size_t from = 0, to = t.lines.size();
    bool fresh = !section.empty() && !find_section(t, section, from, to);
    while (to > from && trim(t.lines[to - 1]).empty()) --to;
    if (fresh && to) t.insert(to, { L"", L"[" + section + L"]", text });
    else if (fresh) t.insert(to, { L"[" + section + L"]", text });
    else t.insert(to, { text });
    return fresh;
}
// Takes out a section Surreal added, once nothing is left in it.
static bool drop_section(TextFile& t, const wstr& section) {
    size_t from, to;
    if (!find_section(t, section, from, to)) return false;
    for (size_t i = from + 1; i < to; ++i) if (!trim(t.lines[i]).empty()) return false;
    size_t first = from && trim(t.lines[from - 1]).empty() ? from - 1 : from;
    t.lines.erase(t.lines.begin() + first, t.lines.begin() + from + 1);
    return true;
}

// Data\Games\<id>.orig.txt (or .proof.txt), one change per line:
//   file \t section \t key \t kind \t original line \t line Surreal wrote
// kind: A = Surreal added the line, L = Surreal replaced the original line, C = Surreal created the file, S = Surreal added the section's header.
// Tabs and backslashes are escaped (\t, \\).
struct Orig { wstr file, section, key; wchar_t kind = L'A'; wstr line, written; };
static wstr esc(const wstr& s) { wstr o; for (wchar_t c : s) { if (c == L'\\') o += L"\\\\"; else if (c == L'\t') o += L"\\t"; else o += c; } return o; }
static wstr unesc(const wstr& s) {
    wstr o;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == L'\\' && i + 1 < s.size()) { ++i; o += s[i] == L't' ? L'\t' : s[i]; } else o += s[i];
    }
    return o;
}
static std::vector<Orig> load_orig(const wstr& p, wstr* err = nullptr) {   // err: set when the record is there but can't be read
    std::vector<Orig> v; str raw;
    if (!read_file(p, raw)) { if (err && is_file(p)) *err = couldnt_read(p); return v; }
    int enc; wstr w = decode_text(raw, &enc);
    for (auto& l : split(replace_all(w, L"\r", L""), L'\n')) {
        auto f = split(l, L'\t');
        if (f.size() < 4 || f[3].empty()) continue;
        Orig o; o.file = f[0]; o.section = unesc(f[1]); o.key = unesc(f[2]); o.kind = f[3][0];
        if (f.size() >= 5) o.line = unesc(f[4]);
        if (f.size() >= 6) o.written = unesc(f[5]);
        v.push_back(o);
    }
    return v;
}
static bool save_orig(const wstr& p, const std::vector<Orig>& v) {
    if (v.empty()) return delete_file(p);
    wstr o;
    for (auto& x : v) o += x.file + L"\t" + esc(x.section) + L"\t" + esc(x.key) + L"\t" + wstr(1, x.kind) + L"\t" + esc(x.line) + L"\t" + esc(x.written) + L"\r\n";
    return write_file(p, encode_text(o, ENC_UTF8BOM));
}
// Is this line still the one Surreal wrote? (A game update or the player may have changed it since.)
// Compared as the file has it, where a letter its encoding doesn't know turned into another one.
static bool still_ours(const Orig& o, const TextFile& t, int i) { return o.written.empty() || encode_text(trim(t.lines[i]), t.enc) == encode_text(trim(o.written), t.enc); }
static wstr line_end(const wstr& l) { return !l.empty() && l.back() == L'\r' ? L"\r" : L""; }
// Undoes the recorded changes in every file; returns false and sets err if a file can't be written.
static bool revert(const Game& g, const std::vector<Orig>& rec, std::vector<wstr>* touched, wstr& err) {
    std::vector<wstr> files;
    for (auto& o : rec) { bool seen = false; for (auto& f : files) if (ieq(f, o.file)) seen = true; if (!seen) files.push_back(o.file); }
    for (auto& f : files) {
        // Ishimura Patch's settings can still be there after the patch itself is gone.
        wstr path = ieq(f, L"Ishimura") ? g.bin_dir + L"ishimurapatch.ini" : other_file_path(g, f);
        if (path.empty()) continue;
        TextFile t; if (!t.load(path, err)) return false;
        if (!t.existed) continue;
        bool created = false, changed = false;
        // Newest change first, so a key changed twice ends up with its first original line.
        for (auto it = rec.rbegin(); it != rec.rend(); ++it) {
            const Orig& o = *it;
            if (!ieq(o.file, f)) continue;
            if (o.kind == L'C') { created = true; continue; }
            if (o.kind == L'S') { if (drop_section(t, o.section)) changed = true; continue; }
            int i = find_key(t.lines, f, o.section, o.key);
            if (i < 0 || !still_ours(o, t, i)) continue;   // the game's own line now: leave it
            if (o.kind == L'A') t.lines.erase(t.lines.begin() + i); else t.lines[i] = o.line + line_end(t.lines[i]);
            changed = true;
        }
        bool gone = created && t.blank();
        if (!gone && !changed) continue;
        if (!(gone ? delete_file(path) : save_text(path, t.bytes()))) { err = write_failed(g, path); return false; }
        if (touched) touched->push_back(path);
    }
    return true;
}
// Writes entries (Boot/UserCfg/Ishimura) and records in the file record what each line was before.
static bool write_entries(const Game& g, const std::vector<const Entry*>& es, const wstr& record, std::vector<wstr>& touched, wstr& err) {
    std::vector<wstr> files;
    for (auto* e : es) { bool seen = false; for (auto& f : files) if (ieq(f, e->file)) seen = true; if (!seen) files.push_back(e->file); }
    std::vector<Orig> rec;
    std::vector<TextFile> texts;
    for (auto& f : files) {
        wstr path = other_file_path(g, f);
        if (path.empty()) continue;
        TextFile t; if (!t.load(path, err)) return false;
        if (!t.existed) { Orig c; c.file = f; c.kind = L'C'; rec.push_back(c); }
        for (auto* e : es) {
            if (!ieq(e->file, f)) continue;
            Orig o; o.file = f; o.section = ieq(f, L"Ishimura") ? e->section : wstr(); o.key = e->key; o.written = format_line(*e);
            int i = find_key(t.lines, f, o.section, o.key);
            if (i >= 0) { wstr end = line_end(t.lines[i]); o.kind = L'L'; o.line = t.lines[i].substr(0, t.lines[i].size() - end.size()); t.lines[i] = o.written + end; }
            else if (insert_in_section(t, o.section, o.written)) { Orig h; h.file = f; h.section = o.section; h.kind = L'S'; rec.push_back(h); }
            rec.push_back(o);
        }
        texts.push_back(t);
    }
    // The record goes first: whatever happens while the files are written, it can be undone.
    if (!save_orig(record, rec)) { err = NO_RECORD; return false; }
    for (auto& t : texts) {
        if (!save_text(t.path, t.bytes())) {
            err = write_failed(g, t.path);
            if (wstr e2; revert(g, rec, nullptr, e2)) save_orig(record, {});
            return false;
        }
        touched.push_back(t.path);
    }
    return true;
}
// Undoes what the record says, then drops the record.
static bool put_back(const Game& g, const wstr& record, std::vector<wstr>* touched, wstr& err) {
    wstr bad; auto rec = load_orig(record, &bad);
    if (!bad.empty()) { err = bad; return false; }
    if (!revert(g, rec, touched, err)) return false;
    if (save_orig(record, {})) return true;
    err = NO_RECORD;
    return false;
}
static bool written(const Entry& e) { return ieq(e.file, L"Boot") || ieq(e.file, L"UserCfg") || ieq(e.file, L"Ishimura"); }

ApplyResult apply_other(const Game& g, const Selection& s, const Caps& c) {
    ApplyResult r;
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first. Settings take effect at the next start."; return r; }
    if (!remember_game(g, r.error) || (other_proof_on(g) && !other_proof_test(g, false, r.error))) { r.ok = false; return r; }
    wstr errs;
    std::vector<Entry> es = build_entries(g, s, c, &errs);
    std::vector<const Entry*> mine;
    for (auto& e : es) if (written(e) && !other_file_path(g, e.file).empty()) mine.push_back(&e);
    wstr op = game_file(g, L".orig.txt"), aside = op + L".was";
    std::vector<wstr> touched;
    delete_file(aside);
    std::vector<std::pair<wstr, str>> before;   // the files as they are now, for when this fails
    for (auto& [name, p] : backup_files(g)) if (str raw; is_file(p)) {
        if (!read_file(p, raw)) { r.error = couldnt_read(p); r.ok = false; return r; }
        before.push_back({ p, raw });
    }
    // The backup is made of the game's own files, without Surreal's lines, so restoring one never leaves lines without records.
    wstr bad; auto rec = load_orig(op, &bad);
    if (!bad.empty()) { r.error = bad; r.ok = false; return r; }
    bool out = revert(g, rec, &touched, r.error);
    if (out && is_file(op) && !MoveFileExW(op.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING)) { r.error = NO_RECORD; out = false; }
    if (!out || !make_backup(g, r.error) || !write_entries(g, mine, op, touched, r.error)) {
        // The record goes back first; without it the files stay without Surreal's lines.
        if (!is_file(aside) || MoveFileExW(aside.c_str(), op.c_str(), MOVEFILE_REPLACE_EXISTING))
            for (auto& [p, raw] : before) if (str now; !read_file(p, now) || now != raw) save_text(p, raw);
        r.ok = false; return r;
    }
    delete_file(aside);
    for (auto& p : touched) { bool dup = false; for (auto& q : r.files) if (ieq(p, q)) dup = true; if (!dup) r.files.push_back(p); }
    // Count settings, not lines (graphics jobs is two lines); start-up options separately, as nothing is written for them.
    std::set<str> seen;
    for (auto& e : es) {
        bool arg = ieq(e.file, L"Args");
        if (e.tweak == "custom") { if (arg) ++r.args; else ++r.count; continue; }
        if (!seen.insert(e.tweak).second) continue;
        if (arg) ++r.args; else ++r.count;
    }
    wstr gf = game_file(g, L".ini");
    wstr sig = L"1", when = fmt(L"%llu", now_ft());   // Signature: only whether it's there counts
    ini_write(gf, L"Applied", L"Signature", &sig);
    ini_write(gf, L"Applied", L"When", &when);
    if (!errs.empty()) r.error = L"Some of your own lines were skipped:\n" + errs;
    r.summary = r.count ? fmt(L"%d settings written", r.count) : r.args ? fmt(L"%d start-up options set", r.args) : wstr(L"The game's own settings are back");
    log_line(L"Apply " + g.name + L": " + r.summary);
    return r;
}
ApplyResult restore_other(const Game& g) {
    ApplyResult r;
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first."; return r; }
    if (other_proof_on(g) && !other_proof_test(g, false, r.error)) { r.ok = false; return r; }
    // Without a backup it still goes on: only recorded lines change, and each gets its original back.
    if (wstr e; !make_backup(g, e)) log_line(L"Restore " + g.name + L": no backup: " + e);
    if (!put_back(g, game_file(g, L".orig.txt"), &r.files, r.error)) { r.ok = false; return r; }
    ini_write(game_file(g, L".ini"), L"Applied", L"Signature", nullptr);
    r.summary = L"The game's own settings are back";
    log_line(L"Restore " + g.name);
    return r;
}
bool other_has_changes(const Game& g) { wstr bad; return !load_orig(game_file(g, L".orig.txt"), &bad).empty() || !bad.empty() || other_proof_on(g); }
bool other_intact(const Game& g) {
    // Every line Surreal wrote is still in its file (a game update can replace boot.config or user.cfg).
    for (auto& o : load_orig(game_file(g, L".orig.txt"))) {
        if (o.kind == L'C' || o.kind == L'S') continue;
        wstr path = other_file_path(g, o.file), e;
        if (path.empty()) continue;
        TextFile t; if (!t.load(path, e)) return false;
        int i = find_key(t.lines, o.file, o.section, o.key);
        if (i < 0 || !still_ours(o, t, i)) return false;
    }
    return true;
}

// ---------------------------------------------------------------- proof test (Frostbite: the engine's own frame-rate counter)
bool other_proof_on(const Game& g) { wstr bad; return g.engine == E_FROSTBITE && (!load_orig(game_file(g, L".proof.txt"), &bad).empty() || !bad.empty()); }
bool other_proof_test(const Game& g, bool on, wstr& err) {
    if (g.engine != E_FROSTBITE) { err = L"The proof test is for Unreal and Frostbite games."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    wstr pp = game_file(g, L".proof.txt");
    if (!put_back(g, pp, nullptr, err)) return false;
    if (!on) return true;
    Entry e; e.file = L"UserCfg"; e.key = L"PerfOverlay.DrawFps"; e.value = L"1";
    std::vector<wstr> touched;
    return remember_game(g, err) && make_backup(g, err) && write_entries(g, { &e }, pp, touched, err);
}

// ---------------------------------------------------------------- Unity's Player.log
UnityLog unity_log(const Game& g) {
    UnityLog u;
    if (g.engine != E_UNITY || g.data_dir.empty()) return u;
    str info; wstr company, product;
    if (read_file(g.data_dir + L"app.info", info)) {
        auto l = split_lines(info);
        if (l.size() >= 2) { company = trim(widen(l[0])); product = trim(widen(l[1])); }
    }
    // Unity 2019 and later: LocalLow\<company>\<product>\Player.log. Older: output_log.txt there or in <Game>_Data.
    std::vector<wstr> cands;
    wstr base = known_folder(FOLDERID_LocalAppDataLow);
    if (!base.empty() && !product.empty()) {
        wstr d = base + L"\\" + company + L"\\" + product + L"\\";
        cands.push_back(d + L"Player.log"); cands.push_back(d + L"output_log.txt");
    }
    cands.push_back(g.data_dir + L"output_log.txt");
    wstr p; unsigned long long best = 0;
    for (auto& c : cands) { if (!is_file(c)) continue; unsigned long long t = file_time(c); if (p.empty() || t > best) { p = c; best = t; } }
    if (p.empty()) return u;
    // The lines Surreal needs are near the top; read only that, and only again when the log changes.
    static std::map<wstr, std::pair<unsigned long long, UnityLog>> cache;
    auto hit = cache.find(p);
    if (hit != cache.end() && hit->second.first == best) return hit->second.second;
    str raw = read_part(p, 256u << 10);
    if (raw.empty()) return u;
    u.when = best;
    for (auto& l8 : split_lines(raw)) {
        wstr l = trim(widen(l8));
        if (u.version.empty() && starts_with_i(l, L"Initialize engine version:")) { wstr v = trim(l.substr(26)); size_t sp = v.find(L' '); u.version = sp == wstr::npos ? v : v.substr(0, sp); }
        else if (u.jobs.empty() && starts_with_i(l, L"GfxDevice: creating device client")) {
            if (contains_i(l, L"jobified=1") || contains_i(l, L"Jobs")) u.jobs = L"on";
            else u.jobs = L"off";
        }
        else if (u.api.empty() && starts_with_i(l, L"Version:")) {
            if (contains_i(l, L"Direct3D 12")) u.api = L"DirectX 12";
            else if (contains_i(l, L"Direct3D 11")) u.api = L"DirectX 11";
            else if (contains_i(l, L"Vulkan")) u.api = L"Vulkan";
            else if (contains_i(l, L"OpenGL")) u.api = L"OpenGL";
        }
        else if (u.api.empty() && (starts_with_i(l, L"[Vulkan init]") || starts_with_i(l, L"Vulkan API version"))) u.api = L"Vulkan";
    }
    u.have = !u.version.empty() || !u.api.empty();
    cache[p] = { best, u };
    return u;
}

// ---------------------------------------------------------------- verification
Report other_report(const Game& g, const std::vector<Entry>& wanted) {
    Report r;
    unsigned long long applied = wcstoull(ini_read(game_file(g, L".ini"), L"Applied", L"When", L"0").c_str(), nullptr, 10);
    UnityLog u = unity_log(g);
    bool fresh = u.have && u.when > applied;
    if (fresh) { r.have = true; r.source = L"the game's log"; r.when = u.when; r.engine = u.version.empty() ? wstr() : L"Unity " + u.version; }
    for (auto& e : wanted) {
        VRow row; row.name = e.key; row.wanted = e.value.empty() ? L"On" : e.value; row.tweak = e.tweak; row.stat = V_NOT_CHECKED;
        if (ieq(e.file, L"Args")) row.note = L"A launch option: only when the game is started with Play in Surreal";
        else if (g.engine == E_FROSTBITE) row.note = L"Frostbite doesn't report settings back. Run the proof test under Verify to see that the game reads the file.";
        else row.note = L"Not in the game's log";
        if (fresh && e.tweak == "u_api") {
            wstr want = e.key == L"-force-d3d11" ? L"DirectX 11" : e.key == L"-force-d3d12" ? L"DirectX 12" : e.key == L"-force-vulkan" ? L"Vulkan" : wstr();
            if (!want.empty() && !u.api.empty()) { row.wanted = want; row.got = u.api; row.stat = ieq(want, u.api) ? V_CONFIRMED : V_OVERRIDDEN;
                row.note = row.stat == V_CONFIRMED ? L"" : L"The game started with " + u.api + L". It may not include " + want + L", or it was started without Surreal's Play."; }
        }
        if (fresh && e.tweak == "u_gfxjobs" && ieq(e.key, L"gfx-enable-gfx-jobs") && !u.jobs.empty()) {
            row.wanted = L"On"; row.got = u.jobs == L"on" ? L"On" : L"Off";
            row.stat = u.jobs == L"on" ? V_CONFIRMED : V_OVERRIDDEN;
            row.note = row.stat == V_CONFIRMED ? L"" : L"The game didn't turn graphics jobs on. Its Unity version or graphics API may not support them.";
        }
        r.rows.push_back(row);
    }
    // Graphics jobs is two lines; show one row for it.
    r.rows.erase(std::remove_if(r.rows.begin(), r.rows.end(), [](const VRow& x) { return x.tweak == "u_gfxjobs" && ieq(x.name, L"gfx-enable-native-gfx-jobs"); }), r.rows.end());
    r.confirmed = r.overridden = r.absent = r.unchecked = 0;
    for (auto& row : r.rows) { if (row.stat == V_CONFIRMED) ++r.confirmed; else if (row.stat == V_OVERRIDDEN) ++r.overridden; else ++r.unchecked; }
    r.ini_intact = applied == 0 || other_intact(g);
    return r;
}
