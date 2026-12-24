// Surreal: writing settings into the game's config files, undoing it, backups, proof test and verification.
//
// Where values go and why they win:
//  * Engine.ini [SystemSettings] in Saved\Config\<Platform> is the last config layer, and SystemSettings priority beats
//    the game's scalability presets and menu (GameSetting). Shipping builds read it; ConsoleVariables.ini isn't read.
//  * Plain keys that come later in a section replace earlier ones, so Surreal's block goes at the end of the last
//    occurrence of each section, and conflicting earlier keys are commented out (restored on removal).
//  * DeviceProfiles.ini "+CVars" lines are applied at DeviceProfile priority, above SystemSettings: they beat games
//    that set the same values in their own device profile. Scalability groups (sg.*) are left out so menus still work.
//  * Engine.ini and DeviceProfiles.ini are set read-only, so a game that rewrites its config on exit can't drop them.
//  * Live mode (live.cpp) then sets every value at console priority, the highest there is, and reads it back.
#include "surreal.h"
#include <algorithm>

static const wchar_t* BEGIN = L"; >>> Surreal (managed: Apply replaces everything up to the end marker)";
static const wchar_t* END = L"; <<< Surreal";
static const wchar_t* PBEGIN = L"; >>> Surreal proof test (remove this block or turn the proof test off in Surreal)";
static const wchar_t* PEND = L"; <<< Surreal proof test";
static const wchar_t* OFF = L";Surreal-off: ";

wstr config_file(const Game& g, const wstr& name) { return g.config_dir + name + L".ini"; }

struct IniText { std::vector<wstr> lines; int enc = ENC_UTF8; bool existed = false; };
static IniText load_ini(const wstr& path) {
    IniText t; str raw;
    if (read_file(path, raw)) {
        t.existed = true;
        wstr w = decode_text(raw, &t.enc);
        t.lines = split(replace_all(w, L"\r", L""), L'\n');
        while (!t.lines.empty() && trim(t.lines.back()).empty()) t.lines.pop_back();
    }
    return t;
}
static wstr ini_join(const std::vector<wstr>& lines) {
    wstr o;
    for (auto& l : lines) { o += l; o += L"\r\n"; }
    return o;
}
static bool is_header(const wstr& l, wstr* name = nullptr) {
    wstr t = trim(l);
    if (t.size() < 3 || t[0] != L'[' || t.back() != L']') return false;
    if (name) *name = t.substr(1, t.size() - 2);
    return true;
}
// Removes the managed block(s) with these markers. An unterminated block ends at the next section header.
static bool strip(std::vector<wstr>& lines, const wchar_t* b, const wchar_t* e) {
    bool found = false;
    std::vector<wstr> out;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (starts_with_i(trim(lines[i]), b)) {
            found = true;
            size_t j = i + 1;
            bool closed = false;
            for (; j < lines.size(); ++j) if (starts_with_i(trim(lines[j]), e) && trim(lines[j]).size() == wcslen(e)) { closed = true; break; }
            if (!closed) { j = i + 1; while (j < lines.size() && !is_header(lines[j])) ++j; --j; }
            i = j;
            continue;
        }
        out.push_back(lines[i]);
    }
    // Tidy doubled blank lines left behind.
    std::vector<wstr> tidy;
    for (auto& l : out) { if (trim(l).empty() && !tidy.empty() && trim(tidy.back()).empty()) continue; tidy.push_back(l); }
    while (!tidy.empty() && trim(tidy.back()).empty()) tidy.pop_back();
    lines = tidy;
    return found;
}
static void restore_off(std::vector<wstr>& lines) {
    for (auto& l : lines) if (starts_with_i(l, OFF)) l = l.substr(wcslen(OFF));
}
static bool has_marker(const wstr& path, const wchar_t* m) {
    IniText t = load_ini(path);
    for (auto& l : t.lines) if (starts_with_i(trim(l), m)) return true;
    return false;
}
// Comments out keys in [sec] (and in [ConsoleVariables]/[SystemSettings] for console variables) that Surreal now sets.
static void disable_conflicts(std::vector<wstr>& lines, const std::vector<const Entry*>& es) {
    wstr cur;
    for (auto& l : lines) {
        wstr name;
        if (is_header(l, &name)) { cur = name; continue; }
        wstr t = trim(l);
        if (t.empty() || t[0] == L';' || t[0] == L'#') continue;
        size_t eq = t.find(L'=');
        if (eq == wstr::npos) continue;
        wstr k = trim(t.substr(0, eq));
        if (k.empty() || k[0] == L'+' || k[0] == L'-' || k[0] == L'!' || k[0] == L'.') continue;
        for (auto* e : es) {
            if (!ieq(e->key, k)) continue;
            bool same = ieq(e->section, cur) || (e->cvar && (ieq(cur, L"SystemSettings") || ieq(cur, L"ConsoleVariables")));
            if (same) { l = OFF + l; break; }
        }
    }
}
static void insert_blocks(std::vector<wstr>& lines, const std::vector<const Entry*>& es) {
    // Group by section, in first-seen order.
    std::vector<wstr> order;
    for (auto* e : es) { bool seen = false; for (auto& o : order) if (ieq(o, e->section)) seen = true; if (!seen) order.push_back(e->section); }
    for (auto& sec : order) {
        std::vector<wstr> block = { BEGIN };
        for (auto* e : es) if (ieq(e->section, sec)) block.push_back(e->key + L"=" + e->value);
        block.push_back(END);
        int last = -1;
        for (size_t i = 0; i < lines.size(); ++i) { wstr n; if (is_header(lines[i], &n) && ieq(n, sec)) last = (int)i; }
        if (last >= 0) {
            size_t j = last + 1;
            while (j < lines.size() && !is_header(lines[j])) ++j;
            while (j > (size_t)last + 1 && trim(lines[j - 1]).empty()) --j;
            lines.insert(lines.begin() + j, block.begin(), block.end());
        } else {
            if (!lines.empty()) lines.push_back(L"");
            block.insert(block.begin() + 1, L"[" + sec + L"]");
            lines.insert(lines.end(), block.begin(), block.end());
        }
    }
}
static bool only_blank(const std::vector<wstr>& lines) {
    for (auto& l : lines) if (!trim(l).empty()) return false;
    return true;
}

