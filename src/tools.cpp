// Surreal: SCSKiller (shader pre-compiling, GPL, separate app driven through its CLI) and
// Universal Unreal Engine Unlocker (UUU, closed source, free for UE 4.15 to 4.26: Surreal finds it, hands it the commands and reads its dump).
#include "surreal.h"

// ---------------------------------------------------------------- SCSKiller
wstr scs_folder() {
    std::vector<wstr> c;
    wstr saved = ini_read(app_ini(), L"Tools", L"SCSKiller");
    if (!saved.empty()) c.push_back(with_slash(saved));
    wstr la = local_appdata();
    c.push_back(la + L"\\SCSKiller\\current\\"); c.push_back(la + L"\\SCSKiller\\"); c.push_back(la + L"\\Programs\\SCSKiller\\");
    for (auto& d : c) {
        if (is_file(d + L"current\\cli\\scskiller.exe")) return d + L"current\\";
        if (is_file(d + L"cli\\scskiller.exe") || is_file(d + L"SCSKiller.exe")) return d;
    }
    return wstr();
}
wstr scs_cli() { wstr d = scs_folder(); return d.empty() || !is_file(d + L"cli\\scskiller.exe") ? wstr() : d + L"cli\\scskiller.exe"; }
static bool scs_console(const wstr& cmdline, bool admin, wstr& err) {
    wstr d = scs_folder();
    wstr cmd = L"/k \"title SCSKiller & " + cmdline + L"\"";
    bool ok = admin ? run_elevated(system_exe(L"cmd.exe"), cmd, d) : open_shell(system_exe(L"cmd.exe"), cmd);
    if (!ok) err = L"Couldn't open SCSKiller.";
    return ok;
}
// What the command window runs: a scan first, so a new install or a game update is known. Games SCSKiller can't find by itself are added.
wstr scs_command(const Game& g, const wstr& cli) {
    wstr target, q = L"\"" + cli + L"\"";
    if (g.store == ST_STEAM && !g.steam_appid.empty()) target = L"steam:" + g.steam_appid;
    else for (wchar_t c : g.name) if (c >= L' ' && c != L'"' && c != L'%') target += c;   // the store's files name the game, and it goes inside quotes here
    wstr cmd = q + L" scan";
    if (g.store == ST_MANUAL || g.store == ST_XBOX) cmd += L" && " + q + L" add \"" + g.exe + L"\" \"" + no_slash(g.install_dir) + L"\"";
    return cmd + L" && " + q + L" compile \"" + target + L"\"";
}
bool scs_compile(const Game& g, wstr& err) {
    wstr cli = scs_cli();
    if (cli.empty()) {
        wstr d = scs_folder();
        if (!d.empty() && is_file(d + L"SCSKiller.exe")) { open_shell(d + L"SCSKiller.exe"); err = L"This SCSKiller copy can't be driven by Surreal. Queue the game in its window."; return false; }
        err = L"SCSKiller isn't installed."; return false;
    }
    if (game_running(g)) { err = L"Close the game first. SCSKiller compiles while the game is closed."; return false; }
    return scs_console(scs_command(g, cli), false, err);
}
bool scs_cache_size(wstr& err) {
    wstr cli = scs_cli();
    if (cli.empty()) { err = L"SCSKiller isn't installed."; return false; }
    return scs_console(L"\"" + cli + L"\" cache set 100", true, err);
}

