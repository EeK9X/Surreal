// Surreal: finding installed Unreal Engine games, their engine version, anti-cheat and config folder.
#include "surreal.h"
#include <algorithm>
#include <cwctype>
#include <mutex>

wstr Game::store_text() const {
    switch (store) { case ST_STEAM: return L"Steam"; case ST_EPIC: return L"Epic Games"; case ST_GOG: return L"GOG"; case ST_XBOX: return L"Xbox app"; case ST_EA: return L"EA app"; default: return L""; }
}

// ---------------------------------------------------------------- finding the Unreal executable in an install
static bool skip_exe(const wstr& n) {
    static const wchar_t* bad[] = { L"CrashReportClient*", L"UnrealCEFSubProcess*", L"EpicWebHelper*", L"UE4PrereqSetup*", L"UEPrereqSetup*",
        L"*Uninstall*", L"unins*", L"*Launcher*", L"*Redist*", L"vc_redist*", L"dxsetup*", L"ShaderCompileWorker*", L"*BootstrapPackagedGame*",
        L"start_protected_game*", L"EasyAntiCheat*", L"BEService*", L"gamelaunchhelper*", L"*CrashHandler*", L"*Setup*", L"*Benchmark*" };
    for (auto b : bad) if (wild(b, n.c_str())) return true;
    return false;
}
// Returns the best exe in a Binaries\<Platform> folder.
static wstr pick_exe(const wstr& dir) {
    auto exes = list_dir(dir, L"*.exe");
    wstr best; unsigned long long best_size = 0;
    for (auto& e : exes) if (wild(L"*-Win64-Shipping.exe", e.c_str()) || wild(L"*-WinGDK-Shipping.exe", e.c_str())) return join(dir, e);
    for (auto& e : exes) {
        if (skip_exe(e)) continue;
        unsigned long long s = file_size(join(dir, e));
        if (s > best_size) { best_size = s; best = join(dir, e); }
    }
    return best;
}
// Looks for <root>\<Project>\Binaries\{Win64,WinGDK}\<exe> (depth-limited), skipping the Engine folder.
static bool find_ue_exe(const wstr& root, wstr& exe, wstr& project, int depth = 0) {
    if (depth > 3 || !is_dir(root)) return false;
    for (const wchar_t* plat : { L"Win64", L"WinGDK" }) {
        wstr b = join(join(root, L"Binaries"), plat);
        if (is_dir(b) && !ieq(file_part(no_slash(root)), L"Engine")) {
            wstr e = pick_exe(b);
            // An Unreal project folder has Content (with Paks) next to Binaries; the shipping name alone also proves it.
            bool ue = wild(L"*-Shipping.exe", file_part(e).c_str()) || is_dir(join(root, L"Content\\Paks")) || is_dir(join(parent_of(root), L"Engine\\Binaries"));
            if (!e.empty() && ue) { exe = e; project = file_part(no_slash(root)); return true; }
        }
    }
    // Prefer folders with Content\Paks, then the rest.
    auto subs = list_dir(root, L"*", true, false);
    std::stable_sort(subs.begin(), subs.end(), [&](const wstr& a, const wstr& b) {
        return is_dir(join(root, a + L"\\Content\\Paks")) > is_dir(join(root, b + L"\\Content\\Paks"));
    });
    for (auto& s : subs) {
        if (ieq(s, L"Engine") || ieq(s, L"Binaries") || ieq(s, L"Content") || ieq(s, L"Saved") || ieq(s, L"_CommonRedist") || ieq(s, L"Redist")
            || ieq(s, L"EasyAntiCheat") || ieq(s, L"BattlEye") || ieq(s, L"__Installer") || s[0] == L'.') continue;
        if (find_ue_exe(join(root, s), exe, project, depth + 1)) return true;
    }
    return false;
}
static bool looks_unreal(const wstr& root) {
    // Fast pre-check: an Engine folder, or a *\Content\Paks folder one or two levels down.
    if (is_dir(join(root, L"Engine"))) return true;
    for (auto& s : list_dir(root, L"*", true, false)) {
        if (is_dir(join(root, s + L"\\Content\\Paks"))) return true;
        for (auto& t : list_dir(join(root, s), L"*", true, false)) if (is_dir(join(root, s + L"\\" + t + L"\\Content\\Paks"))) return true;
    }
    return false;
}

