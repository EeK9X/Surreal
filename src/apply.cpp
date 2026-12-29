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
static const wchar_t* MINEOFF = L";Surreal-mine-off: ";   // a line My setup switched off

wstr config_file(const Game& g, const wstr& name) { return g.config_dir + name + L".ini"; }

wstr couldnt_read(const wstr& p) { return L"Couldn't read " + p + L". Is it open in another program?"; }
bool TextFile::load(const wstr& p, wstr& err) {
    *this = TextFile(); path = p;
    str raw;
    if (p.empty() || !exists(p)) return true;
    if (!read_file(p, raw)) { err = couldnt_read(p); return false; }
    existed = true;
    wstr w = decode_text(raw, &enc);
    crlf = w.find(L"\r\n") != wstr::npos || w.find(L'\n') == wstr::npos;
    final_nl = w.empty() || w.back() == L'\n';
    lines = split(w, L'\n');
    if (final_nl) lines.pop_back();
    else if (crlf) lines.back() += L'\r';   // off again in bytes(), unless a line comes after it
    // Big-endian UTF-16, or half a character at the end.
    if (raw.compare(0, 2, "\xFE\xFF") == 0 || bytes() != raw) { foreign = true; err = p + L" is in a text format Surreal can't write back, so it leaves the file alone."; return false; }
    return true;
}
str TextFile::bytes() const {
    wstr o;
    for (size_t i = 0; i < lines.size(); ++i) { o += lines[i]; if (i + 1 < lines.size() || final_nl) o += L'\n'; }
    if (!final_nl && crlf && !o.empty() && o.back() == L'\r') o.pop_back();
    return encode_text(o, enc);
}
void TextFile::insert(size_t at, const std::vector<wstr>& texts) {
    std::vector<wstr> add;
    for (auto& t : texts) add.push_back(crlf ? t + L"\r" : t);
    lines.insert(lines.begin() + at, add.begin(), add.end());
}
bool TextFile::blank() const {
    for (auto& l : lines) if (!trim(l).empty()) return false;
    return true;
}
static bool is_header(const wstr& l, wstr* name = nullptr) {
    wstr t = trim(l);
    if (t.size() < 3 || t[0] != L'[' || t.back() != L']') return false;
    if (name) *name = t.substr(1, t.size() - 2);
    return true;
}
// Loads one of a game's settings files. False with an error: stop. False without: a file Surreal can't write and has nothing in, to skip.
static bool load_config(TextFile& t, const Game& g, const wstr& f, bool wanted, wstr& err) {
    if (t.load(config_file(g, f), err)) return true;
    bool ours = wanted || !t.foreign;
    for (auto& l : t.lines) if (l.find(L"Surreal") != wstr::npos) ours = true;
    if (!ours) err.clear();
    return false;
}
static bool begins(const wstr& l, const wchar_t* mark) { return starts_with_i(trim(l), mark); }
// A line that means something only together with the section above it, also when it's switched off.
static bool is_setting(const wstr& l) {
    wstr t = trim(starts_with_i(l, OFF) ? l.substr(wcslen(OFF)) : starts_with_i(l, MINEOFF) ? l.substr(wcslen(MINEOFF)) : l);
    return !t.empty() && t[0] != L';' && t[0] != L'#' && t[0] != L'[' && !starts_with_i(t, L"//");
}
// Takes the block(s) with these markers out, and nothing else.
static bool strip(std::vector<wstr>& lines, const wchar_t* b, const wchar_t* e) {
    const size_t n = lines.size();
    auto block_at = [&](size_t i) { return i < n && (begins(lines[i], BEGIN) || begins(lines[i], PBEGIN)); };
    auto end_after = [&](size_t i) { for (; i < n && !block_at(i); ++i) if (ieq(trim(lines[i]), e)) return i; return n; };
    std::vector<wstr> out;
    bool found = false;
    for (size_t i = 0; i < n; ) {
        if (!begins(lines[i], b)) { if (!ieq(trim(lines[i]), e)) out.push_back(lines[i]); ++i; continue; }
        found = true;
        size_t head = i + 1, stop = end_after(head);
        // Up to 1.8.5 a block for the file's last section could end up inside the one for a new section, right after its first line.
        if (stop == n && block_at(head)) if (size_t in = end_after(head + 1); in + 1 < n && is_header(lines[in + 1])) { head = in + 1; stop = end_after(head); }
        bool own_section = head < n && is_header(lines[head]);
        // Without its end marker a block is only the lines Surreal can have written: settings without a gap.
        if (stop < n) ++stop;
        else for (stop = own_section ? head + 1 : i + 1; stop < n && is_setting(lines[stop]) && !starts_with_i(lines[stop], OFF) && !starts_with_i(lines[stop], MINEOFF); ) ++stop;
        // The user's lines after the block belong to its section: they keep the header.
        if (own_section) for (size_t j = stop; j < n && !is_header(lines[j]) && !block_at(j); ++j) if (is_setting(lines[j])) { out.push_back(lines[head]); break; }
        i = stop;
    }
    lines = out;
    return found;
}
static bool switch_on(std::vector<wstr>& lines, const wchar_t* prefix) {
    bool any = false;
    for (auto& l : lines) if (starts_with_i(l, prefix)) { l = l.substr(wcslen(prefix)); any = true; }
    return any;
}
// The lines without Surreal, apart from the ones My setup switched off. True: there was a block with settings.
static bool without_surreal(std::vector<wstr>& lines) {
    bool had = strip(lines, BEGIN, END);
    strip(lines, PBEGIN, PEND);
    switch_on(lines, OFF);
    return had;
}
static bool has(const TextFile& t, const wchar_t* mark) {
    for (auto& l : t.lines) if (begins(l, mark)) return true;
    return false;
}
// For what the window shows: a file that can't be read right now counts as empty.
static TextFile peek(const wstr& path) { TextFile t; wstr e; t.load(path, e); return t; }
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
static void insert_blocks(TextFile& t, const std::vector<const Entry*>& es) {
    std::vector<wstr> order;   // sections in first-seen order
    for (auto* e : es) { bool seen = false; for (auto& o : order) if (ieq(o, e->section)) seen = true; if (!seen) order.push_back(e->section); }
    // Sections the file has first: later, its last one would run into the block of a new one.
    for (bool fresh : { false, true }) for (auto& sec : order) {
        int last = -1;
        for (size_t i = 0; i < t.lines.size(); ++i) { wstr n; if (is_header(t.lines[i], &n) && ieq(n, sec)) last = (int)i; }
        if (fresh ? last >= 0 : last < 0) continue;
        std::vector<wstr> block = { BEGIN };
        if (fresh) block.push_back(L"[" + sec + L"]");
        for (auto* e : es) if (ieq(e->section, sec)) block.push_back(e->key + L"=" + e->value);
        block.push_back(END);
        size_t j = t.lines.size();
        if (!fresh) {
            j = last + 1;
            while (j < t.lines.size() && !is_header(t.lines[j])) ++j;
            while (j > (size_t)last + 1 && trim(t.lines[j - 1]).empty()) --j;
        }
        t.insert(j, block);
    }
}