// ---------------------------------------------------------------- DLSSX
const wchar_t* const DLSSX_MIN = L"2.8.3";
wstr dlssx_exe() {
    wstr p = ini_read(app_ini(), L"Tools", L"DLSSX");
    return !p.empty() && is_file(p) ? p : wstr();
}
wstr dlssx_version(const wstr& exe) {   // "2.8.3": Windows adds a fourth number that updates don't use
    auto v = split(file_version(exe), L'.');
    return v.size() < 3 ? wstr() : v[0] + L"." + v[1] + L"." + v[2];
}
bool dlssx_run(const wstr& exe, const Game& g, const wstr& command, std::vector<wstr>& lines, wstr& err) {
    wstr log = g_data_dir + L"dlssx.log", ignored;
    delete_file(log);
    wstr cmd = replace_all(command, L"{game}", L"\"" + no_slash(g.install_dir) + L"\"") + L" --log \"" + log + L"\"";
    int code = run_process(exe, cmd, parent_of(exe), ignored, 120000);
    str raw; read_file(log, raw); delete_file(log);
    for (auto& l : split_lines(raw)) {
        wstr t = trim(widen(l));
        if (starts_with_i(t, L"error: ")) err = t.substr(7);
        lines.push_back(t);
    }
    if (size_t at = err.find(L" (admin)"); at != wstr::npos) err = err.substr(0, at) + L" Do it in DLSSX, which can ask for administrator rights.";
    if (code != 0 && err.empty()) err = L"DLSSX didn't answer. Open it to see why.";
    log_line(L"DLSSX " + command + (err.empty() ? L": done" : L": " + err));
    return err.empty();
}
DlssxGame dlssx_look(const wstr& exe, const Game& g) {
    DlssxGame d; d.id = g.id;
    std::vector<wstr> driver, files; wstr err;
    dlssx_run(exe, g, L"--driver {game}", driver, d.error);
    for (auto& l : driver) {
        if (starts_with_i(l, L"preset: ")) d.preset = l.substr(8);
        else if (starts_with_i(l, L"scale: ")) d.scale = l.substr(7);
        else if (starts_with_i(l, L"dll: ")) d.dll = l.substr(5);
    }
    if (!dlssx_run(exe, g, L"--list {game}", files, err)) d.blocked = true;   // it couldn't say whether the game has anti-cheat
    for (auto& l : files) {
        if (starts_with_i(l, L"dll: ") && l.find(L" backup ") != wstr::npos) d.originals = true;
        else if (starts_with_i(l, L"flag: ")) d.blocked = true;
    }
    return d;
}

