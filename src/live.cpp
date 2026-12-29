// Surreal: Live mode. UE4SS (MIT, by the UE4SS team) loads Surreal's small Lua mod into the game. The mod sets every
// console variable at console priority (the highest the engine has), reads each one back, re-sets any the game changes,
// probes what the game shipped with (ray tracing, Lumen, Nanite) and writes a report Surreal shows under Verify.
// It is never offered for games with anti-cheat.
#include "surreal.h"
#include <algorithm>

static const wchar_t* UE4SS_VER = L"v4.0.0";
static const wchar_t* UE4SS_URL = L"https://github.com/UE4SS-RE/RE-UE4SS/releases/download/v4.0.0/UE4SS_v4.0.0.zip";
static const char* UE4SS_SHA = "251ad0d1381a241750e036f5918cbf2b5d7ec58ebc608cb2dd09d459d0c81e45";   // of that zip
static const wchar_t* MOD = L"SurrealLive";
static const wchar_t* IN_USE = L"Some UE4SS files couldn't be removed. Close the game and try again.";
static const wchar_t* PROXY = L"dwmapi.dll";                   // loads the rest
static const wchar_t* MARK = L"ue4ss\\Surreal-installed.txt";   // the files Surreal added, one per line
static const wchar_t* MIXED = L"Some files were here before. Only the ones listed are Surreal's.";   // a line in it: the ue4ss folder isn't all Surreal's

static const char* LUA = R"LUA(-- Surreal Live mode. Sets Surreal's settings at console priority, reads them back and reports.
-- Written by Surreal; it replaces this file on every Apply. Remove it from Surreal (Verify > Live mode).
local function moddir()
    local src = (debug.getinfo(1, "S").source or ""):gsub("^@", "")
    local d, sep = src:match("^(.*)([\\/])[Ss]cripts[\\/][^\\/]*$")
    if d then return d .. sep end
    return "ue4ss\\Mods\\SurrealLive\\"
end
local DIR = moddir()
local CAPS = { "r.RayTracing", "r.DynamicGlobalIlluminationMethod", "r.ReflectionMethod", "r.Lumen.HardwareRayTracing",
               "r.Nanite.ProjectEnabled", "r.Shadow.Virtual.Enable" }
local items, ours, caps_lines = {}, {}, {}
local KSL, can_read, probed, first_done = nil, nil, false, false