// ---------------------------------------------------------------- writing
struct FileChange { wstr path; str now; bool gone = false, readonly = false; };
static bool put(const FileChange& c) {
    bool ok = c.gone ? delete_file(c.path) : write_file(c.path, c.now);
    if (ok && !c.gone) set_readonly(c.path, c.readonly);
    return ok;
}
// All of the changes or none: when one fails, the files before it get their old content back.
static bool commit(const std::vector<FileChange>& changes, wstr& err) {
    std::vector<FileChange> before;
    for (auto& c : changes) {
        FileChange b; b.path = c.path; b.gone = !exists(c.path); b.readonly = is_readonly(c.path);
        if (!b.gone && !read_file(c.path, b.now)) { err = couldnt_read(c.path); return false; }
        before.push_back(b);
    }
    for (size_t i = 0; i < changes.size(); ++i) {
        const FileChange& c = changes[i], & b = before[i];
        if (c.gone == b.gone && c.now == b.now) { if (!c.gone && c.readonly != b.readonly) set_readonly(c.path, c.readonly); continue; }
        if (put(c)) continue;
        err = L"Couldn't write " + c.path + L". Is it open in another program?";
        set_readonly(c.path, b.readonly);
        for (; i-- > 0; ) if (!put(before[i])) err += L"\n\n" + before[i].path + L" couldn't be put back. A copy is in Surreal's backups.";
        log_line(err);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------- backups
wstr backups_dir(const Game& g) { return g_data_dir + L"Backups\\" + safe_id(g.id) + L"\\"; }
std::vector<wstr> list_backups(const Game& g) {
    auto v = list_dir(backups_dir(g), L"2*", true, false);   // dated folders only (not ShaderCache)
    std::sort(v.begin(), v.end(), std::greater<wstr>());
    return v;
}
// Unity and Frostbite files carry no markers: what Surreal changed in them is only in this record.
static const wchar_t* ORIG = L"changed-lines.txt";
static wstr orig_file(const Game& g) { return game_file(g, L".orig.txt"); }
static const wchar_t* FILES[] = { L"Engine", L"Game", L"Input", L"Scalability", L"DeviceProfiles" };
bool make_backup(const Game& g, wstr& err) {
    std::vector<std::pair<wstr, str>> files;
    wstr where;
    for (auto& [name, p] : backup_files(g)) {
        if (!is_file(p)) continue;
        str raw; if (!read_file(p, raw)) { err = couldnt_read(p); return false; }
        files.push_back({ name, raw }); where += p + L"\r\n";
    }
    if (files.empty()) return true;
    files.push_back({ L"where.txt", narrow(where) });
    if (str rec; is_file(orig_file(g))) {   // goes back with the files, so their changes can still be undone
        if (!read_file(orig_file(g), rec)) { err = couldnt_read(orig_file(g)); return false; }
        files.push_back({ ORIG, rec });
    }
    SYSTEMTIME t; GetLocalTime(&t);
    wstr stamp = fmt(L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    if (wstr fixed = env(L"SURREAL_TEST_BACKUP_STAMP"); !fixed.empty()) stamp = fixed;   // tests: two applies in one second
    // Two applies within the same second get their own folders (-2, -3...), so a backup is never overwritten.
    wstr base = stamp;
    for (int n = 2; is_dir(backups_dir(g) + stamp); ++n) stamp = base + fmt(L"-%d", n);
    wstr dir = backups_dir(g) + stamp + L"\\";
    for (auto& [name, raw] : files) if (!write_file(dir + name, raw)) {
        delete_tree(no_slash(dir));
        err = L"Couldn't make a backup in " + backups_dir(g) + L", so nothing was changed. Is the disk full?";
        return false;
    }
    // Keep the 15 newest, and this one whatever the PC's clock says.
    auto all = list_backups(g);
    for (size_t i = 15; i < all.size(); ++i) if (all[i] != stamp) delete_tree(backups_dir(g) + all[i]);
    return true;
}
static wstr name_only(const wstr& p) { wstr f = file_part(p); return f.substr(0, f.rfind(L'.')); }   // Engine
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
    ApplyResult u = restore_game(g);   // makes the backup of the current files
    if (!u.ok) { err = u.error; return false; }
    err = u.error;
    wstr gf = game_file(g, L".ini"), one = L"1", e;
    std::vector<FileChange> changes;
    if (has_rec) changes.push_back({ orig_file(g), rec });
    for (auto& [dst, raw] : back) {
        changes.push_back({ dst, raw, false, is_readonly(dst) });
        if (!g.unreal()) continue;
        TextFile t; t.lines = split(decode_text(raw, &t.enc), L'\n');   // a file that held only Surreal's lines is one it created
        if (without_surreal(t.lines) && t.blank()) ini_write(gf, L"Created", name_only(dst), &one);
    }
    if (!commit(changes, e)) { err = e + L"\n\nSurreal's settings are out of the game now; press Apply to put them back."; return false; }
    return true;
}

// ---------------------------------------------------------------- apply / restore
static bool any_file_has(const Game& g, const wchar_t* mark) {
    if (g.config_dir.empty()) return false;
    for (auto f : FILES) {
        TextFile t; wstr e;
        if (t.load(config_file(g, f), e) || t.foreign ? has(t, mark) : !ini_read(game_file(g, L".ini"), L"Applied", L"Signature").empty()) return true;   // can't be read now: uninstall must not forget it
    }
    return false;
}
bool has_surreal_blocks(const Game& g) { return g.unreal() ? any_file_has(g, BEGIN) : other_has_changes(g); }
static wstr dp_section(const Game& g) { return (ieq(g.platform, L"WinGDK") ? L"WinGDK" : L"Windows") + wstr(L" DeviceProfile"); }

static const wchar_t* NO_RECORD = L"Surreal couldn't write in its Data folder, so nothing was changed. Is the disk full?";
bool remember_game(const Game& g, wstr& err) {
    wstr f = game_file(g, L".ini");
    bool ok = true;
    auto gput = [&](const wchar_t* k, const wstr& v) { ok = ok && ini_write(f, L"Game", k, &v); };
    gput(L"Id", g.id); gput(L"Name", g.name); gput(L"Exe", g.exe); gput(L"BinDir", g.bin_dir); gput(L"ConfigDir", g.config_dir);
    gput(L"SavedDir", g.saved_dir); gput(L"Platform", g.platform); gput(L"Project", g.project); gput(L"InstallDir", g.install_dir);
    gput(L"Engine", fmt(L"%d", g.engine)); gput(L"DataDir", g.data_dir);
    if (!ok) err = NO_RECORD;
    return ok;
}
// Was this file read-only before Surreal? Locked says what Surreal did to it: 1 locked, 0 left alone.
static bool users_readonly(const Game& g, const wchar_t* f, bool had_block) {
    wstr locked = ini_read(game_file(g, L".ini"), L"Locked", f);
    return is_readonly(config_file(g, f)) && locked != L"1" && (!locked.empty() || !had_block);
}
static void drop_notes(const Game& g) { for (auto f : FILES) for (auto sec : { L"Created", L"Locked" }) ini_write(game_file(g, L".ini"), sec, f, nullptr); }
// Takes Surreal's lines out of the files, and turns the lines My setup switched off back on.
static bool take_out(const Game& g, std::vector<wstr>& files, wstr& err) {
    wstr gf = game_file(g, L".ini");
    std::vector<FileChange> changes;
    for (auto f : FILES) {
        TextFile t; if (!load_config(t, g, f, false, err)) { if (err.empty()) continue; return false; }
        if (!t.existed) continue;
        FileChange c; c.path = t.path;
        str before = t.bytes();
        bool had = without_surreal(t.lines);
        switch_on(t.lines, MINEOFF);
        c.readonly = users_readonly(g, f, had);
        c.now = t.bytes();
        if (c.now != before) files.push_back(c.path);
        if (c.now != before && t.blank() && ini_read(gf, L"Created", f) == L"1") { c.gone = true; c.now.clear(); }
        changes.push_back(c);
    }
    if (!make_backup(g, err) || !commit(changes, err)) return false;
    drop_notes(g);   // last: until then the old notes hold
    return true;
}
static void add_proof(TextFile& t, const Game& g, const wstr& f) {
    bool engine = ieq(f, L"Engine");
    t.insert(t.lines.size(), { PBEGIN, engine ? wstr(L"[SystemSettings]") : L"[" + dp_section(g) + L"]", engine ? L"r.ScreenPercentage=25" : L"+CVars=r.ScreenPercentage=25", PEND });
}
// The settings folder changed since the last Apply (another one was picked, or the game moved it): take Surreal's lines out of the old one.
static bool leave_old_folder(const Game& g, wstr& err) {
    Game old = g;
    old.config_dir = ini_read(game_file(g, L".ini"), L"Game", L"ConfigDir");
    if (!g.unreal() || old.config_dir.empty() || ieq(old.config_dir, g.config_dir)) return true;
    std::vector<wstr> files;
    if (any_file_has(old, BEGIN) || any_file_has(old, PBEGIN) || any_file_has(old, trim(MINEOFF).c_str())) return take_out(old, files, err);
    drop_notes(old);
    return true;
}
bool settle_folder(const Game& g, wstr& err) { return leave_old_folder(g, err) && remember_game(g, err); }
ApplyResult apply_game(const Game& g, const Selection& s, const Caps& c) {
    if (!g.unreal()) return apply_other(g, s, c);
    ApplyResult r;
    if (g.config_dir.empty()) { r.ok = false; r.error = L"Start the game once first, so Surreal can find its settings."; return r; }
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first. Settings take effect at its next start."; return r; }
    if (!settle_folder(g, r.error)) { r.ok = false; return r; }
    program_read(g);
    if (!program_known(g))
        for (int i = 0; i < TWEAK_COUNT; ++i) if (auto it = s.pick.find(TWEAKS[i].id); (TWEAKS[i].flags & F_KEEP) && it != s.pick.end() && it->second > 0) {
            r.ok = false; r.error = L"Surreal can't read this game's program. If it's updating, try again afterwards."; return r;
        }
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
    wstr gf = game_file(g, L".ini");
    std::vector<FileChange> changes;
    struct Note { const wchar_t* sec; wstr file, v; };   // a Created or Locked line to change; empty: goes
    std::vector<Note> notes;
    auto note = [&](const wchar_t* sec, const wstr& f, const wstr& v) { notes.push_back({ sec, f, v }); };
    for (auto f : FILES) {
        std::vector<const Entry*> mine;
        for (auto& e : es) if (ieq(e.file, f)) mine.push_back(&e);
        TextFile t; if (!load_config(t, g, f, !mine.empty(), r.error)) { if (r.error.empty()) continue; r.ok = false; return r; }
        if (mine.empty() && !t.existed) continue;
        bool proof = has(t, PBEGIN), had = without_surreal(t.lines);
        if (!mine.empty()) {
            if (!ieq(f, L"DeviceProfiles")) disable_conflicts(t.lines, mine);
            insert_blocks(t, mine);
            r.files.push_back(t.path);
        }
        if (proof) add_proof(t, g, f);   // always the last block, so it beats Surreal's own render scale
        FileChange c; c.path = t.path; c.now = t.bytes();
        bool users = users_readonly(g, f, had), lock = s.lock_file && g.config_confirmed && !mine.empty() && (ieq(f, L"Engine") || ieq(f, L"DeviceProfiles"));
        c.readonly = lock || users;
        c.gone = had && t.blank() && ini_read(gf, L"Created", f) == L"1";
        if (c.gone) { c.now.clear(); note(L"Created", f, L""); }
        if (!t.existed) note(L"Created", f, L"1");
        note(L"Locked", f, mine.empty() ? L"" : lock && !users ? L"1" : L"0");
        changes.push_back(c);
    }
    // The notes go first, so whatever happens Surreal knows which files it made and locked.
    auto write_notes = [&] {
        bool ok = true;
        for (auto& [sec, f, v] : notes) {
            wstr was = ini_read(gf, sec, f);
            if (was != v) ok = ini_write(gf, sec, f, v.empty() ? nullptr : &v) && ok;
            v = was;   // for writing the old ones back
        }
        return ok;
    };
    bool noted = make_backup(g, r.error);
    if (noted && !write_notes()) { r.error = NO_RECORD; write_notes(); noted = false; }
    if (!noted || !commit(changes, r.error)) { if (noted) write_notes(); r.ok = false; r.files.clear(); return r; }
    // Live mode list (installation itself is done by the app first, with progress).
    // A game update can add anti-cheat later: then the in-game check comes out, whatever the setting says.
    {
        LiveState ls = live_state(g);
        bool on = s.live && live_allowed(g);
        wstr le;
        if (on && ls.installed) live_write_list(g, s, es, le);
        else if (!on && ls.present()) live_remove(g, le);
        r.error = le;
        if (!set_movies(g, effective_choice(TWEAKS[tweak_index("intros")], s, g, c) > 0, le)) r.error += (r.error.empty() ? L"" : L"\n\n") + le;
    }
    for (auto& e : es) if (!ieq(e.file, L"DeviceProfiles")) ++r.count;
    wstr sig = L"1", when = fmt(L"%llu", now_ft());   // Signature: only whether it's there counts
    ini_write(gf, L"Applied", L"Signature", &sig);
    ini_write(gf, L"Applied", L"When", &when);
    if (!errs.empty()) r.error += (r.error.empty() ? L"" : L"\n\n") + wstr(L"Some Advanced lines were skipped:\n") + errs;
    r.summary = r.count ? fmt(L"%d settings written", r.count) : wstr(L"The game's own settings are back");
    log_line(L"Apply " + g.name + L": " + r.summary + (r.error.empty() ? L"" : L" (" + r.error + L")"));
    return r;
}
ApplyResult restore_game(const Game& g) {
    if (!g.unreal()) return restore_other(g);
    ApplyResult r;
    if (g.config_dir.empty()) return r;
    if (game_running(g)) { r.ok = false; r.error = L"Close the game first."; return r; }
    if (!set_movies(g, false, r.error)) { r.ok = false; return r; }
    if (!game_hdr_back(g)) { r.ok = false; r.error = L"Surreal couldn't put the game's own HDR setting back."; return r; }
    if (!leave_old_folder(g, r.error) || !take_out(g, r.files, r.error)) { r.ok = false; r.files.clear(); return r; }
    if (LiveState ls = live_state(g); ls.present()) { wstr e; if (!live_remove(g, e)) r.error = e; }
    ini_write(game_file(g, L".ini"), L"Applied", L"Signature", nullptr);
    r.summary = L"The game's own settings are back";
    log_line(L"Restore " + g.name);
    return r;
}

// ---------------------------------------------------------------- proof test: 25% render scale for one start
bool proof_test_on(const Game& g) { return g.unreal() ? any_file_has(g, PBEGIN) : other_proof_on(g); }
bool proof_test(const Game& g, bool on, wstr& err) {
    if (!g.unreal()) return other_proof_test(g, on, err);
    if (g.config_dir.empty()) { err = L"Start the game once first, so Surreal knows where its settings are."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (on && !settle_folder(g, err)) return false;   // so uninstall can turn the test off even if nothing was applied
    wstr gf = game_file(g, L".ini"), one = L"1";
    std::vector<FileChange> changes;
    for (const wchar_t* f : { L"Engine", L"DeviceProfiles" }) {
        TextFile t; if (!load_config(t, g, f, on, err)) { if (err.empty()) continue; return false; }
        if (!t.existed && (!on || ieq(f, L"DeviceProfiles"))) continue;
        if (!t.existed && !ini_write(gf, L"Created", f, &one)) { err = NO_RECORD; return false; }
        strip(t.lines, PBEGIN, PEND);
        if (on) add_proof(t, g, f);
        FileChange c; c.path = t.path; c.now = t.bytes(); c.readonly = is_readonly(t.path);
        if (!on && t.blank() && ini_read(gf, L"Created", f) == L"1") { c.gone = true; c.now.clear(); }
        changes.push_back(c);
    }
    if ((on && !make_backup(g, err)) || !commit(changes, err)) return false;
    if (!live_pause_scale(g, on)) { err = L"Couldn't write the in-game check's list in the game folder."; return false; }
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
    TextFile t = peek(p);
    return has(t, BEGIN) && has(t, END);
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
        case V_CONFIRMED: case V_SET_NO_READBACK: ++r.confirmed; break;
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
static wstr my_path(const Game& g, const wstr& f, bool prev = false) { return game_file(g, (prev ? L".mysetup-previous." : L".mysetup.") + f + L".ini"); }
static std::vector<wstr> user_lines(TextFile t) {
    without_surreal(t.lines);
    switch_on(t.lines, MINEOFF);
    return t.lines;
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
    for (auto f : FILES) { auto v = parse_my(f, user_lines(peek(config_file(g, f)))); all.insert(all.end(), v.begin(), v.end()); }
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
        auto v = parse_my(f, peek(p).lines);
        m.lines.insert(m.lines.end(), v.begin(), v.end());
    }
    m.have = true;
    return m;
}
bool mysetup_save(const Game& g, int& count, wstr& err) {
    count = 0;
    if (!g.unreal()) { err = L"My setup works with Unreal Engine games."; return false; }
    if (g.config_dir.empty()) { err = L"Start the game once so it creates its settings files."; return false; }
    wstr gf = game_file(g, L".ini"), old = ini_read(gf, L"MySetup", L"When");
    std::vector<FileChange> now, prev;   // everything is read before anything is written
    bool same = !old.empty();
    for (auto f : FILES) {
        TextFile t; if (!load_config(t, g, f, false, err)) { if (!err.empty()) return false; t = TextFile(); }
        t.lines = user_lines(t);
        FileChange n, p; n.path = my_path(g, f); p.path = my_path(g, f, true);
        n.gone = !t.existed || t.blank();
        if (!n.gone) n.now = t.bytes();
        p.gone = !is_file(n.path);
        if (!p.gone && !read_file(n.path, p.now)) { err = couldnt_read(n.path); return false; }
        if (p.gone != n.gone || p.now != n.now) same = false;
        now.push_back(n); prev.push_back(p);
        count += (int)parse_my(f, t.lines).size();
    }
    // The copy being replaced becomes the previous one, unless it's the same.
    if (!old.empty() && !same) {
        if (!commit(prev, err)) return false;
        ini_write(gf, L"MySetup", L"PreviousWhen", &old);
    }
    if (!commit(now, err)) return false;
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
    std::multiset<wstr> saved, now;
    for (auto f : FILES) {
        TextFile t = peek(config_file(g, f));
        for (auto& l : t.lines) {
            if (begins(l, BEGIN)) s.surreal = true;
            if (starts_with_i(l, MINEOFF)) s.mine_off = true;
        }
        if (m.have) for (auto& l : parse_my(f, user_lines(t))) now.insert(line_sig(l));
    }
    for (auto& l : m.lines) saved.insert(line_sig(l));
    s.matches = m.have && saved == now;
    return s;
}
bool mysetup_use(const Game& g, bool mine, wstr& err) {
    if (!g.unreal() || g.config_dir.empty()) { err = L"My setup works with Unreal Engine games."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    MySetup m = mysetup_load(g);
    if (!m.have) { err = L"Save My setup first."; return false; }
    if (!settle_folder(g, err)) return false;
    std::multiset<wstr> saved;
    for (auto& l : m.lines) saved.insert(line_sig(l));
    std::vector<FileChange> changes;
    for (auto f : FILES) {
        TextFile t; if (!load_config(t, g, f, false, err)) { if (err.empty()) continue; return false; }
        FileChange c; c.path = t.path; c.readonly = is_readonly(t.path);
        if (mine && is_file(my_path(g, f))) {
            if (!read_file(my_path(g, f), c.now)) { err = couldnt_read(my_path(g, f)); return false; }
            changes.push_back(c);
            continue;
        }
        if (mine) { if (!switch_on(t.lines, MINEOFF)) continue; }
        else {   // Game's own: switch off every saved line that's still in the files (the game's own later lines stay)
            wstr sec;
            for (auto& l : t.lines) {
                wstr n, k, v;
                if (is_header(l, &n)) { sec = n; continue; }
                if (!key_line(l, sec, k, v)) continue;
                auto it = saved.find(line_sig({ f, sec, k, v }));
                if (it != saved.end()) { saved.erase(it); l = MINEOFF + l; }
            }
            if (!t.existed) continue;
        }
        c.now = t.bytes();
        changes.push_back(c);
    }
    if (!make_backup(g, err) || !commit(changes, err)) return false;
    log_line((mine ? L"My setup put back for " : L"My setup switched off for ") + g.name);
    return true;
}
// Compare: the saved lines against what Surreal's selected settings would write.
static bool cvar_sec(const wstr& sec) { return ieq(sec, L"SystemSettings") || ieq(sec, L"ConsoleVariables"); }
std::vector<CmpRow> mysetup_compare(const Game& g, const MySetup& m, const Selection& s, const Caps& c) {
    std::vector<CmpRow> rows;
    std::vector<Entry> rec = build_entries(g, s, c);
    // Keys Surreal knows, from every choice in the catalog.
    std::map<wstr, int> known;
    for (int i = 0; i < TWEAK_COUNT; ++i) {
        const Tweak& t = TWEAKS[i];
        if (!tweak_for_game(t, g)) continue;
        for (int ch = 1; ch < t.count(); ++ch) {
            std::vector<Entry> es; parse_lines(choice_lines(t, ch, g), g, t.id, es, nullptr);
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
            r.kind = same_value(r.mine, r.rec) ? CMP_SAME : CMP_DIFF;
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
