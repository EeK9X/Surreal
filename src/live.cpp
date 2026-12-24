// Surreal: Live mode. UE4SS (MIT, by the UE4SS team) loads Surreal's small Lua mod into the game. The mod sets every
// console variable at console priority (the highest the engine has), reads each one back, re-sets any the game changes,
// probes what the game shipped with (ray tracing, Lumen, Nanite) and writes a report Surreal shows under Verify.
// It is never offered for games with anti-cheat.
#include "surreal.h"

static const wchar_t* UE4SS_VER = L"v4.0.0";
static const wchar_t* UE4SS_URL = L"https://github.com/UE4SS-RE/RE-UE4SS/releases/download/v4.0.0/UE4SS_v4.0.0.zip";
static const char* UE4SS_SHA = "251ad0d1381a241750e036f5918cbf2b5d7ec58ebc608cb2dd09d459d0c81e45";   // of that zip
static const wchar_t* MOD = L"SurrealLive";
static const wchar_t* MARK = L"Surreal-installed.txt";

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
               "r.Nanite.ProjectEnabled", "r.Shadow.Virtual.Enable", "r.GenerateMeshDistanceFields" }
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
    if (is_file(g.bin_dir + L"ue4ss\\UE4SS.dll")) s.ue4ss_dir = g.bin_dir + L"ue4ss\\";
    else if (is_file(g.bin_dir + L"UE4SS.dll")) s.ue4ss_dir = g.bin_dir;
    if (s.ue4ss_dir.empty()) return s;
    s.ue4ss = true;
    s.ours = is_file(s.ue4ss_dir + MARK);
    s.installed = is_file(mod_dir(s) + L"Scripts\\main.lua");
    DWORD h = 0, n = GetFileVersionInfoSizeW((s.ue4ss_dir + L"UE4SS.dll").c_str(), &h);
    if (n) {
        std::vector<char> b(n); VS_FIXEDFILEINFO* fi = nullptr; UINT l = 0;
        if (GetFileVersionInfoW((s.ue4ss_dir + L"UE4SS.dll").c_str(), 0, n, b.data()) && VerQueryValueW(b.data(), L"\\", (void**)&fi, &l) && fi)
            s.ue4ss_version = fmt(L"%d.%d.%d", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS));
    }
    str logt;
    if (read_file(s.ue4ss_dir + L"UE4SS.log", logt)) {
        for (auto& l : split_lines(logt)) {
            if (l.find("Fatal Error") != str::npos || l.find("Failed to find") != str::npos || l.find("could not be found") != str::npos || l.find("AOB scan failed") != str::npos) {
                s.log_problem = widen(trima(l)); break;
            }
        }
    }
    return s;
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
        else if (n == L"r.generatemeshdistancefields") c.dfields = v ? T_YES : T_NO;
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
        err = L"The UE4SS download didn't match the official file, so Surreal didn't use it. Try again later.";
        return false;
    }
    if (progress) progress(L"Unpacking helper", 1);
    delete_file(done);
    delete_tree(extracted);
    mkdirs(extracted);
    wstr tar = known_folder(FOLDERID_System) + L"\\tar.exe";
    wstr out;
    int code = run_process(tar, L"-xf \"" + zip + L"\" -C \"" + no_slash(extracted) + L"\"", extracted, true, &out, nullptr, 120000);
    if (code != 0 || !(is_file(extracted + L"dwmapi.dll") || is_file(extracted + L"UE4SS.dll"))) {
        // Older Windows without tar.exe: PowerShell's Expand-Archive.
        wstr ps = known_folder(FOLDERID_System) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        code = run_process(ps, L"-NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" + replace_all(zip, L"'", L"''") + L"' -DestinationPath '" + replace_all(no_slash(extracted), L"'", L"''") + L"' -Force\"", extracted, true, &out, nullptr, 180000);
    }
    if (code != 0 || !(is_file(extracted + L"dwmapi.dll") || is_file(extracted + L"UE4SS.dll"))) {
        err = L"Couldn't unpack UE4SS (Windows tar.exe). " + trim(out);
        delete_tree(extracted);
        return false;
    }
    write_file(done, UE4SS_SHA);
    return true;
}
// The files under src (relative to it) that skip doesn't leave out.
static void list_tree(const wstr& src, const wstr& rel, const std::function<bool(const wstr&)>& skip, std::vector<wstr>& out) {
    for (auto& d : list_dir(src + rel, L"*", true, false)) if (!skip(rel + d + L"\\")) list_tree(src, rel + d + L"\\", skip, out);
    for (auto& f : list_dir(src + rel, L"*")) if (!skip(rel + f)) out.push_back(rel + f);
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
static void write_mods_txt(const LiveState& s, bool console, bool include = true) {
    wstr p = s.ue4ss_dir + L"Mods\\mods.txt";
    str raw; read_file(p, raw);
    int enc = ENC_UTF8;
    wstr t = decode_text(raw, &enc);
    std::vector<wstr> keep;
    for (auto& l : split(replace_all(t, L"\r", L""), L'\n')) {
        wstr n = trim(l.substr(0, l.find(L':')));
        if (ieq(n, MOD)) continue;
        if (s.ours && ieq(n, L"ConsoleEnablerMod")) continue;
        // Surreal's own UE4SS copy carries only the mods it needs: drop lines for mods that aren't there.
        if (s.ours && !n.empty() && n[0] != L';' && !is_dir(s.ue4ss_dir + L"Mods\\" + n)) continue;
        keep.push_back(l);
    }
    while (!keep.empty() && trim(keep.back()).empty()) keep.pop_back();
    // Before the built-in Keybinds line, which UE4SS wants last.
    size_t at = keep.size();
    for (size_t i = 0; i < keep.size(); ++i) if (starts_with_i(trim(keep[i]), L"Keybinds") || starts_with_i(trim(keep[i]), L"; Built-in keybinds")) { at = i; break; }
    std::vector<wstr> add;
    if (include) add.push_back(wstr(MOD) + L" : 1");
    if (include && s.ours) add.push_back(wstr(L"ConsoleEnablerMod : ") + (console ? L"1" : L"0"));
    keep.insert(keep.begin() + at, add.begin(), add.end());
    wstr o; for (auto& l : keep) o += l + L"\r\n";
    write_file(p, encode_text(o, enc));
}
bool live_write_list(const Game& g, const Selection& s, const std::vector<Entry>& entries, wstr& err) {
    LiveState st = live_state(g);
    if (!st.installed) { err = L"Live mode isn't installed in this game."; return false; }
    str o = "# Surreal Live mode list. S = set and verify, V = verify only (read at startup).\n";
    for (auto& e : entries) {
        if (ieq(e.file, L"DeviceProfiles")) continue;
        bool engine_cvar = ieq(e.file, L"Engine") && (ieq(e.section, L"SystemSettings") || ieq(e.section, L"ConsoleVariables")) && e.key.find(L'.') != wstr::npos;
        if (!engine_cvar) continue;
        o += narrow((e.cvar && !e.startup ? L"S\t" : L"V\t") + e.key + L"\t" + e.value) + "\n";
    }
    if (!write_file(mod_dir(st) + L"list.txt", o)) { err = L"Couldn't write Live mode's list in the game folder."; return false; }
    write_mods_txt(st, s.console);
    return true;
}
// Takes out the UE4SS copy Surreal added (dir: where its files are). Mods the user put in it stay, with the list that turns them on.
// False when a file is in use: then UE4SS.dll and the list of files stay, so the next try still knows the copy is Surreal's.
static bool remove_ours(const Game& g, const wstr& dir) {
    str mark; read_file(dir + MARK, mark);
    std::vector<wstr> listed;
    std::set<wstr> own_mods = { lower(MOD), L"shared" };
    for (auto& l : split_lines(mark)) {
        wstr rel = widen(l);
        if (l.empty() || l.find("Installed by") == 0 || rel.find(L"..") != wstr::npos || rel.find(L':') != wstr::npos) continue;
        listed.push_back(rel);
        auto p = split(lower(rel), L'\\');
        for (size_t i = 0; i + 2 < p.size(); ++i) if (p[i] == L"mods") own_mods.insert(p[i + 1]);
    }
    std::vector<wstr> theirs;
    for (auto& m : list_dir(dir + L"Mods", L"*", true, false)) if (!own_mods.count(lower(m))) theirs.push_back(m);
    std::stable_partition(listed.begin(), listed.end(), [](const wstr& f) { return !ieq(file_part(f), L"UE4SS.dll"); });
    for (auto& f : listed) {
        if (!theirs.empty() && ends_with_i(f, L"\\mods.txt")) continue;
        delete_file(g.bin_dir + f);
        if (is_file(g.bin_dir + f)) return false;
    }
    delete_file(dir + MARK);
    if (ieq(no_slash(dir), no_slash(g.bin_dir))) { delete_tree(dir + L"Mods\\" + MOD); delete_file(dir + L"UE4SS.log"); return true; }
    if (theirs.empty()) { delete_tree(dir); return true; }   // with what UE4SS made at runtime (logs, caches)
    for (auto& e : list_dir(dir, L"*", true, true)) if (!ieq(e, L"Mods")) delete_tree(dir + e);
    for (auto& m : list_dir(dir + L"Mods", L"*", true, false)) if (own_mods.count(lower(m))) delete_tree(dir + L"Mods\\" + m);
    log_line(L"In-game check removed from " + g.name + fmt(L"; %d of your own mods kept in ", (int)theirs.size()) + dir + L"Mods");
    return true;
}
bool live_install(const Game& g, const Selection& s, const std::vector<Entry>& entries, const std::function<void(const wstr&, double)>& progress, wstr& err) {
    if (!g.anticheat.empty()) { err = L"Live mode isn't available for games with anti-cheat (" + g.anticheat + L")."; return false; }
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (!dir_writable(g.bin_dir)) { err = L"Surreal can't write to the game's folder (" + g.bin_dir + L"). Run Surreal as administrator for this game, or move the game out of a protected folder."; return false; }
    LiveState st = live_state(g);
    if (!st.ue4ss) {
        wstr ex;
        if (!ensure_ue4ss(ex, progress, err)) return false;
        if (progress) progress(L"Adding Surreal's mod to the game", 1);
        auto skip_mods = [](const wstr& rel) {
            wstr r = lower(rel);
            size_t m = r.find(L"mods\\");
            if (m == wstr::npos || (m && r[m - 1] != L'\\')) return false;
            wstr rest = r.substr(m + 5);
            if (rest.empty() || rest == L"mods.txt" || rest == L"mods.json") return false;
            return !(starts_with_i(rest, L"shared") || starts_with_i(rest, L"consoleenablermod"));
        };
        if (is_file(g.bin_dir + L"dwmapi.dll")) { err = L"Another mod already uses dwmapi.dll in this game's folder, so UE4SS can't load. Remove that mod first, or install UE4SS yourself."; return false; }
        std::vector<wstr> files;
        list_tree(ex, L"", skip_mods, files);
        // The list goes in first, so whatever happens Surreal knows what to take out. dwmapi.dll, which loads the rest, goes in last.
        std::stable_partition(files.begin(), files.end(), [](const wstr& f) { return !ieq(f, L"dwmapi.dll"); });
        wstr mark_file = g.bin_dir + (is_file(ex + L"ue4ss\\UE4SS.dll") ? L"ue4ss\\" : L"") + MARK;
        str mark = "Installed by Surreal " SURREAL_VERSION_A ". Surreal removes these files when you turn off the in-game check or uninstall Surreal.\n";
        for (auto& f : files) mark += narrow(f) + "\n";
        bool ok = write_file(mark_file, mark);
        for (auto& f : files) {
            if (!ok) break;
            if (ends_with_i(f, L"\\mods.txt") && is_file(g.bin_dir + f)) continue;   // kept with the user's own mods from last time
            ok = copy_file(ex + f, g.bin_dir + f);
        }
        st = live_state(g);
        if (!ok || !st.ue4ss) {
            remove_ours(g, parent_of(mark_file) + L"\\");
            err = L"Couldn't copy UE4SS into the game folder.";
            return false;
        }
        // Quiet settings: no console windows, no hot reload.
        str raw; int enc = ENC_UTF8;
        if (read_file(st.ue4ss_dir + L"UE4SS-settings.ini", raw)) {
            wstr t = decode_text(raw, &enc);
            set_ini_value(t, L"ConsoleEnabled", L"0");
            set_ini_value(t, L"GuiConsoleEnabled", L"0");
            set_ini_value(t, L"GuiConsoleVisible", L"0");
            set_ini_value(t, L"EnableHotReloadSystem", L"0");
            write_file(st.ue4ss_dir + L"UE4SS-settings.ini", encode_text(t, enc));
        }
        st = live_state(g);
    }
    wstr md = mod_dir(st);
    mkdirs(md + L"Scripts");
    if (!write_file(md + L"Scripts\\main.lua", LUA) || !write_file(md + L"enabled.txt", "")) { err = L"Couldn't write Surreal's Live mode files into the game folder."; return false; }
    return live_write_list(g, s, entries, err);
}
bool live_remove(const Game& g, wstr& err) {
    LiveState st = live_state(g);
    if (!st.ue4ss) return true;
    if (game_running(g)) { err = L"Close the game first."; return false; }
    if (st.ours) {
        if (!remove_ours(g, st.ue4ss_dir) || live_state(g).ue4ss) { err = L"Some UE4SS files couldn't be removed. Close the game and try again."; return false; }
        return true;
    }
    // Someone else's UE4SS: remove only Surreal's mod.
    delete_tree(mod_dir(st));
    write_mods_txt(st, false, false);
    return !is_dir(mod_dir(st)) || (err = L"Couldn't remove Surreal's Live mode files.", false);
}