local function load_list()
    local f = io.open(DIR .. "list.txt", "r")
    if not f then return end
    for line in f:lines() do
        local kind, name, value = line:match("^(%a)\t([^\t]+)\t(.*)$")
        if (kind == "S" or kind == "V") and name then
            items[#items + 1] = { kind = kind, name = name, value = value, tries = 0 }
            ours[name:lower()] = true
        end
    end
    f:close()
end
local function ksl()
    if KSL and KSL:IsValid() then return KSL end
    KSL = StaticFindObject("/Script/Engine.Default__KismetSystemLibrary")
    if KSL and KSL:IsValid() then return KSL end
    return nil
end
local function ctx()
    local pc = FindFirstOf("PlayerController")
    if pc and pc:IsValid() then return pc end
    return nil
end
local function read(name)
    local k = ksl()
    if not k then return nil end
    local ok, v = pcall(function() return k:GetConsoleVariableFloatValue(name) end)
    if ok and type(v) == "number" then can_read = true; return v end
    can_read = false
    return nil
end
local function num(v)
    if v == nil then return nil end
    local l = tostring(v):lower()
    if l == "true" then return 1 elseif l == "false" then return 0 end
    return tonumber(v)
end
local function same(a, b) return a ~= nil and b ~= nil and math.abs(a - b) <= 0.001 * math.max(1, math.abs(b)) end
local function exec(cmd)
    local k, c = ksl(), ctx()
    if not k or not c then return false end
    return pcall(function() k:ExecuteConsoleCommand(c, cmd, c) end)
end
local function version()
    local ok, ma = pcall(function() return UnrealVersion.GetMajor() end)
    local ok2, mi = pcall(function() return UnrealVersion.GetMinor() end)
    if ok and ok2 and ma then return tostring(ma) .. "." .. tostring(mi) end
    return ""
end
local function write_report(lines)
    local f = io.open(DIR .. "report.txt", "w")
    if not f then return end
    f:write("T\t" .. os.time() .. "\n")
    f:write("E\t" .. version() .. "\n")
    f:write("B\t" .. ((can_read == true) and "1" or "0") .. "\n")
    for _, l in ipairs(caps_lines) do f:write(l .. "\n") end
    for _, l in ipairs(lines) do f:write(l .. "\n") end
    f:close()
end
local function probe()
    if probed then return end
    probed = true
    for _, n in ipairs(CAPS) do
        local v = read(n)
        if v ~= nil then caps_lines[#caps_lines + 1] = "C\t" .. n .. "\t" .. string.format("%g", v) .. "\t" .. (ours[n:lower()] and "ours" or "") end
    end
end
local function pass()
    if not ctx() or not ksl() then return end
    local first = not first_done
    first_done = true
    probe()
    local lines = {}
    for _, it in ipairs(items) do
        local want = num(it.value)
        local got = read(it.name)
        if first then it.before = got end
        if want ~= nil and same(got, want) then it.tries = 0 end   -- it held: the game changing it again later is a new start
        if it.kind == "S" and want ~= nil and not same(got, want) and it.tries < 5 then
            exec(it.name .. " " .. it.value)
            it.tries = it.tries + 1
            if not first then it.reasserted = true end
            got = read(it.name)
        end
        local st
        if can_read ~= true or want == nil then st = "noread"
        elseif same(got, want) then st = it.reasserted and "reasserted" or "ok"
        elseif got == 0 and (it.before == nil or it.before == 0) then st = "absent"
        elseif it.kind == "V" then st = "startup"
        else st = "diff" end
        lines[#lines + 1] = "R\t" .. it.name .. "\t" .. it.value .. "\t" .. (got ~= nil and string.format("%g", got) or "") .. "\t" .. st
    end
    write_report(lines)
end

load_list()
print("[Surreal] Live mode loaded with " .. #items .. " settings\n")
NotifyOnNewObject("/Script/Engine.PlayerController", function()
    ExecuteWithDelay(3000, function() ExecuteInGameThread(function() pcall(pass) end) end)
end)
LoopAsync(10000, function()
    ExecuteInGameThread(function() pcall(pass) end)
    return false
end)
)LUA";

wstr ue4ss_cache_dir() { return g_data_dir + L"Cache\\UE4SS\\"; }
static wstr mod_dir(const LiveState& s) { return s.ue4ss_dir + L"Mods\\" + MOD + L"\\"; }
wstr live_report_path(const Game& g) {
    LiveState s = live_state(g);
    return s.ue4ss_dir.empty() ? wstr() : mod_dir(s) + L"report.txt";
}
LiveState live_state(const Game& g) {
    LiveState s;
    if (g.bin_dir.empty()) return s;
    s.ours = is_file(g.bin_dir + MARK);
    s.ue4ss = is_file(g.bin_dir + L"ue4ss\\UE4SS.dll");
    if (s.ue4ss || s.ours) s.ue4ss_dir = g.bin_dir + L"ue4ss\\";
    if (!s.ue4ss && is_file(g.bin_dir + L"UE4SS.dll")) { s.ue4ss = true; s.ue4ss_dir = g.bin_dir; }
    s.installed = s.ue4ss && is_file(mod_dir(s) + L"Scripts\\main.lua");
    return s;
}
// Dead Island 2's engine is changed so much that UE4SS 4.0.0 looks for functions in the wrong places and crashes while starting.
bool live_allowed(const Game& g) { return g.anticheat.empty() && !ieq(g.project, L"DeadIsland"); }
// Why the helper didn't start, or that it crashed the game. The log is read again only when it changed. For the window's thread.
wstr live_problem(const LiveState& s) {
    // UE4SS leaves a crash_*.dmp next to itself. One from before the last Apply is an old story.
    if (s.installed) for (auto& f : list_dir(s.ue4ss_dir, L"crash_*.dmp"))
        if (file_time(s.ue4ss_dir + f) > file_time(mod_dir(s) + L"Scripts\\main.lua")) return L"it crashed with the game. Switch this off and press Apply.";
    static wstr path, found; static unsigned long long when = 0, size = 0;
    wstr p = s.ue4ss_dir + L"UE4SS.log";
    if (s.ue4ss_dir.empty() || !is_file(p)) return wstr();
    if (p == path && file_time(p) == when && file_size(p) == size) return found;
    path = p; when = file_time(p); size = file_size(p); found.clear();
    str logt; read_file(p, logt);
    for (auto& l : split_lines(logt))
        if (l.find("Fatal Error") != str::npos || l.find("Failed to find") != str::npos || l.find("could not be found") != str::npos || l.find("AOB scan failed") != str::npos) { found = widen(trima(l)); break; }
    return found;
}
bool read_live_caps(const Game& g, Caps& c) {
    wstr p = live_report_path(g);
    str raw;
    if (p.empty() || !read_file(p, raw)) return false;
    bool any = false;
    for (auto& l : split_lines(raw)) {
        auto f = split(widen(l), L'\t');
        if (f.size() >= 2 && f[0] == L"B") { c.readback = f[1] == L"1" ? T_YES : T_NO; any = true; }
        if (f.size() < 3 || f[0] != L"C") continue;
        bool ours = f.size() >= 4 && f[3] == L"ours";
        int v = (int)to_num(f[2]);
        wstr n = lower(f[1]);
        any = true;
        if (n == L"r.raytracing") c.rt = v ? T_YES : T_NO;
        else if (n == L"r.dynamicglobalilluminationmethod" && !ours) c.lumen_gi = v == 1 ? T_YES : T_NO;
        else if (n == L"r.reflectionmethod" && !ours) c.lumen_refl = v == 1 ? T_YES : T_NO;
        else if (n == L"r.lumen.hardwareraytracing" && !ours) c.hw_lumen = v ? T_YES : T_NO;
        else if (n == L"r.nanite.projectenabled") c.nanite = v ? T_YES : T_NO;
        else if (n == L"r.shadow.virtual.enable" && !ours) c.vsm = v ? T_YES : T_NO;
    }
    if (any) { c.source = L"the in-game check"; c.when = file_time(p); }
    return any;
}

// ---------------------------------------------------------------- install / remove
static bool genuine(const wstr& zip) { str hex; return is_file(zip) && sha256_file(zip, hex) && lowera(hex) == UE4SS_SHA; }
static bool ensure_ue4ss(wstr& extracted, const std::function<void(const wstr&, double)>& progress, wstr& err) {
    wstr cache = ue4ss_cache_dir();
    wstr zip = cache + L"UE4SS_" + UE4SS_VER + L".zip";
    extracted = cache + UE4SS_VER + L"\\";
    // Written after a checked zip was unpacked completely. Without it (an older Surreal, or an interrupted unpack) it's unpacked again.
    wstr done = cache + UE4SS_VER + L".ok";
    str sha;
    if (read_file(done, sha) && sha == UE4SS_SHA && is_file(extracted + L"dwmapi.dll")) return true;
    mkdirs(cache);
    wstr local = env(L"SURREAL_TEST_UE4SS_ZIP");   // tests: a zip already on disk
    if (!local.empty() && is_file(local)) zip = local;
    else if (!genuine(zip)) {
        if (progress) progress(L"Downloading helper", 0);
        wstr part = zip + L".part";
        int st = http_get(UE4SS_URL, nullptr, part, [&](unsigned long long got, unsigned long long total) {
            if (progress && total) progress(fmt(L"Downloading helper  \x00B7  %.1f of %.1f MB", got / 1048576.0, total / 1048576.0), (double)got / (double)total);
        });
        if (st != 200) {
            delete_file(part);
            err = g_http_cancel ? L"Canceled." : st == 0 ? L"Couldn't reach GitHub to download UE4SS. Check your connection." : fmt(L"The UE4SS download failed (HTTP %d).", st);
            return false;
        }
        delete_file(zip);
        MoveFileW(part.c_str(), zip.c_str());
    }
    if (!genuine(zip)) {
        if (local.empty()) delete_file(zip);
        err = L"The UE4SS download wasn't the official file, so it wasn't used. Try again.";
        return false;
    }
    if (progress) progress(L"Unpacking helper", 1);
    delete_file(done);
    delete_tree(extracted);
    mkdirs(extracted);
    wstr out;
    if (!unpack_zip(zip, extracted, out) || !(is_file(extracted + L"dwmapi.dll") || is_file(extracted + L"UE4SS.dll"))) {
        err = L"Couldn't unpack UE4SS (Windows tar.exe). " + trim(out);
        delete_tree(extracted);
        return false;
    }
    write_file(done, UE4SS_SHA);
    return true;
}
void delete_ue4ss_cache() {
    wstr d = ue4ss_cache_dir(), zip = d + L"UE4SS_" + UE4SS_VER + L".zip";
    for (auto& f : { zip, zip + L".part", d + UE4SS_VER + L".ok", d + UE4SS_VER }) delete_tree(f);
    RemoveDirectoryW(no_slash(d).c_str());
}
// The files of a UE4SS package Surreal puts into a game: without the mods it doesn't need. Nothing else is ever copied or deleted.
static bool needed(const wstr& rel) {
    wstr r = lower(rel);
    if (r == PROXY) return true;
    if (!starts_with_i(r, L"ue4ss\\") || r.find(L"..") != wstr::npos || r.find_first_of(L":/") != wstr::npos) return false;
    if (!starts_with_i(r, L"ue4ss\\mods\\")) return true;
    wstr m = r.substr(11);
    return m == L"mods.txt" || m == L"mods.json" || starts_with_i(m, L"shared\\") || starts_with_i(m, L"consoleenablermod\\");
}
static void list_tree(const wstr& src, const wstr& rel, std::vector<wstr>& out) {   // the needed files under src, relative to it
    for (auto& d : list_dir(src + rel, L"*", true, false)) list_tree(src, rel + d + L"\\", out);
    for (auto& f : list_dir(src + rel, L"*")) if (needed(rel + f)) out.push_back(rel + f);
}
static void set_ini_value(wstr& text, const wstr& key, const wstr& value) {
    auto lines = split(text, L'\n');
    for (auto& l : lines) {
        wstr t = trim(l);
        size_t eq = t.find(L'=');
        if (eq != wstr::npos && ieq(trim(t.substr(0, eq)), key)) l = key + L" = " + value + (l.size() && l.back() == L'\r' ? L"\r" : L"");
    }
    text.clear();
    for (size_t i = 0; i < lines.size(); ++i) { text += lines[i]; if (i + 1 < lines.size()) text += L'\n'; }
}
// What Surreal put into this game. Only names it can have written: the list is in the game's folder, where others can change it.
static const wchar_t* MODS = L"ue4ss\\Mods\\mods.txt";
struct Added {
    std::vector<wstr> files; bool whole = false;
    bool has(const wchar_t* f) const { for (auto& x : files) if (ieq(x, f)) return true; return false; }
    bool own_mods() const { return whole || has(MODS); }   // the list of mods came with Surreal's copy
};
static Added added(const Game& g) {
    Added a; str raw;
    if (!read_file(g.bin_dir + MARK, raw)) return a;
    a.whole = true;
    for (auto& l : split_lines(raw)) {
        if (widen(l) == MIXED) a.whole = false;
        else if (needed(widen(l))) a.files.push_back(widen(l));
    }
    return a;
}
// Switches Surreal's mod on in UE4SS's list of mods, or takes it out. own: the list came with Surreal's copy. Other lines stay as they are.
static bool write_mods_txt(const wstr& dir, bool own, bool include, bool console = false) {
    TextFile t; wstr e;
    if (!t.load(dir + L"Mods\\mods.txt", e)) return false;
    str before = t.bytes();
    for (size_t i = t.lines.size(); i-- > 0; ) {
        wstr n = trim(t.lines[i].substr(0, t.lines[i].find(L':')));
        // Surreal's own UE4SS copy carries only the mods it needs: lines for mods that aren't there go.
        if (ieq(n, MOD) || (own && (ieq(n, L"ConsoleEnablerMod") || (!n.empty() && n[0] != L';' && !is_dir(dir + L"Mods\\" + n))))) t.lines.erase(t.lines.begin() + i);
    }
    if (include) {
        // Before the built-in Keybinds line, which UE4SS wants last.
        size_t at = t.lines.size();
        for (size_t i = 0; i < t.lines.size() && at == t.lines.size(); ++i) if (starts_with_i(trim(t.lines[i]), L"Keybinds") || starts_with_i(trim(t.lines[i]), L"; Built-in keybinds")) at = i;
        std::vector<wstr> add = { wstr(MOD) + L" : 1" };
        if (own) add.push_back(wstr(L"ConsoleEnablerMod : ") + (console ? L"1" : L"0"));
        t.insert(at, add);
    } else if (t.blank()) return delete_file(t.path);
    return t.bytes() == before || write_file(t.path, t.bytes());
}
static const char* PAUSED = "#proof# ";
// The proof test shows the settings file's 25% resolution, so the mod must not set its own over it meanwhile.
bool live_pause_scale(const Game& g, bool pause) {
    LiveState st = live_state(g);
    wstr f = mod_dir(st) + L"list.txt", err;
    TextFile t;
    if (!st.installed || !is_file(f)) return true;
    if (!t.load(f, err)) return false;
    wstr mark = widen(PAUSED);
    for (auto& l : t.lines) {
        if (starts_with_i(l, mark)) l = l.substr(mark.size());
        if (pause && l.find(L"\tr.ScreenPercentage\t") == 1) l = mark + l;
    }
    return write_file(f, t.bytes());
}
bool live_write_list(const Game& g, const Selection& s, const std::vector<Entry>& entries, wstr& err) {
    LiveState st = live_state(g);
    if (!st.installed) { err = L"Live mode isn't installed in this game."; return false; }
    str o = "# Surreal Live mode list. S = set and verify, V = verify only (read at startup).\n";
    for (auto& e : entries) {
        if (ieq(e.file, L"DeviceProfiles")) continue;
        bool engine_cvar = ieq(e.file, L"Engine") && (ieq(e.section, L"SystemSettings") || ieq(e.section, L"ConsoleVariables")) && e.key.find(L'.') != wstr::npos;
        if (!engine_cvar) continue;
        if (ieq(e.key, L"r.ScreenPercentage") && proof_test_on(g)) o += PAUSED;
        o += narrow((e.cvar && !e.startup ? L"S\t" : L"V\t") + e.key + L"\t" + e.value) + "\n";
    }
    if (!write_file(mod_dir(st) + L"list.txt", o)) { err = L"Couldn't write Live mode's list in the game folder."; return false; }
    if (!write_mods_txt(st.ue4ss_dir, st.ours && added(g).own_mods(), true, s.console)) { err = L"Couldn't switch Surreal's mod on in the game folder's mods.txt."; return false; }
    return true;
}
// Takes out the UE4SS copy Surreal added. Mods the user put in it stay, with the list that turns them on.
// False when a file is in use: then the list of files stays, so the next try still knows the copy is Surreal's.
static bool remove_ours(const Game& g) {
    const wchar_t* DLL = L"ue4ss\\UE4SS.dll";
    wstr dir = g.bin_dir + L"ue4ss\\", mods = dir + L"Mods\\";
    Added a = added(g);
    auto drop = [&](const wstr& f) { delete_file(g.bin_dir + f); return !is_file(g.bin_dir + f); };
    for (auto& f : a.files) {
        if (ieq(f, DLL) || ieq(f, MODS)) continue;
        if (!drop(f)) return false;
        for (wstr d = parent_of(f); d.find(L'\\') != wstr::npos && RemoveDirectoryW((g.bin_dir + d).c_str()); ) d = parent_of(d);   // folders it leaves empty
    }
    if (!delete_tree(mods + MOD) || (a.has(DLL) && !drop(DLL))) return false;
    std::vector<wstr> theirs;
    for (auto& m : list_dir(mods, L"*", true, false)) if (!a.whole || !(ieq(m, L"shared") || ieq(m, L"ConsoleEnablerMod"))) theirs.push_back(m);
    bool ok = true;
    if (is_file(g.bin_dir + MODS)) {
        ok = write_mods_txt(dir, a.own_mods(), false);
        TextFile t; wstr e; bool used = !t.load(g.bin_dir + MODS, e);   // Surreal's own list goes too, once no mod is on it
        for (auto& l : t.lines) { wstr n = trim(l); if (!n.empty() && n[0] != L';') used = true; }
        if (ok && a.has(MODS) && !used) ok = drop(MODS);
    }
    if (a.whole) {   // with what UE4SS made at runtime (logs, caches)
        for (auto& e : list_dir(dir, L"*", true, true)) if (!ieq(e, file_part(MARK)) && (theirs.empty() || !ieq(e, L"Mods"))) ok = delete_tree(dir + e) && ok;
        for (auto& m : { L"shared", L"ConsoleEnablerMod" }) ok = delete_tree(mods + m) && ok;
    } else { ok = drop(L"ue4ss\\UE4SS.log") && ok; RemoveDirectoryW(mods.c_str()); }
    if (!ok || !drop(MARK)) return false;
    RemoveDirectoryW(no_slash(dir).c_str());
    if (!theirs.empty()) log_line(L"In-game check removed from " + g.name + fmt(L"; %d of your own mods kept in ", (int)theirs.size()) + mods);
    return true;
}
bool live_install(const Game& g, const Selection& s, const std::vector<Entry>& entries, const std::function<void(const wstr&, double)>& progress, wstr& err) {
    if (!g.anticheat.empty()) { err = L"Live mode isn't available for games with anti-cheat (" + g.anticheat + L")."; return false; }
    if (!live_allowed(g)) { err = L"The in-game check isn't available for this game: its helper (UE4SS) crashes it."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (!dir_writable(g.bin_dir)) { err = L"Surreal can't write to the game's folder (" + g.bin_dir + L"). Run Surreal as administrator, or move the game."; return false; }
    if (!settle_folder(g, err)) return false;   // so uninstall knows about it, whatever happens next
    LiveState st = live_state(g);
    if (!st.ue4ss) {
        if (st.ours && !remove_ours(g)) { err = IN_USE; return false; }
        wstr ex;
        if (!ensure_ue4ss(ex, progress, err)) return false;
        if (progress) progress(L"Adding Surreal's mod to the game", 1);
        if (exists(g.bin_dir + PROXY)) { err = L"Another mod uses dwmapi.dll in this game's folder. Remove it first."; return false; }
        wstr dir = g.bin_dir + L"ue4ss\\";
        std::vector<wstr> all, files;
        list_tree(ex, L"", all);
        // A file that is already there isn't Surreal's: it stays, now and later. Only a list of mods can be from last time, with the user's own.
        bool whole = list_dir(dir, L"*").empty();
        for (auto& d : list_dir(dir, L"*", true, false)) if (!ieq(d, L"Mods")) whole = false;
        for (auto& f : all) if (!is_file(g.bin_dir + f)) files.push_back(f);
            else if (!ends_with_i(f, L"\\mods.txt")) whole = false;
        std::stable_partition(files.begin(), files.end(), [](const wstr& f) { return !ieq(f, PROXY); });   // last, as it loads the rest
        // The list goes in first, so whatever happens Surreal knows what to take out.
        str mark = "Installed by Surreal " SURREAL_VERSION_A ". Surreal removes these files when you turn off the in-game check or uninstall Surreal.\n";
        if (!whole) mark += narrow(MIXED) + "\n";
        for (auto& f : files) mark += narrow(f) + "\n";
        bool ok = write_file(g.bin_dir + MARK, mark), quiet = false;
        for (auto& f : files) { ok = ok && copy_file(ex + f, g.bin_dir + f); if (ieq(f, L"ue4ss\\UE4SS-settings.ini")) quiet = true; }
        st = live_state(g);
        if (!ok || !st.ue4ss) {
            remove_ours(g);
            err = L"Couldn't copy UE4SS into the game folder.";
            return false;
        }
        // Quiet settings: no console windows, no hot reload.
        str raw; int enc = ENC_UTF8;
        if (quiet && read_file(dir + L"UE4SS-settings.ini", raw)) {
            wstr t = decode_text(raw, &enc);
            for (auto k : { L"ConsoleEnabled", L"GuiConsoleEnabled", L"GuiConsoleVisible", L"EnableHotReloadSystem" }) set_ini_value(t, k, L"0");
            write_file(dir + L"UE4SS-settings.ini", encode_text(t, enc));
        }
    }
    wstr md = mod_dir(st);
    mkdirs(md + L"Scripts");
    if (!write_file(md + L"Scripts\\main.lua", LUA) || !write_file(md + L"enabled.txt", "")) { err = L"Couldn't write Surreal's Live mode files into the game folder."; return false; }
    return live_write_list(g, s, entries, err);
}
bool live_remove(const Game& g, wstr& err) {
    LiveState st = live_state(g);
    if (!st.ue4ss && !st.ours) return true;
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (st.ours && !remove_ours(g)) { err = IN_USE; return false; }
    st = live_state(g);
    if (!st.ue4ss) return true;
    // Someone else's UE4SS: remove only Surreal's mod.
    if (delete_tree(no_slash(mod_dir(st))) && (!is_file(st.ue4ss_dir + L"Mods\\mods.txt") || write_mods_txt(st.ue4ss_dir, false, false))) return true;
    err = L"Couldn't remove Surreal's Live mode files.";
    return false;
}