// ---------------------------------------------------------------- backups
static wstr safe(const wstr& id) { wstr o; for (wchar_t c : id) o += (iswalnum(c) || c == L'-' || c == L'_') ? c : L'_'; return o; }
wstr backups_dir(const Game& g) { return g_data_dir + L"Backups\\" + safe(g.id) + L"\\"; }
std::vector<wstr> list_backups(const Game& g) {
    auto v = list_dir(backups_dir(g), L"2*", true, false);   // dated folders only (not ShaderCache)
    std::sort(v.begin(), v.end(), std::greater<wstr>());
    return v;
}
// Unity and Frostbite files carry no markers: what Surreal changed in them is only in this record.
static const wchar_t* ORIG = L"changed-lines.txt";
static wstr orig_file(const Game& g) { return game_file(g, L".orig.txt"); }
static const wchar_t* FILES[] = { L"Engine", L"Game", L"Input", L"Scalability", L"DeviceProfiles" };
wstr make_backup(const Game& g) {
    SYSTEMTIME t; GetLocalTime(&t);
    wstr stamp = fmt(L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (wstr fixed = env(L"SURREAL_TEST_BACKUP_STAMP"); !fixed.empty()) stamp = fixed;   // tests: two applies in one second
    // Two applies within the same second get their own folders (-2, -3...), so a backup is never overwritten.
    wstr base = stamp;
    for (int n = 2; is_dir(backups_dir(g) + stamp); ++n) stamp = base + fmt(L"-%d", n);
    wstr dir = backups_dir(g) + stamp + L"\\";
    bool any = false;
    wstr where;
    for (auto& [name, p] : backup_files(g)) {
        if (!is_file(p)) continue;
        mkdirs(dir);
        if (copy_file(p, dir + name)) { any = true; where += p + L"\r\n"; }
    }
    if (!any) return wstr();
    write_file(dir + L"where.txt", narrow(where));
    if (is_file(orig_file(g))) copy_file(orig_file(g), dir + ORIG);   // goes back with the files, so their changes can still be undone
    // Keep the 15 newest.
    auto all = list_backups(g);
    for (size_t i = 15; i < all.size(); ++i) delete_tree(backups_dir(g) + all[i]);
    return stamp;
}
bool restore_backup(const Game& g, const wstr& stamp, wstr& err) {
    if (game_running(g)) { err = L"Close the game first."; return false; }
    wstr dir = backups_dir(g) + stamp + L"\\";
    std::vector<std::pair<wstr, str>> back;   // read first: the new backup below can push the oldest one out
    for (auto& [name, dst] : backup_files(g)) if (str raw; is_file(dir + name)) {
        if (!read_file(dir + name, raw)) { err = L"Couldn't read " + dir + name; return false; }
        back.push_back({ dst, raw });
    }
    if (back.empty()) { err = L"That backup is gone."; return false; }
    str rec; bool has_rec = read_file(dir + ORIG, rec);
    // Everything of Surreal's comes out first, with files it created and the in-game check, so nothing is left that the backup didn't have.
    ApplyResult u = restore_game(g, true);   // makes the backup of the current files
    if (!u.ok) { err = u.error; return false; }
    err = u.error;
    if (has_rec) write_file(orig_file(g), rec);   // first: if a file below can't be written, the ones before it can still be undone
    wstr gf = game_file(g, L".ini"), one = L"1";
    for (auto& [dst, raw] : back) {
        set_readonly(dst, false);
        if (!write_file(dst, raw)) { err = L"Couldn't write " + dst + L". Surreal's settings are out of the game now; press Apply to put them back."; return false; }
        if (!g.unreal()) continue;
        std::vector<wstr> lines = load_ini(dst).lines;   // a file that held only Surreal's lines is one it created
        if (strip(lines, BEGIN, END) && only_blank(lines)) ini_write(gf, L"Created", file_part(dst).substr(0, file_part(dst).size() - 4), &one);
    }
    return true;
}

// ---------------------------------------------------------------- apply / restore
static bool write_ini(const wstr& path, const IniText& t, std::vector<wstr>& lines, bool lock, wstr& err) {
    if (only_blank(lines) && !t.existed) return true;
    mkdirs(parent_of(path));
    set_readonly(path, false);
    if (!write_file(path, encode_text(ini_join(lines), t.existed ? t.enc : ENC_UTF8))) { err = L"Couldn't write " + path + L". Is it open in another program?"; return false; }
    if (lock) set_readonly(path, true);
    return true;
}
bool has_surreal_blocks(const Game& g) {
    if (!g.unreal()) return other_has_changes(g);
    if (g.config_dir.empty()) return false;
    for (auto f : FILES) if (has_marker(config_file(g, f), BEGIN)) return true;
    return false;
}
static wstr dp_section(const Game& g) { return (ieq(g.platform, L"WinGDK") ? L"WinGDK" : L"Windows") + wstr(L" DeviceProfile"); }

// The settings folder changed since the last Apply (another one was picked, or the game moved it): take Surreal's lines out of the old one.
static bool leave_old_folder(const Game& g, wstr& err) {
    Game old = g;
    old.config_dir = ini_read(game_file(g, L".ini"), L"Game", L"ConfigDir");
    if (old.config_dir.empty() || ieq(old.config_dir, g.config_dir) || !(has_surreal_blocks(old) || proof_test_on(old) || mysetup_state(old, MySetup()).mine_off)) return true;
    mysetup_turn_on(old);
    ApplyResult r = restore_game(old, false);
    err = r.error;
    return r.ok;
}
ApplyResult apply_game(const Game& g, const Selection& s, const Caps& c) {
    if (!g.unreal()) return apply_other(g, s, c);
    ApplyResult r;
    if (g.config_dir.empty()) { r.ok = false; r.error = L"Surreal doesn't know where this game keeps its settings yet. Start the game once, then come back."; return r; }
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first. It can rewrite its config files when it exits, and settings take effect at the next start."; return r; }
    if (!leave_old_folder(g, r.error)) { r.ok = false; return r; }
    wstr errs;
    std::vector<Entry> es = build_entries(g, s, c, &errs);
    // DeviceProfiles layer: console variables except scalability groups.
    std::vector<Entry> dp;
    if (s.device_profile)
        for (auto& e : es) if (e.cvar && !starts_with_i(e.key, L"sg.")) {
            Entry d = e; d.file = L"DeviceProfiles"; d.section = dp_section(g); d.key = L"+CVars"; d.value = e.key + L"=" + e.value; d.cvar = false;
            dp.push_back(d);
        }
    for (auto& d : dp) es.push_back(d);
    wstr stamp = make_backup(g);
    wstr gf = game_file(g, L".ini");
    mkdirs(parent_of(gf));
    for (auto f : FILES) {
        wstr path = config_file(g, f);
        std::vector<const Entry*> mine;
        for (auto& e : es) if (ieq(e.file, f)) mine.push_back(&e);
        IniText t = load_ini(path);
        std::vector<wstr> lines = t.lines;
        bool had = strip(lines, BEGIN, END);
        restore_off(lines);
        if (mine.empty() && !had) { if (t.existed && is_readonly(path) && ini_read(gf, L"Locked", f) == L"1") set_readonly(path, false); continue; }
        if (!mine.empty()) {
            if (!ieq(f, L"DeviceProfiles")) disable_conflicts(lines, mine);
            // Keep the proof test block last.
            std::vector<wstr> proof;
            for (size_t i = 0; i < lines.size(); ++i) if (starts_with_i(trim(lines[i]), PBEGIN)) { proof.assign(lines.begin() + i, lines.end()); lines.resize(i); break; }
            insert_blocks(lines, mine);
            if (!proof.empty()) { lines.push_back(L""); lines.insert(lines.end(), proof.begin(), proof.end()); }
        }
        if (!t.existed && !mine.empty()) { wstr one = L"1"; ini_write(gf, L"Created", f, &one); }
        bool lock = s.lock_file && g.config_confirmed && !mine.empty() && (ieq(f, L"Engine") || ieq(f, L"DeviceProfiles"));
        if (mine.empty() && only_blank(lines) && ini_read(gf, L"Created", f) == L"1") {
            delete_file(path); ini_write(gf, L"Created", f, nullptr); ini_write(gf, L"Locked", f, nullptr);
            continue;
        }
        if (!write_ini(path, t, lines, lock, r.error)) { r.ok = false; return r; }
        wstr lv = lock ? L"1" : L"0";
        ini_write(gf, L"Locked", f, &lv);
        if (!mine.empty()) r.files.push_back(path);
    }
    // Live mode list (installation itself is done by the app first, with progress).
    // A game update can add anti-cheat later: then the in-game check comes out, whatever the setting says.
    {
        LiveState ls = live_state(g);
        bool on = s.live && g.anticheat.empty();
        wstr le;
        if (on && ls.installed) live_write_list(g, s, es, le);
        else if (!on && (ls.installed || ls.ours)) live_remove(g, le);
        if (!le.empty()) r.error = le;
    }
    r.count = 0;
    for (auto& e : es) if (!ieq(e.file, L"DeviceProfiles")) ++r.count;
    wstr sig = widen(entries_signature(g, s, build_entries(g, s, c))), when = fmt(L"%llu", now_ft()), cnt = fmt(L"%d", r.count);
    ini_write(gf, L"Applied", L"Signature", &sig);
    ini_write(gf, L"Applied", L"When", &when);
    ini_write(gf, L"Applied", L"Count", &cnt);
    if (!stamp.empty()) ini_write(gf, L"Applied", L"Backup", &stamp);
    if (!errs.empty()) r.error = L"Some Advanced lines were skipped:\n" + errs;
    r.summary = r.count ? fmt(L"%d settings written", r.count) : wstr(L"The game's own settings are back");
    log_line(L"Apply " + g.name + L": " + r.summary + (r.error.empty() ? L"" : L" (" + r.error + L")"));
    return r;
}
ApplyResult restore_game(const Game& g, bool remove_live) {
    if (!g.unreal()) return restore_other(g);
    ApplyResult r;
    if (g.config_dir.empty()) return r;
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first."; return r; }
    if (!leave_old_folder(g, r.error)) { r.ok = false; return r; }
    make_backup(g);
    wstr gf = game_file(g, L".ini");
    for (auto f : FILES) {
        wstr path = config_file(g, f);
        IniText t = load_ini(path);
        if (!t.existed) continue;
        std::vector<wstr> lines = t.lines;
        bool a = strip(lines, BEGIN, END), b = strip(lines, PBEGIN, PEND);
        size_t offs = 0; for (auto& l : lines) if (starts_with_i(l, OFF)) ++offs;
        restore_off(lines);
        bool locked = ini_read(gf, L"Locked", f) == L"1";
        if (!a && !b && !offs) { if (locked) set_readonly(path, false); continue; }
        if (only_blank(lines) && ini_read(gf, L"Created", f) == L"1") delete_file(path);
        else if (!write_ini(path, t, lines, false, r.error)) { r.ok = false; return r; }
        if (locked) set_readonly(path, false);
        ini_write(gf, L"Created", f, nullptr); ini_write(gf, L"Locked", f, nullptr);
        r.files.push_back(path);
    }
    if (LiveState ls = live_state(g); remove_live && (ls.installed || ls.ours)) { wstr e; if (!live_remove(g, e)) r.error = e; }
    if (remove_live && mysetup_turn_on(g)) r.files.push_back(config_file(g, L"Engine"));   // My setup's switched-off lines back on
    ini_write(gf, L"Applied", L"Signature", nullptr);
    r.summary = L"The game's own settings are back";
    log_line(L"Restore " + g.name);
    return r;
}

// ---------------------------------------------------------------- proof test: 25% render scale for one start
bool proof_test_on(const Game& g) { if (!g.unreal()) return other_proof_on(g); return !g.config_dir.empty() && has_marker(config_file(g, L"Engine"), PBEGIN); }
bool proof_test(const Game& g, bool on, wstr& err) {
    if (!g.unreal()) return other_proof_test(g, on, err);
    if (g.config_dir.empty()) { err = L"Start the game once first, so Surreal knows where its settings are."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (on) make_backup(g);
    for (const wchar_t* f : { L"Engine", L"DeviceProfiles" }) {
        wstr path = config_file(g, f);
        IniText t = load_ini(path);
        if (!t.existed && (!on || ieq(f, L"DeviceProfiles"))) continue;
        bool locked = is_readonly(path);
        std::vector<wstr> lines = t.lines;
        strip(lines, PBEGIN, PEND);
        if (on) {
            if (!lines.empty()) lines.push_back(L"");
            lines.push_back(PBEGIN);
            if (ieq(f, L"Engine")) { lines.push_back(L"[SystemSettings]"); lines.push_back(L"r.ScreenPercentage=25"); }
            else { lines.push_back(L"[" + dp_section(g) + L"]"); lines.push_back(L"+CVars=r.ScreenPercentage=25"); }
            lines.push_back(PEND);
        }
        if (!write_ini(path, t, lines, locked, err)) return false;
    }
    wstr gf = game_file(g, L".ini");
    wstr when = fmt(L"%llu", now_ft());
    ini_write(gf, L"Proof", L"Since", on ? &when : nullptr);
    return true;
}

// ---------------------------------------------------------------- verification
static bool same_value(const wstr& a, const wstr& b) {
    auto norm = [](wstr v) { v = lower(trim(v)); if (v == L"true") return wstr(L"1"); if (v == L"false") return wstr(L"0"); return v; };
    wstr x = norm(a), y = norm(b);
    bool ok1, ok2;
    double p = to_num(x, &ok1), q = to_num(y, &ok2);
    if (ok1 && ok2) return fabs(p - q) < 1e-3 * std::max(1.0, fabs(p));
    return x == y;
}
bool ini_block_intact(const Game& g) {
    if (!g.unreal()) return other_intact(g);
    wstr p = config_file(g, L"Engine");
    if (!is_file(p)) return !ini_read(game_file(g, L".ini"), L"Applied", L"Signature").empty() ? false : true;
    bool b = has_marker(p, BEGIN), e = has_marker(p, END);
    return b && e;
}
wstr latest_game_log(const Game& g) {
    wstr d = g.saved_dir + L"Logs\\";
    wstr best; unsigned long long bt = 0;
    for (auto& f : list_dir(d, L"*.log")) {
        if (wild(L"*-backup-*", f.c_str()) || wild(L"UE4SS*", f.c_str())) continue;
        unsigned long long t = file_time(d + f);
        if (t > bt) { bt = t; best = d + f; }
    }
    return best;
}
static void count(Report& r) {
    r.confirmed = r.overridden = r.absent = r.unchecked = 0;
    for (auto& row : r.rows) switch (row.stat) {
        case V_CONFIRMED: case V_ALREADY: case V_SET_NO_READBACK: ++r.confirmed; break;
        case V_OVERRIDDEN: case V_STARTUP_MISMATCH: ++r.overridden; break;
        case V_ABSENT: ++r.absent; break;
        default: ++r.unchecked;
    }
}
static void base_rows(Report& r, const std::vector<Entry>& wanted) {
    for (auto& e : wanted) {
        if (ieq(e.file, L"DeviceProfiles")) continue;
        VRow row; row.name = e.key; row.wanted = e.value; row.tweak = e.tweak; row.stat = V_NOT_CHECKED;
        if (!e.cvar) row.note = L"Read from " + e.file + L".ini at startup";
        r.rows.push_back(row);
    }
}
static Report report_from_live(const Game& g, const std::vector<Entry>& wanted, unsigned long long applied) {
    Report r;
    wstr p = live_report_path(g);
    unsigned long long t = file_time(p);
    if (!t || t < applied) return r;
    str raw; if (!read_file(p, raw)) return r;
    std::map<wstr, std::pair<wstr, wstr>> got;   // name -> (value, state)
    for (auto& l : split_lines(raw)) {
        auto f = split(widen(l), L'\t');
        if (f.size() >= 2 && f[0] == L"E") r.engine = f[1];
        if (f.size() >= 5 && f[0] == L"R") got[lower(f[1])] = { f[3], f[4] };
    }
    if (got.empty()) return r;
    r.have = true; r.source = L"the in-game check"; r.when = t;
    base_rows(r, wanted);
    for (auto& row : r.rows) {
        auto it = got.find(lower(row.name));
        if (it == got.end()) continue;
        row.got = it->second.first;
        const wstr& st = it->second.second;
        row.stat = st == L"ok" ? V_CONFIRMED : st == L"absent" ? V_ABSENT : st == L"noread" ? V_SET_NO_READBACK : st == L"startup" ? V_STARTUP_MISMATCH : V_OVERRIDDEN;
        if (st == L"reasserted") { row.stat = V_CONFIRMED; row.note = L"The game changed it; Live mode set it back"; }
        if (st == L"startup") row.note = L"Only read at startup; the game started with a different value";
        if (st == L"absent") row.note = L"This game doesn't have this setting";
        if (st == L"noread") row.note = L"Set; this engine version can't read values back";
    }
    count(r);
    return r;
}
static Report report_from_log(const Game& g, const std::vector<Entry>& wanted, unsigned long long applied) {
    Report r;
    wstr p = latest_game_log(g);
    unsigned long long t = file_time(p);
    if (p.empty() || t < applied) return r;
    str raw; if (!read_file(p, raw)) return r;
    if (raw.size() > (8u << 20)) raw.resize(8u << 20);
    std::map<wstr, wstr> set, ignored;
    for (auto& l8 : split_lines(raw)) {
        if (l8.find("CVar") == str::npos && l8.find("console variable") == str::npos) continue;
        wstr l = widen(l8);
        size_t a = l.find(L"Setting CVar [[");
        if (a != wstr::npos) {
            size_t c = l.find(L':', a + 15), e = l.find(L"]]", a + 15);
            if (c != wstr::npos && e != wstr::npos && c < e) set[lower(l.substr(a + 15, c - a - 15))] = l.substr(c + 1, e - c - 1);
            continue;
        }
        // Setting the console variable 'r.X' with 'SetBySystemSettingsIni' was ignored as it is lower priority than the previous 'SetByCode'
        a = l.find(L"Setting the console variable '");
        if (a != wstr::npos && l.find(L"was ignored") != wstr::npos) {
            size_t e = l.find(L'\'', a + 30);
            size_t w1 = l.find(L"with '", e), w2 = l.find(L"previous '", e);
            if (e == wstr::npos || w1 == wstr::npos || w2 == wstr::npos) continue;
            wstr name = lower(l.substr(a + 30, e - a - 30));
            wstr by = l.substr(w1 + 6, l.find(L'\'', w1 + 6) - w1 - 6), prev = l.substr(w2 + 10, l.find(L'\'', w2 + 10) - w2 - 10);
            bool ours = contains_i(by, L"SystemSettings") || contains_i(by, L"DeviceProfile");
            bool prev_ours = contains_i(prev, L"SystemSettings") || contains_i(prev, L"DeviceProfile") || contains_i(prev, L"Console");
            if (ours && !prev_ours) ignored[name] = prev;
        }
    }
    if (set.empty() && ignored.empty()) return r;
    r.have = true; r.source = L"game log"; r.when = t;
    base_rows(r, wanted);
    for (auto& row : r.rows) {
        wstr n = lower(row.name);
        if (ignored.count(n)) { row.stat = V_OVERRIDDEN; row.note = L"The game sets this itself (" + ignored[n] + L"). Live mode can override it."; continue; }
        auto it = set.find(n);
        if (it != set.end()) { row.got = it->second; row.stat = same_value(it->second, row.wanted) ? V_SET_NO_READBACK : V_OVERRIDDEN; if (row.stat == V_SET_NO_READBACK) row.note = L"Read by the game from Engine.ini"; }
    }
    count(r);
    return r;
}
Report load_report(const Game& g, const std::vector<Entry>& wanted) {
    if (!g.unreal()) return other_report(g, wanted);
    unsigned long long applied = wcstoull(ini_read(game_file(g, L".ini"), L"Applied", L"When", L"0").c_str(), nullptr, 10);
    Report best;
    Report a = report_from_live(g, wanted, applied), b = load_uuu_dump(g, wanted), c = report_from_log(g, wanted, applied);
    if (b.have && b.when < applied) b = Report();
    for (Report* r : { &a, &b, &c }) if (r->have && (!best.have || r->when > best.when)) best = *r;
    if (!best.have) { base_rows(best, wanted); count(best); }
    best.ini_intact = applied == 0 || ini_block_intact(g);
    return best;
}
// Capabilities from the game's log (when it writes one): whether it shipped with ray tracing.
bool caps_from_log(const Game& g, Caps& c) {
    if (!g.unreal()) return false;
    wstr p = latest_game_log(g);
    if (p.empty()) return false;
    str raw; if (!read_file(p, raw)) return false;
    if (raw.size() > (4u << 20)) raw.resize(4u << 20);
    bool changed = false;
    if (raw.find("Ray tracing is enabled") != str::npos || raw.find("RayTracing is enabled") != str::npos) { c.rt = T_YES; changed = true; }
    else if (raw.find("Ray tracing is disabled. Reason: r.RayTracing=0") != str::npos || raw.find("disabled by r.RayTracing") != str::npos) { c.rt = T_NO; changed = true; }
    if (changed) { c.source = L"game log"; c.when = file_time(p); }
    return changed;
}

// ---------------------------------------------------------------- My setup (Unreal games)
// The user's own lines (written by hand or by other tools) are copied out of the game's settings files into
// Data\Games\<id>.mysetup.<File>.ini, with Surreal's blocks left out. Saving only reads the game's files.
// "Game's own" switches those lines off with a comment prefix (kept in the file); "My setup" writes the copy back.
// Mod files (DLLs, paks) are never touched: only the settings files Surreal already manages.
static const wchar_t* MINEOFF = L";Surreal-mine-off: ";
static wstr my_path(const Game& g, const wstr& f, bool prev = false) { return game_file(g, (prev ? L".mysetup-previous." : L".mysetup.") + f + L".ini"); }
static std::vector<wstr> user_lines(const IniText& t) {
    std::vector<wstr> lines = t.lines;
    strip(lines, BEGIN, END);
    strip(lines, PBEGIN, PEND);
    restore_off(lines);
    for (auto& l : lines) if (starts_with_i(l, MINEOFF)) l = l.substr(wcslen(MINEOFF));
    return lines;
}
// Active key=value lines, with their section. [Core.System] (paths the engine writes itself) is left out.
static bool key_line(const wstr& l, const wstr& sec, wstr& k, wstr& v) {
    wstr t = trim(l);
    if (t.empty() || t[0] == L';' || t[0] == L'#' || starts_with_i(t, L"//") || t[0] == L'[') return false;
    if (ieq(sec, L"Core.System") || sec.empty()) return false;
    size_t eq = t.find(L'=');
    if (eq == wstr::npos || eq == 0) return false;
    k = trim(t.substr(0, eq)); v = trim(t.substr(eq + 1));
    return !k.empty();
}
static std::vector<MyLine> parse_my(const wstr& file, const std::vector<wstr>& lines) {
    std::vector<MyLine> out;
    wstr sec;
    for (auto& l : lines) {
        wstr n;
        if (is_header(l, &n)) { sec = n; continue; }
        wstr k, v;
        if (key_line(l, sec, k, v)) out.push_back({ file, sec, k, v });
    }
    return out;
}
std::vector<MyLine> mysetup_lines_now(const Game& g) {
    std::vector<MyLine> all;
    if (!g.unreal() || g.config_dir.empty()) return all;
    for (auto f : FILES) { auto v = parse_my(f, user_lines(load_ini(config_file(g, f)))); all.insert(all.end(), v.begin(), v.end()); }
    return all;
}
MySetup mysetup_load(const Game& g) {
    MySetup m;
    wstr gf = game_file(g, L".ini");
    m.when = wcstoull(ini_read(gf, L"MySetup", L"When", L"0").c_str(), nullptr, 10);
    if (!m.when) return m;
    for (auto f : FILES) {
        wstr p = my_path(g, f);
        if (!is_file(p)) continue;
        m.files.push_back(f);
        auto v = parse_my(f, load_ini(p).lines);
        m.lines.insert(m.lines.end(), v.begin(), v.end());
    }
    m.have = true;
    return m;
}
bool mysetup_save(const Game& g, int& count, wstr& err) {
    count = 0;
    if (!g.unreal()) { err = L"My setup works with Unreal Engine games."; return false; }
    if (g.config_dir.empty()) { err = L"Start the game once so it creates its settings files."; return false; }
    wstr gf = game_file(g, L".ini");
    mkdirs(parent_of(gf));
    // Keep the copy being replaced as the previous one.
    wstr old = ini_read(gf, L"MySetup", L"When");
    if (!old.empty()) {
        for (auto f : FILES) { delete_file(my_path(g, f, true)); if (is_file(my_path(g, f))) copy_file(my_path(g, f), my_path(g, f, true)); }
        ini_write(gf, L"MySetup", L"PreviousWhen", &old);
    }
    for (auto f : FILES) {
        IniText t = load_ini(config_file(g, f));
        std::vector<wstr> lines = user_lines(t);
        wstr p = my_path(g, f);
        if (!t.existed || only_blank(lines)) { delete_file(p); continue; }
        // Nothing of Surreal's in it: keep the file exactly as it is, line ends and blank lines too.
        bool ours = false;
        for (auto& l : t.lines) for (auto m : { BEGIN, PBEGIN, OFF, MINEOFF }) if (starts_with_i(trim(l), m)) ours = true;
        str text = encode_text(ini_join(lines), t.enc);
        if (!ours && !read_file(config_file(g, f), text)) { err = L"Couldn't read " + config_file(g, f); return false; }
        if (!write_file(p, text)) { err = L"Couldn't write " + p; return false; }
        count += (int)parse_my(f, lines).size();
    }
    wstr when = fmt(L"%llu", now_ft());
    ini_write(gf, L"MySetup", L"When", &when);
    log_line(L"My setup saved for " + g.name + fmt(L": %d lines", count));
    settings_changed();
    return true;
}
bool mysetup_put_back_previous(const Game& g, wstr& err) {
    wstr gf = game_file(g, L".ini");
    wstr prev = ini_read(gf, L"MySetup", L"PreviousWhen");
    if (prev.empty()) { err = L"There's no previous copy."; return false; }
    wstr cur = ini_read(gf, L"MySetup", L"When");
    for (auto f : FILES) {   // swap the two copies, so putting back can be undone the same way
        wstr a = my_path(g, f), b = my_path(g, f, true), tmp = a + L".swap";
        delete_file(tmp);
        if (is_file(a)) MoveFileExW(a.c_str(), tmp.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (is_file(b)) MoveFileExW(b.c_str(), a.c_str(), MOVEFILE_REPLACE_EXISTING);
        if (is_file(tmp)) MoveFileExW(tmp.c_str(), b.c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    ini_write(gf, L"MySetup", L"When", &prev);
    ini_write(gf, L"MySetup", L"PreviousWhen", &cur);
    settings_changed();
    return true;
}
static wstr line_sig(const MyLine& l) { return lower(l.file + L"|" + l.section + L"|" + l.key + L"=" + l.value); }
MyState mysetup_state(const Game& g, const MySetup& m) {
    MyState s;
    if (!g.unreal() || g.config_dir.empty()) return s;
    for (auto f : FILES) {
        IniText t = load_ini(config_file(g, f));
        for (auto& l : t.lines) {
            wstr tl = trim(l);
            if (starts_with_i(tl, BEGIN)) s.surreal = true;
            if (starts_with_i(l, MINEOFF)) s.mine_off = true;
        }
    }
    if (m.have) {
        std::multiset<wstr> a, b;
        for (auto& l : m.lines) a.insert(line_sig(l));
        for (auto& l : mysetup_lines_now(g)) b.insert(line_sig(l));
        s.matches = a == b;
    }
    return s;
}
bool mysetup_turn_on(const Game& g) {
    if (!g.unreal() || g.config_dir.empty()) return false;
    bool any = false;
    for (auto f : FILES) {
        wstr path = config_file(g, f);
        IniText t = load_ini(path);
        std::vector<wstr> lines = t.lines;
        bool had = false;
        for (auto& l : lines) if (starts_with_i(l, MINEOFF)) { l = l.substr(wcslen(MINEOFF)); had = true; }
        if (!had) continue;
        bool ro = is_readonly(path);
        wstr e;
        if (write_ini(path, t, lines, ro, e)) any = true;
    }
    return any;
}
bool mysetup_use(const Game& g, bool mine, wstr& err) {
    if (!g.unreal() || g.config_dir.empty()) { err = L"My setup works with Unreal Engine games."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    MySetup m = mysetup_load(g);
    if (!m.have) { err = L"Save My setup first."; return false; }
    make_backup(g);
    if (mine) {
        mysetup_turn_on(g);
        for (auto f : FILES) {
            wstr src = my_path(g, f), dst = config_file(g, f);
            if (!is_file(src)) continue;
            str raw;
            if (!read_file(src, raw)) { err = L"Couldn't read " + src; return false; }
            mkdirs(parent_of(dst));
            set_readonly(dst, false);
            if (!write_file(dst, raw)) { err = L"Couldn't write " + dst + L". Is it open in another program?"; return false; }
        }
        log_line(L"My setup put back for " + g.name);
        return true;
    }
    // Game's own: switch off every saved line that's still in the files (the game's own later lines stay).
    std::multiset<wstr> saved;
    for (auto& l : m.lines) saved.insert(line_sig(l));
    for (auto f : FILES) {
        wstr path = config_file(g, f);
        IniText t = load_ini(path);
        if (!t.existed) continue;
        std::vector<wstr> lines = t.lines;
        wstr sec; bool changed = false;
        for (auto& l : lines) {
            wstr n;
            if (is_header(l, &n)) { sec = n; continue; }
            wstr k, v;
            if (!key_line(l, sec, k, v)) continue;
            auto it = saved.find(line_sig({ f, sec, k, v }));
            if (it == saved.end()) continue;
            saved.erase(it);
            l = MINEOFF + l; changed = true;
        }
        if (!changed) continue;
        bool ro = is_readonly(path);
        if (!write_ini(path, t, lines, false, err)) return false;
        if (ro) set_readonly(path, false);
    }
    log_line(L"My setup switched off for " + g.name);
    return true;
}
// Compare: the saved lines against what Surreal's selected settings would write.
static bool cvar_sec(const wstr& sec) { return ieq(sec, L"SystemSettings") || ieq(sec, L"ConsoleVariables"); }
static bool same_val(const wstr& a, const wstr& b) { return same_value(a, b); }
std::vector<CmpRow> mysetup_compare(const Game& g, const MySetup& m, const Selection& s, const Caps& c) {
    std::vector<CmpRow> rows;
    std::vector<Entry> rec = build_entries(g, s, c);
    // Keys Surreal knows, from every choice in the catalog.
    std::map<wstr, int> known;
    for (int i = 0; i < TWEAK_COUNT; ++i) {
        const Tweak& t = TWEAKS[i];
        if (!tweak_for_game(t, g)) continue;
        for (int ch = 1; ch < t.count(); ++ch) if (t.ch[ch].lines) {
            std::vector<Entry> es; parse_lines(t.ch[ch].lines, g, t.id, es, nullptr);
            for (auto& e : es) known.emplace(lower(e.key), i);
        }
    }
    std::vector<bool> used(rec.size(), false);
    for (auto& l : m.lines) {
        CmpRow r;
        r.file = l.file; r.section = l.section; r.key = l.key; r.mine = l.value;
        r.cvar = cvar_sec(l.section);
        if (ieq(l.file, L"DeviceProfiles") && ieq(l.key, L"+CVars")) {   // +CVars=r.X=1 is a console variable too
            size_t eq = l.value.find(L'=');
            if (eq != wstr::npos) { r.key = trim(l.value.substr(0, eq)); r.mine = trim(l.value.substr(eq + 1)); r.cvar = true; }
        }
        r.kind = CMP_MINE;
        bool arr = !r.key.empty() && (r.key[0] == L'+' || r.key[0] == L'-' || r.key[0] == L'!' || r.key[0] == L'.');
        for (size_t i = 0; i < rec.size() && !arr; ++i) {
            if (used[i] || !ieq(rec[i].key, r.key)) continue;
            bool same_place = r.cvar ? rec[i].cvar || cvar_sec(rec[i].section) : ieq(rec[i].file, l.file) && ieq(rec[i].section, l.section);
            if (!same_place) continue;
            used[i] = true; r.rec = rec[i].value; r.tweak = rec[i].tweak;
            r.kind = same_val(r.mine, r.rec) ? CMP_SAME : CMP_DIFF;
            break;
        }
        rows.push_back(r);
    }
    for (size_t i = 0; i < rec.size(); ++i) {
        if (used[i]) continue;
        CmpRow r;
        r.kind = CMP_REC; r.file = rec[i].file; r.section = rec[i].section; r.key = rec[i].key; r.rec = rec[i].value; r.tweak = rec[i].tweak; r.cvar = rec[i].cvar;
        rows.push_back(r);
    }
    for (auto& r : rows) {
        int ti = r.tweak.empty() ? -1 : tweak_index(r.tweak.c_str());
        if (ti < 0) { auto it = known.find(lower(r.key)); if (it != known.end()) ti = it->second; }
        if (ti >= 0) { r.title = TWEAKS[ti].title; r.def = TWEAKS[ti].ch[0].label; if (r.tweak.empty()) r.tweak = TWEAKS[ti].id; }
    }
    std::stable_sort(rows.begin(), rows.end(), [](const CmpRow& a, const CmpRow& b) { return a.kind < b.kind; });
    return rows;
}
wstr mysetup_custom_line(const CmpRow& r) {
    if (r.cvar) return r.key + L"=" + r.mine;
    return L"[" + r.file + L":" + r.section + L"] " + r.key + L"=" + r.mine;
}