// ---------------------------------------------------------------- UUU
wstr uuu_client() {
    wstr saved = ini_read(app_ini(), L"Tools", L"UuuClient");
    if (!saved.empty() && is_file(saved)) return saved;
    // Common places people unzip it to.
    std::vector<wstr> roots = { known_folder(FOLDERID_Downloads), known_folder(FOLDERID_Desktop), documents_dir(), L"C:\\Tools", L"C:\\UUU" };
    for (auto& r : roots) {
        if (r.empty()) continue;
        if (is_file(r + L"\\UuuClient.exe")) return r + L"\\UuuClient.exe";
        for (auto& d : list_dir(r, L"*", true, false)) {
            if (is_file(r + L"\\" + d + L"\\UuuClient.exe")) return r + L"\\" + d + L"\\UuuClient.exe";
            if (!wild(L"*UUU*", d.c_str()) && !wild(L"*Unlocker*", d.c_str())) continue;
            for (auto& e : list_dir(r + L"\\" + d, L"*", true, false))
                if (is_file(r + L"\\" + d + L"\\" + e + L"\\UuuClient.exe")) return r + L"\\" + d + L"\\" + e + L"\\UuuClient.exe";
        }
    }
    return wstr();
}
void set_uuu_client(const wstr& p) { ini_write(app_ini(), L"Tools", L"UuuClient", p.empty() ? nullptr : &p); }
wstr uuu_command_line(const std::vector<Entry>& entries) {
    wstr o;
    for (auto& e : entries) {
        if (!ieq(e.file, L"Engine") || !(ieq(e.section, L"SystemSettings") || ieq(e.section, L"ConsoleVariables")) || e.key.find(L'.') == wstr::npos) continue;
        if (!o.empty()) o += L" | ";
        o += e.key + L" " + e.value;
    }
    return o;
}
// UUU's "Dump CVars" writes UUU_CVarsDump.txt (and .json) next to the game's executable.
wstr uuu_dump_path(const Game& g) {
    for (auto& d : { g.bin_dir, g.install_dir })
        for (const wchar_t* n : { L"UUU_CVarsDump.txt", L"UUU_CVarsDump.json" }) if (!d.empty() && is_file(join(d, n))) return join(d, n);
    return wstr();
}
// Settings in the dump whose names don't start like Unreal Engine's own: the ones the game's developers added
// (Digital Foundry found Jedi: Survivor's hidden respawn.InterpolatedRendering this way).
bool uuu_game_settings(const Game& g, wstr& out_file, int& count, wstr& err) {
    count = 0;
    wstr p = uuu_dump_path(g);
    if (p.empty()) { err = L"No UUU dump yet. In UUU, inject into the running game and press Dump CVars."; return false; }
    str raw; if (!read_file(p, raw)) { err = L"Couldn't read " + p; return false; }
    static const wchar_t* ENGINE[] = { L"r", L"sg", L"t", L"s", L"gc", L"a", L"p", L"fx", L"foliage", L"grass", L"au", L"audio", L"net", L"d3d12", L"d3d11",
        L"rhi", L"rhithread", L"vulkan", L"opengl", L"sm", L"tick", L"slate", L"ui", L"ai", L"landscape", L"niagara", L"chaos", L"physics", L"physx", L"memory",
        L"mem", L"fs", L"pak", L"io", L"log", L"stat", L"show", L"showflag", L"csv", L"csvprofiler", L"trace", L"http", L"online", L"voice", L"input", L"media",
        L"movie", L"moviescene", L"sequencer", L"anim", L"animation", L"pcg", L"wp", L"vt", L"tsr", L"fsr", L"dlss", L"ngx", L"xess", L"streamline", L"sl",
        L"shadercompiler", L"asset", L"assetregistry", L"cook", L"streaming", L"levelstreaming", L"world", L"camera", L"controller", L"enhancedinput",
        L"geometrycollection", L"cloth", L"skeletalmesh", L"staticmesh", L"mesh", L"particle", L"texture", L"material", L"lumen", L"nanite", L"ray", L"tm",
        L"debug", L"editor", L"engine", L"game", L"gpu", L"gpuprofiler", L"profilegpu", L"shaderpipelinecache", L"pso", L"mutable", L"compat", L"abtest",
        L"automation", L"concert", L"crash", L"bulkdata", L"iostore", L"zen", L"ddc", L"derived", L"cvar", L"console", L"hmd", L"vr", L"xr", L"openxr",
        L"steam", L"eos", L"oss", L"pixelstreaming", L"replay", L"demo", L"bp", L"blueprint", L"kismet", L"ik", L"controlrig", L"rigvm", L"ml", L"nne",
        L"metasound", L"soundclass", L"water", L"sky", L"clouds", L"volumetric", L"hair", L"groom", L"widget", L"umg", L"commonui", L"accessibility" };
    std::set<wstr> engine;
    for (auto e : ENGINE) engine.insert(e);
    std::map<wstr, wstr> found;   // name -> the dump's line, sorted by name
    for (auto& l8 : split_lines(raw)) {
        wstr l = trim(widen(l8)), x;
        for (wchar_t c : l) x += (c == L'"' || c == L',' || c == L'{' || c == L'}') ? L' ' : c;
        x = trim(x);
        size_t a = x.find_first_of(L" \t=:|");
        wstr name = a == wstr::npos ? x : x.substr(0, a);
        size_t dot = name.find(L'.');
        if (dot == wstr::npos || dot == 0 || !iswalpha(name[0])) continue;
        bool ok = true;
        for (wchar_t c : name) if (!(iswalnum(c) || c == L'.' || c == L'_')) ok = false;
        if (!ok || engine.count(lower(name.substr(0, dot)))) continue;
        if (!found.count(lower(name))) found[lower(name)] = x;
    }
    count = (int)found.size();
    if (!count) { err = L"This game added no settings of its own."; return false; }
    wstr o = L"Settings that " + g.name + L" added to the engine itself (from UUU's dump, " + time_text(file_time(p)) + L").\r\n"
             L"Their names don't follow Unreal Engine's own. Digital Foundry found Jedi: Survivor's hidden camera and animation stutter fix (respawn.InterpolatedRendering) in a list like this.\r\n"
             L"They can be undocumented, unfinished or only meant for consoles: try one at a time.\r\n"
             L"To use one, copy its name into Surreal's Advanced tab as  name=value  and turn on the in-game check, or type it into UUU's console.\r\n\r\n";
    for (auto& kv : found) o += kv.second + L"\r\n";
    out_file = g_data_dir + L"Reports\\" + file_part(game_file(g, L".hidden-settings.txt"));   // a report, not a setting: not mirrored
    mkdirs(parent_of(out_file));
    if (!write_file(out_file, encode_text(o, ENC_UTF8BOM))) { err = L"Couldn't write " + out_file; return false; }
    return true;
}
Report load_uuu_dump(const Game& g, const std::vector<Entry>& wanted) {
    Report r;
    wstr p = uuu_dump_path(g);
    if (p.empty()) return r;
    str raw; if (!read_file(p, raw)) return r;
    std::map<wstr, wstr> vals;
    for (auto& l8 : split_lines(raw)) {
        wstr l = trim(widen(l8));
        // Lines look like "r.Name = 1", "r.Name: 1", "r.Name 1" or JSON "\"r.Name\": \"1\"".
        wstr x;
        for (wchar_t c : l) x += (c == L'"' || c == L',' || c == L'{' || c == L'}') ? L' ' : c;
        x = trim(x);
        size_t a = x.find_first_of(L" \t=:|");
        if (a == wstr::npos || a == 0) continue;
        wstr name = x.substr(0, a);
        if (name.find(L'.') == wstr::npos) continue;
        wstr rest = trim(x.substr(a));
        while (!rest.empty() && (rest[0] == L'=' || rest[0] == L':' || rest[0] == L'|')) rest = trim(rest.substr(1));
        size_t e = rest.find_first_of(L" \t|");
        vals[lower(name)] = e == wstr::npos ? rest : rest.substr(0, e);
    }
    if (vals.empty()) return r;
    r.have = true; r.source = L"UUU dump"; r.when = file_time(p);
    for (auto& e : wanted) {
        if (ieq(e.file, L"DeviceProfiles")) continue;
        VRow row; row.name = e.key; row.wanted = e.value; row.tweak = e.tweak;
        if (!e.cvar) { row.stat = V_NOT_CHECKED; row.note = L"Read from " + e.file + L".ini at startup"; r.rows.push_back(row); continue; }
        auto it = vals.find(lower(e.key));
        if (it == vals.end()) { row.stat = V_ABSENT; row.note = L"This game doesn't have this setting"; }
        else {
            row.got = it->second;
            bool ok1, ok2; double a = to_num(row.got, &ok1), b = to_num(row.wanted, &ok2);
            bool same = (ok1 && ok2) ? fabs(a - b) < 1e-3 : ieq(row.got, row.wanted);
            if (!same && ok1 && !ok2) same = (ieq(row.wanted, L"True") && a == 1) || (ieq(row.wanted, L"False") && a == 0);
            row.stat = same ? V_CONFIRMED : V_OVERRIDDEN;
        }
        r.rows.push_back(row);
    }
    for (auto& row : r.rows) {
        if (row.stat == V_CONFIRMED) ++r.confirmed; else if (row.stat == V_OVERRIDDEN) ++r.overridden; else if (row.stat == V_ABSENT) ++r.absent; else ++r.unchecked;
    }
    return r;
}