// ---------------------------------------------------------------- engine version
// Reads the program in parts and calls look(part, length, stop) until it returns true: only strings starting before stop are looked
// at, so one that may be cut off at the end comes again with the next part. False: the file can't be read right now.
static bool read_program(const wstr& exe, const std::function<bool(const char*, size_t, size_t)>& look) {
    HANDLE f = CreateFileW(exe.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::vector<char> buf(4 << 20);
    size_t kept = 0; DWORD got;
    bool ok = true;
    for (bool more = true; more; ) {
        if (!ReadFile(f, buf.data() + kept, (DWORD)(buf.size() - kept), &got, nullptr)) { got = 0; ok = false; }
        more = got > 0;
        size_t len = kept + got, tail = more ? 160 : 8;
        if (look(buf.data(), len, len > tail ? len - tail : 0)) break;
        kept = std::min<size_t>(len, 160);
        memmove(buf.data(), buf.data() + len - kept, kept);
    }
    CloseHandle(f);
    return ok;
}
// "++UE5+Release-5.3" (UTF-16) is compiled into nearly every Unreal executable. Cached per exe build.
static bool build_string(const wstr& exe, int& major, int& minor, bool& readable) {
    static const char marker[] = { '+', 0, '+', 0, 'U', 0, 'E', 0 };
    bool found = false;
    readable = read_program(exe, [&](const char* buf, size_t len, size_t stop) {
        for (size_t i = 0; i < stop && !found; ++i) {
            if (memcmp(&buf[i], marker, 8) != 0) continue;
            // read up to 60 UTF-16 chars
            wstr s;
            for (size_t j = i; j + 1 < len && s.size() < 60; j += 2) { wchar_t c = (wchar_t)((unsigned char)buf[j] | ((unsigned char)buf[j + 1] << 8)); if (!c) break; s += c; }
            // ++UE4+Release-4.27 / ++UE5+Release-5.3-Studio
            if (s.size() > 6 && s[4] >= L'4' && s[4] <= L'9' && s[5] == L'+') {
                for (size_t k = 6; k + 2 < s.size(); ++k)
                    if (iswdigit(s[k]) && s[k + 1] == L'.' && iswdigit(s[k + 2]) && (k == 6 || !iswdigit(s[k - 1]))) {
                        major = s[k] - L'0'; minor = _wtoi(s.c_str() + k + 2);
                        if (major >= 4 && major <= 9 && minor >= 0 && minor < 40) found = true;
                        break;
                    }
            }
        }
        return found;
    });
    return found;
}
static wstr program_key(const Game& g) {
    return widen(sha256_bytes(narrow(lower(fmt(L"%s|%llu|%llu", g.exe.c_str(), file_size(g.exe), file_time(g.exe))))).substr(0, 16));
}
// In ProgramName's order. A setting's name ends with a zero. The others are parts of a setting's help text: they show which numbers it
// takes, because DLSS and XeSS changed theirs between versions.
struct Mark { const wchar_t* text; bool whole; };
static const Mark MARKS[PN_COUNT] = {
    { L"r.ScreenPercentage", true }, { L"r.NGX.DLSS.Enable", true }, { L"r.NGX.DLSS.Quality", true }, { L"-2: Ultra Performance", false }, { L"r.NGX.DLSS.DLAA.Enable", true },
    { L"r.NGX.DLSS.Preset", true }, { L"Force preset K", false }, { L"Force preset L", false }, { L"Force preset M", false },
    { L"r.FidelityFX.FSR4.Enabled", true }, { L"r.FidelityFX.FSR.Enabled", true }, { L"r.FidelityFX.FSR3.Enabled", true }, { L"r.FidelityFX.FSR2.Enabled", true },
    { L"r.XeSS.Enabled", true }, { L"5: Ultra Quality Plus", false },
};
static std::mutex g_program_lock;
static std::map<wstr, unsigned> g_program;   // game id -> one bit per ProgramName
static const unsigned UNREAD = 1u << 31;     // couldn't be read, for example during an update: read again next time
bool program_tried(const Game& g) { std::lock_guard<std::mutex> l(g_program_lock); return g_program.count(g.id) > 0; }
bool program_known(const Game& g) { std::lock_guard<std::mutex> l(g_program_lock); auto it = g_program.find(g.id); return it != g_program.end() && it->second != UNREAD; }
bool program_has(const Game& g, int name) {
    std::lock_guard<std::mutex> l(g_program_lock);
    auto it = g_program.find(g.id);
    return it != g_program.end() && (it->second >> name & 1);
}
void program_read(const Game& g) {
    if (!g.unreal() || program_known(g)) return;
    wstr cache = g_data_dir + L"Cache\\engines.ini", key = program_key(g), saved = ini_read(cache, L"Upscalers", key);
    unsigned bits = (unsigned)wcstoul(saved.c_str(), nullptr, 10);
    if (saved.empty()) {
        std::vector<str> marks;
        for (auto& m : MARKS) { str b; for (const wchar_t* p = m.text; *p; ++p) { b += (char)*p; b += '\0'; } if (m.whole) b += str(2, '\0'); marks.push_back(b); }
        bool first[256] = {};
        for (auto& m : marks) first[(unsigned char)m[0]] = true;
        bool ok = read_program(g.exe, [&](const char* buf, size_t len, size_t stop) {
            for (size_t i = 0; i < stop; ++i) {
                if (!first[(unsigned char)buf[i]] || buf[i + 1]) continue;
                for (int k = 0; k < PN_COUNT; ++k) if (i + marks[k].size() <= len && !memcmp(buf + i, marks[k].data(), marks[k].size())) bits |= 1u << k;
            }
            return false;
        });
        if (ok) { wstr v = fmt(L"%u", bits); ini_write(cache, L"Upscalers", key, &v); }
        else bits = UNREAD;
    }
    std::lock_guard<std::mutex> l(g_program_lock);
    g_program[g.id] = bits;
}
wstr menu_setting(const Game& g, const wchar_t* key) {
    str raw; int enc;
    if (!g.unreal() || g.config_dir.empty() || !read_file(g.config_dir + L"GameUserSettings.ini", raw)) return L"";
    for (auto& l : split(decode_text(raw, &enc), L'\n')) { size_t eq = l.find(L'='); if (eq != wstr::npos && ieq(trim(l.substr(0, eq)), key)) return trim(l.substr(eq + 1)); }
    return L"";
}
int menu_fps_cap(const Game& g) {
    struct Seen { ULONGLONG at; int cap; };
    static std::map<wstr, Seen> seen;
    ULONGLONG now = GetTickCount64();
    auto it = seen.find(g.id);
    if (it != seen.end() && now - it->second.at < 2000) return it->second.cap;
    int cap = _wtoi(menu_setting(g, L"FrameRateLimit").c_str());
    seen[g.id] = { now, cap };
    return cap;
}
static int utoc_version(const wstr& paks) {
    int best = 0;
    for (auto& t : list_dir(paks, L"*.utoc")) {
        HANDLE f = CreateFileW(join(paks, t).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        unsigned char h[17] = {}; DWORD got = 0;
        ReadFile(f, h, 17, &got, nullptr); CloseHandle(f);
        if (got == 17 && memcmp(h, "-==--==--==--==-", 16) == 0) best = std::max(best, (int)h[16]);
    }
    return best;
}
static int pak_version(const wstr& paks) {
    int best = 0;
    for (auto& p : list_dir(paks, L"*.pak")) {
        HANDLE f = CreateFileW(join(paks, p).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        if (f == INVALID_HANDLE_VALUE) continue;
        LARGE_INTEGER sz; GetFileSizeEx(f, &sz);
        unsigned char tail[1024] = {}; DWORD got = 0;
        LONGLONG off = std::max<LONGLONG>(0, sz.QuadPart - 1024);
        LARGE_INTEGER o; o.QuadPart = off; SetFilePointerEx(f, o, nullptr, FILE_BEGIN);
        ReadFile(f, tail, 1024, &got, nullptr); CloseHandle(f);
        for (int i = (int)got - 8; i >= 0; --i)
            if (tail[i] == 0xE1 && tail[i + 1] == 0x12 && tail[i + 2] == 0x6F && tail[i + 3] == 0x5A) {
                int v = tail[i + 4] | (tail[i + 5] << 8);
                if (v > 0 && v < 20) best = std::max(best, v);
                break;
            }
    }
    return best;
}
void detect_engine(Game& g) {
    wstr cache = g_data_dir + L"Cache\\engines.ini";
    wstr key = program_key(g);
    wstr cached = ini_read(cache, L"Engines", key);
    if (!cached.empty()) {
        auto p = split(cached, L'|');
        if (p.size() >= 4) { g.ue_major = _wtoi(p[0].c_str()); g.ue_minor = _wtoi(p[1].c_str()); g.ver_guessed = p[2] == L"1"; g.ver_source = p[3]; return; }
    }
    int ma = 0, mi = 0; bool readable = false;
    wstr paks = join(parent_of(parent_of(no_slash(g.bin_dir))), L"Content\\Paks");
    if (build_string(g.exe, ma, mi, readable)) { g.ue_major = ma; g.ue_minor = mi; g.ver_guessed = false; g.ver_source = L"build string"; }
    else {
        int toc = utoc_version(paks), pak = pak_version(paks);
        int pm = 0, pn = 0; bool pe = readable && swscanf(file_version(g.exe).c_str(), L"%d.%d", &pm, &pn) == 2 && (pm == 4 || pm == 5) && pn < 40;
        if (toc > 0) {
            g.ver_source = L"IoStore";
            if (toc <= 2) { ma = 4; mi = 26; } else if (toc == 3) { ma = 4; mi = 27; }
            else if (toc <= 5) { ma = 5; mi = (pe && pm == 5 && pn <= 3) ? pn : 1; }
            else if (toc == 6) { ma = 5; mi = 4; }
            else { ma = 5; mi = (pe && pm == 5 && pn >= 5) ? pn : 5; }
        } else if (pak > 0 && pak < 11) {
            g.ver_source = L"pak";
            ma = 4; mi = pak <= 4 ? 18 : pak == 5 ? 20 : pak <= 7 ? 21 : pak == 8 ? 23 : pak == 9 ? 25 : 26;
        } else if (pe) { g.ver_source = L"file version"; ma = pm; mi = pn; }
        else { g.ver_source = L"guess"; ma = 4; mi = 27; }
        g.ue_major = ma; g.ue_minor = mi; g.ver_guessed = true;
    }
    if (!readable) return;   // in use or not allowed right now: a guess isn't worth keeping
    wstr val = fmt(L"%d|%d|%d|%s", g.ue_major, g.ue_minor, g.ver_guessed ? 1 : 0, g.ver_source.c_str());
    ini_write(cache, L"Engines", key, &val);
}

// ---------------------------------------------------------------- anti-cheat (names only; nothing is opened or run)
wstr detect_anticheat(const wstr& root, const wstr& bin_dir) {
    struct M { const wchar_t* pat; const wchar_t* name; };
    static const M marks[] = {
        { L"EasyAntiCheat", L"Easy Anti-Cheat" }, { L"EasyAntiCheat_EOS", L"Easy Anti-Cheat" }, { L"start_protected_game.exe", L"Easy Anti-Cheat" },
        { L"EasyAntiCheat_EOS_Setup.exe", L"Easy Anti-Cheat" }, { L"EasyAntiCheat_Setup.exe", L"Easy Anti-Cheat" },
        { L"BattlEye", L"BattlEye" }, { L"BEService*.exe", L"BattlEye" }, { L"BEClient*.dll", L"BattlEye" }, { L"BELauncher.exe", L"BattlEye" },
        { L"EAAntiCheat*", L"EA Anti-Cheat" }, { L"GameGuard", L"nProtect GameGuard" }, { L"nProtect", L"nProtect GameGuard" }, { L"XIGNCODE*", L"XIGNCODE" },
        { L"AntiCheatExpert", L"Anti-Cheat Expert" }, { L"ACE-*", L"Anti-Cheat Expert" }, { L"SGuard*", L"Anti-Cheat Expert" }, { L"TenProtect", L"TenProtect" },
        { L"NeacClient.exe", L"NetEase Protect" }, { L"NeacSafe64*.sys", L"NetEase Protect" }, { L"NEP2.dll", L"NetEase Protect" },
        { L"HShield", L"AhnLab HackShield" }, { L"PnkBstr*.exe", L"PunkBuster" }, { L"vgk.sys", L"Riot Vanguard" }, { L"equ8_conf.json", L"Equ8" },
        { L"mhyprot*.sys", L"HoYoverse anti-cheat" }, { L"HoYoKProtect.sys", L"HoYoverse anti-cheat" },
        { L"Marvel-Win64-Shipping.exe", L"NetEase anti-cheat" }, { L"VALORANT-Win64-Shipping.exe", L"Riot Vanguard" }, { L"Discovery.exe", L"THE FINALS anti-cheat" },
    };
    std::vector<std::pair<wstr, int>> stack = { { no_slash(root), 0 } };
    if (!bin_dir.empty() && !starts_with_i(bin_dir, root)) stack.push_back({ no_slash(bin_dir), 2 });
    int seen = 0;
    while (!stack.empty() && seen < 20000) {
        auto [dir, depth] = stack.back(); stack.pop_back();
        for (auto& n : list_dir(dir, L"*", true, true)) {
            ++seen;
            for (auto& m : marks) if (wild(m.pat, n.c_str())) return m.name;
            // Big asset folders hold no anti-cheat files: Unreal's Content/Saved, Unity's <Game>_Data, Frostbite's Data/Patch.
            bool assets = ieq(n, L"Content") || ieq(n, L"Saved") || ieq(n, L"Data") || ieq(n, L"Patch") || wild(L"*_Data", n.c_str());
            if (depth < 3 && !assets && is_dir(join(dir, n))) stack.push_back({ join(dir, n), depth + 1 });
        }
    }
    return wstr();
}

// ---------------------------------------------------------------- config folder
std::vector<wstr> saved_candidates(const Game& g) {
    std::vector<wstr> c;
    wstr la = local_appdata(), docs = documents_dir();
    if (!g.project.empty()) {
        c.push_back(la + L"\\" + g.project + L"\\Saved\\");
        c.push_back(docs + L"\\My Games\\" + g.project + L"\\Saved\\");
        if (!g.name.empty()) c.push_back(docs + L"\\My Games\\" + g.name + L"\\Saved\\");
        c.push_back(join(parent_of(parent_of(no_slash(g.bin_dir))), L"Saved\\"));     // <Root>\<Project>\Saved (non-installed builds)
        wstr sg = known_folder(FOLDERID_SavedGames);
        if (!sg.empty()) c.push_back(sg + L"\\" + g.project + L"\\Saved\\");
        if (!g.name.empty()) c.push_back(la + L"\\" + g.name + L"\\Saved\\");
    }
    return c;
}
static const wchar_t* PLATFORMS[] = { L"Windows", L"WindowsNoEditor", L"WinGDK" };
void resolve_config(Game& g) {
    // A folder the game itself wrote (GameUserSettings.ini or any ini in Saved\Config\<platform>) wins; the newest one if several.
    wstr manual = ini_read(app_ini(), L"ConfigFolders", g.id);
    auto default_platform = [&] { return (g.bin_dir.find(L"\\WinGDK\\") != wstr::npos) ? L"WinGDK" : (g.ue5() ? L"Windows" : L"WindowsNoEditor"); };
    if (!manual.empty() && is_dir(manual)) {
        g.config_dir = with_slash(manual); g.saved_dir = with_slash(parent_of(parent_of(no_slash(manual)))); g.config_confirmed = true;
        g.platform = default_platform();
        for (auto plat : PLATFORMS) if (ieq(file_part(no_slash(manual)), plat)) g.platform = plat;
        return;
    }
    wstr best; unsigned long long best_t = 0;
    for (auto& s : saved_candidates(g)) {
        for (auto plat : PLATFORMS) {
            wstr d = s + L"Config\\" + plat + L"\\";
            if (!is_dir(d)) continue;
            unsigned long long t = std::max(file_time(d + L"GameUserSettings.ini"), file_time(d + L"Engine.ini"));
            if (!t) for (auto& f : list_dir(d, L"*.ini")) t = std::max(t, file_time(d + f));
            if (t > best_t) { best_t = t; best = d; }
        }
    }
    if (!best.empty()) { g.config_dir = best; g.saved_dir = with_slash(parent_of(parent_of(no_slash(best)))); g.config_confirmed = true; g.platform = file_part(no_slash(best)); return; }
    // Not written yet: Unreal's default place, to be confirmed by starting the game once.
    g.config_confirmed = false;
    if (g.platform.empty()) g.platform = default_platform();
    g.saved_dir = local_appdata() + L"\\" + g.project + L"\\Saved\\";
    g.config_dir = g.saved_dir + L"Config\\" + g.platform + L"\\";
}
wstr find_config_written_since(const Game& g, unsigned long long since) {
    // Look at every Saved\Config\<platform> under LocalAppData and Documents\My Games for one changed after 'since'.
    std::vector<wstr> roots = { local_appdata(), documents_dir() + L"\\My Games", parent_of(parent_of(no_slash(g.bin_dir))) };
    wstr best; unsigned long long best_t = since;
    auto check = [&](const wstr& saved) {
        for (auto plat : PLATFORMS) {
            wstr d = saved + L"\\Config\\" + plat + L"\\";
            unsigned long long t = std::max(file_time(d + L"GameUserSettings.ini"), file_time(d + L"Engine.ini"));
            if (t > best_t) { best_t = t; best = d; }
        }
    };
    for (size_t i = 0; i < roots.size(); ++i) {
        if (i == 2) { check(roots[i] + L"\\Saved"); continue; }
        for (auto& d : list_dir(roots[i], L"*", true, false)) {
            check(roots[i] + L"\\" + d + L"\\Saved");
            if (i == 1) for (auto& e : list_dir(roots[i] + L"\\" + d, L"*", true, false)) check(roots[i] + L"\\" + d + L"\\" + e + L"\\Saved");
        }
    }
    return best;
}

// ---------------------------------------------------------------- building a Game from a folder
static bool fill_game(Game& g, const wstr& root) {
    wstr exe, project;
    if (!find_ue_exe(root, exe, project)) return false;
    g.engine = E_UNREAL;
    g.install_dir = with_slash(root);
    g.exe = exe;
    g.bin_dir = with_slash(parent_of(exe));
    g.project = project;
    g.platform.clear();
    detect_engine(g);
    g.anticheat = detect_anticheat(root, g.bin_dir);
    return true;
}
// A game found by a store scan. Its settings folder comes last: a folder picked by the user is saved under the game's id.
static void add_found(std::vector<Game>& out, Game& g) {
    if (g.unreal()) resolve_config(g);
    out.push_back(g);
}
// Unreal first, then Unity, Frostbite and RE Engine.
static bool fill_any(Game& g, const wstr& root) {
    if (looks_unreal(root) && fill_game(g, root)) return true;
    return detect_other_engine(g, root);
}
static void as_other(Game& g, const wstr& exe) {
    g.engine = E_OTHER; g.exe = exe;
    g.bin_dir = with_slash(parent_of(exe));
    if (g.install_dir.empty()) g.install_dir = g.bin_dir;
    other_engine_fill(g);
}
bool game_from_path(const wstr& path, Game& g, wstr& why) {
    wstr p = no_slash(full_path(path));
    if (is_file(p)) {
        // An exe: if it sits in Binaries\Win64 use it; otherwise search from its folder.
        wstr d = parent_of(p);
        wstr up = parent_of(parent_of(d));
        if (ends_with_i(p, L".exe") && ieq(file_part(parent_of(d)), L"Binaries") && (looks_unreal(with_slash(parent_of(up))) || wild(L"*-Shipping.exe", file_part(p).c_str()))) {
            g.engine = E_UNREAL;
            g.exe = p; g.bin_dir = with_slash(d); g.project = file_part(up);
            g.install_dir = with_slash(parent_of(up));
            detect_engine(g); g.anticheat = detect_anticheat(g.install_dir, g.bin_dir);
        } else if (fill_game(g, d) || detect_other_engine(g, d)) {}
        else if (ends_with_i(p, L".exe")) { g.install_dir = with_slash(d); as_other(g, p); }
        else { why = L"Pick the game's program file (.exe) or its folder."; return false; }
    } else if (is_dir(p)) {
        if (!fill_game(g, p) && !detect_other_engine(g, p)) { why = L"No Unreal Engine, Unity, Frostbite or RE Engine game was found in that folder. To add any other game, pick its program file (.exe)."; return false; }
    } else { why = L"That path doesn't exist."; return false; }
    g.store = ST_MANUAL;
    g.id = L"manual:" + widen(sha256_bytes(narrow(lower(g.exe))).substr(0, 12));
    if (g.name.empty()) g.name = file_part(no_slash(g.install_dir));
    if (g.unreal()) resolve_config(g);
    return true;
}

// ---------------------------------------------------------------- stores
static wstr vdf_value(const str& text, const char* key, size_t from, size_t* at = nullptr) {
    str k = str("\"") + key + "\"";
    size_t p = text.find(k, from);
    while (p != str::npos) {
        size_t q = text.find('"', p + k.size());
        size_t nl = text.find('\n', p);
        if (q != str::npos && (nl == str::npos || q < nl)) {
            str out; size_t e = q + 1;
            for (; e < text.size() && text[e] != '"'; ++e) { if (text[e] == '\\' && e + 1 < text.size()) ++e; out += text[e]; }   // quotes and backslashes come with a backslash in front
            if (e >= text.size()) break;
            if (at) *at = e;
            return widen(out);
        }
        p = text.find(k, p + 1);
    }
    return wstr();
}
static wstr steam_root() {
    wstr p = reg_str(HKEY_CURRENT_USER, L"Software\\Valve\\Steam", L"SteamPath");
    if (p.empty()) p = reg_str(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Valve\\Steam", L"InstallPath", true);
    for (auto& c : p) if (c == L'/') c = L'\\';
    return p;
}
static void steam_art(Game& g, const wstr& root) {
    wstr lc = root + L"\\appcache\\librarycache\\";
    wstr id = g.steam_appid;
    if (is_file(lc + id + L"_library_hero.jpg")) g.art_hero = lc + id + L"_library_hero.jpg";
    if (is_file(lc + id + L"_header.jpg")) g.art_capsule = lc + id + L"_header.jpg";
    wstr d = lc + id;
    if (is_dir(d)) {
        std::vector<wstr> dirs = { d };
        for (auto& s : list_dir(d, L"*", true, false)) dirs.push_back(join(d, s));
        for (auto& x : dirs) {
            if (g.art_hero.empty() && is_file(join(x, L"library_hero.jpg"))) g.art_hero = join(x, L"library_hero.jpg");
            if (g.art_capsule.empty() && is_file(join(x, L"header.jpg"))) g.art_capsule = join(x, L"header.jpg");
        }
    }
}
static void scan_steam(std::vector<Game>& out, const std::function<void(const wstr&)>& progress) {
    wstr root = steam_root();
    if (root.empty()) return;
    std::vector<wstr> libs = { root };
    str vdf;
    if (read_file(root + L"\\steamapps\\libraryfolders.vdf", vdf)) {
        size_t at = 0;
        for (;;) { size_t e; wstr p = vdf_value(vdf, "path", at, &e); if (p.empty()) break; at = e + 1; bool dup = false; for (auto& l : libs) if (ieq(no_slash(l), no_slash(p))) dup = true; if (!dup) libs.push_back(p); }
    }
    for (auto& lib : libs) {
        wstr sa = lib + L"\\steamapps\\";
        for (auto& m : list_dir(sa, L"appmanifest_*.acf")) {
            str acf; if (!read_file(sa + m, acf)) continue;
            Game g; g.store = ST_STEAM;
            g.steam_appid = vdf_value(acf, "appid", 0);
            g.name = vdf_value(acf, "name", 0);
            wstr folder = vdf_value(acf, "installdir", 0), dir = sa + L"common\\" + folder;
            // The number goes into links and command lines, so digits only. Without a folder of its own it isn't a game.
            if (g.steam_appid.empty() || g.steam_appid.find_first_not_of(L"0123456789") != wstr::npos || g.steam_appid == L"228980") continue;   // 228980: Steamworks redistributables
            if (folder.empty() || !starts_with_i(full_path(dir), full_path(sa) + L"common\\") || !is_dir(dir)) continue;
            if (contains_i(g.name, L"Dedicated Server") || contains_i(g.name, L"Steamworks Common")) continue;   // servers and tools, not games
            if (progress) progress(L"Steam: " + g.name);
            if (!fill_any(g, dir)) continue;
            g.id = L"steam:" + g.steam_appid;
            steam_art(g, root);
            add_found(out, g);
        }
    }
}
static void scan_epic(std::vector<Game>& out, const std::function<void(const wstr&)>& progress) {
    wstr dir = program_data() + L"\\Epic\\EpicGamesLauncher\\Data\\Manifests\\";
    for (auto& f : list_dir(dir, L"*.item")) {
        str raw; Json j;
        if (!read_file(dir + f, raw) || !json_parse(raw, j)) continue;
        if (j["bIsIncompleteInstall"].b) continue;
        if (!j.text("MainGameAppName").empty() && j.text("MainGameAppName") != j.text("AppName")) continue;   // DLC
        Game g; g.store = ST_EPIC;
        g.name = widen(j.text("DisplayName"));
        g.epic_app = widen(j.text("AppName")); g.epic_ns = widen(j.text("CatalogNamespace")); g.epic_item = widen(j.text("CatalogItemId"));
        wstr loc = widen(j.text("InstallLocation"));
        for (auto& c : loc) if (c == L'/') c = L'\\';
        if (progress) progress(L"Epic: " + g.name);
        if (!is_dir(loc) || !fill_any(g, loc)) continue;
        g.id = L"epic:" + g.epic_app;
        add_found(out, g);
    }
}
static void scan_gog(std::vector<Game>& out, const std::function<void(const wstr&)>& progress) {
    wstr base = L"SOFTWARE\\GOG.com\\Games";
    for (auto& id : reg_subkeys(HKEY_LOCAL_MACHINE, base, true)) {
        wstr k = base + L"\\" + id;
        Game g; g.store = ST_GOG;
        g.name = reg_str(HKEY_LOCAL_MACHINE, k, L"gameName", true);
        wstr path = reg_str(HKEY_LOCAL_MACHINE, k, L"path", true);
        if (progress) progress(L"GOG: " + g.name);
        if (!is_dir(path) || !fill_any(g, path)) continue;
        g.id = L"gog:" + id;
        add_found(out, g);
    }
}
static wstr xml_attr(const str& xml, const char* tag, const char* attr) {
    size_t t = xml.find(str("<") + tag), n = strlen(tag) + 1;
    while (t != str::npos && t + n < xml.size() && !strchr(" \t\r\n/>", xml[t + n])) t = xml.find(str("<") + tag, t + n);   // not <ExecutableList> for Executable
    if (t == str::npos) return wstr();
    size_t e = xml.find('>', t);
    str a = str(attr) + "=\"";
    size_t p = xml.find(a, t);
    if (p == str::npos || p > e) return wstr();
    size_t q = xml.find('"', p + a.size());
    if (q == str::npos) return wstr();
    wstr v = widen(xml.substr(p + a.size(), q - p - a.size()));
    static const std::pair<const wchar_t*, const wchar_t*> marks[] = { { L"&lt;", L"<" }, { L"&gt;", L">" }, { L"&quot;", L"\"" }, { L"&apos;", L"'" }, { L"&amp;", L"&" } };   // & last
    for (auto& [from, to] : marks) v = replace_all(v, from, to);
    return v;
}
static void scan_xbox(std::vector<Game>& out, const std::function<void(const wstr&)>& progress) {
    DWORD drives = GetLogicalDrives();
    for (int d = 0; d < 26; ++d) {
        if (!(drives & (1u << d))) continue;
        wstr root = fmt(L"%c:\\", L'A' + d);
        if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED) continue;
        std::vector<wstr> bases;
        str gr;
        if (read_file(root + L".GamingRoot", gr) && gr.size() > 8) {
            // "RGBX", a count, then NUL-separated UTF-16 folder names relative to the drive.
            wstr w((const wchar_t*)(gr.data() + 8), (gr.size() - 8) / 2);
            for (auto& part : split(w, L'\0')) if (!trim(part).empty()) bases.push_back(root + trim(part));
        }
        if (bases.empty() && is_dir(root + L"XboxGames")) bases.push_back(root + L"XboxGames");
        for (auto& b : bases) for (auto& gdir : list_dir(b, L"*", true, false)) {
            wstr content = join(join(b, gdir), L"Content");
            if (!is_dir(content)) continue;
            Game g; g.store = ST_XBOX;
            str cfg; read_file(join(content, L"MicrosoftGame.config"), cfg);
            g.name = xml_attr(cfg, "ShellVisuals", "DefaultDisplayName");
            if (g.name.empty() || starts_with_i(g.name, L"ms-resource")) g.name = gdir;
            if (progress) progress(L"Xbox: " + g.name);
            if (!fill_any(g, content)) continue;
            g.id = L"xbox:" + gdir;
            // The package family name gives the shell launch link.
            wstr ident = xml_attr(cfg, "Identity", "Name");
            if (!ident.empty()) for (auto& pk : list_dir(local_appdata() + L"\\Packages", ident + L"_*", true, false)) {
                wstr app = xml_attr(cfg, "Executable", "Id");
                g.epic_item = L"shell:AppsFolder\\" + pk + L"!" + (app.empty() ? L"Game" : app);
                break;
            }
            add_found(out, g);
        }
    }
}
// EA app: games register their folder under HKLM\SOFTWARE\(WOW6432Node\)EA Games or Electronic Arts.
static void scan_ea(std::vector<Game>& out, const std::function<void(const wstr&)>& progress) {
    for (const wchar_t* base : { L"SOFTWARE\\EA Games", L"SOFTWARE\\Electronic Arts" })
        for (bool wow : { true, false })
            for (auto& name : reg_subkeys(HKEY_LOCAL_MACHINE, base, wow)) {
                wstr k = wstr(base) + L"\\" + name;
                wstr dir = reg_str(HKEY_LOCAL_MACHINE, k, L"Install Dir", wow);
                if (dir.empty() || !is_dir(dir)) continue;
                bool dup = false;
                for (auto& o : out) if (ieq(no_slash(o.install_dir), no_slash(dir))) dup = true;
                if (dup) continue;
                Game g; g.store = ST_EA; g.name = name;
                if (progress) progress(L"EA app: " + g.name);
                if (!fill_any(g, dir)) continue;
                wstr id; for (wchar_t c : name) id += iswalnum(c) ? c : L'_';
                g.id = L"ea:" + id;
                add_found(out, g);
            }
}
static void add_manual(std::vector<Game>& out) {
    for (auto& k : ini_keys(app_ini(), L"ManualGames")) {
        wstr path = ini_read(app_ini(), L"ManualGames", k);
        Game g; wstr why;
        if (game_from_path(path, g, why)) {
            wstr nm = ini_read(app_ini(), L"ManualNames", k);
            if (!nm.empty()) g.name = nm;
            out.push_back(g);
        }
    }
}
int game_group(const Game& g) {
    if (g.engine == E_UNREAL) return g.ue_major >= 5 ? 0 : 1;
    return 1 + g.engine;   // Unity 2, Frostbite 3, RE Engine 4, other 5
}
std::vector<Game> scan_games(const std::function<void(const wstr&)>& progress) {
    std::vector<Game> out;
    if (progress) progress(L"Looking in Steam");
    scan_steam(out, progress);
    if (progress) progress(L"Looking in Epic Games");
    scan_epic(out, progress);
    if (progress) progress(L"Looking in GOG");
    scan_gog(out, progress);
    if (progress) progress(L"Looking in the Xbox app");
    scan_xbox(out, progress);
    if (progress) progress(L"Looking in the EA app");
    scan_ea(out, progress);
    add_manual(out);
    // The same install found twice (for example added by hand and by a store): keep the store's.
    std::vector<Game> uniq;
    for (auto& g : out) {
        bool dup = false;
        for (auto& u : uniq) if (ieq(u.exe, g.exe)) { dup = true; break; }
        if (!dup) uniq.push_back(g);
    }
    std::sort(uniq.begin(), uniq.end(), [](const Game& a, const Game& b) {
        int ga = game_group(a), gb = game_group(b);
        if (ga != gb) return ga < gb;
        return _wcsicmp(a.name.c_str(), b.name.c_str()) < 0;
    });
    return uniq;
}

// ---------------------------------------------------------------- running and launching
bool game_running(const Game& g) { return find_process(file_part(g.exe)) != 0; }
static wstr url_part(const wstr& s) {
    wstr o;
    for (char c : narrow(s)) { if (c > 0 && (isalnum(c) || c == '-' || c == '_' || c == '.')) o += (wchar_t)c; else o += fmt(L"%%%02X", (unsigned char)c); }
    return o;
}
// The link that starts the game through its store; empty: it's started directly.
wstr launch_uri(const Game& g, const wstr& args) {
    if (g.store == ST_STEAM) return args.empty() ? L"steam://rungameid/" + g.steam_appid : L"steam://run/" + g.steam_appid + L"//" + url_part(args) + L"/";
    if (g.store == ST_EPIC && args.empty() && !g.epic_app.empty()) return L"com.epicgames.launcher://apps/" + url_part(g.epic_ns) + L"%3A" + url_part(g.epic_item) + L"%3A" + url_part(g.epic_app) + L"?action=launch&silent=true";
    return g.store == ST_XBOX ? g.epic_item : wstr();
}
wstr launch_game(const Game& g, const wstr& args) {
    wstr uri = launch_uri(g, args);
    if (!uri.empty() && open_shell(uri)) return wstr();
    if (g.store == ST_XBOX) return L"Start this game from the Xbox app.";
    if (!uri.empty()) return g.store == ST_STEAM ? L"Steam didn't open. Is it installed?" : L"The Epic Games Launcher didn't open.";
    // Direct start, from the game's root launcher when there is one (it may set up things the shipping exe needs).
    wstr exe = g.exe;
    wstr root_exe = join(g.install_dir, g.project + L".exe");
    if (is_file(root_exe)) exe = root_exe;
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    wstr cmd = L"\"" + exe + L"\" " + args;
    std::vector<wchar_t> cl(cmd.begin(), cmd.end()); cl.push_back(0);
    if (!CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, FALSE, 0, nullptr, parent_of(exe).c_str(), &si, &pi)) return L"The game didn't start (" + exe + L").";
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return wstr();
}
