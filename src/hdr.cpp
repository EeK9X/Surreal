// Surreal: Windows HDR. The check only reads. The switch (Experimental, off by default, per game) turns HDR on for the main screen
// before Play and off again after the game, and only when Surreal turned it on: Data\hdr.ini says for which screen and game. That note isn't
// in Surreal.ini, because the settings backup copies that one and would bring an old note back.
#include "surreal.h"
#include <thread>

// Windows 11 24H2's HDR calls, not in MinGW's headers yet. Windows refuses a call whose size it doesn't know, and then the older ones are used.
// They are needed there because the older "advanced color" also counts Windows' color management on SDR screens.
struct ColorInfo2 { DISPLAYCONFIG_DEVICE_INFO_HEADER header; UINT32 flags; UINT32 encoding; UINT32 bits; UINT32 mode; };   // mode: 0 SDR, 1 wide color, 2 HDR
struct SetState { DISPLAYCONFIG_DEVICE_INFO_HEADER header; UINT32 on; };
static const int GET_COLOR_INFO_2 = 15, SET_HDR = 16, SET_WIDE_COLOR = 17, HDR_SUPPORTED = 1 << 4, WIDE_COLOR_ON = 1 << 7;

struct Screen { LUID adapter = {}; UINT32 id = 0; wstr path; bool main = false; };   // path: the same after a restart, unlike the other two
template <class T> static T request(const Screen& s, int type) {
    T t = {};
    t.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)type; t.header.size = sizeof(t); t.header.adapterId = s.adapter; t.header.id = s.id;
    return t;
}
static wstr test_file() { return env(L"SURREAL_TEST_HDR"); }
static std::vector<Screen> screens() {
    std::vector<Screen> out;
    if (!test_file().empty()) { Screen t; t.path = L"test"; t.main = true; return { t }; }
    std::vector<DISPLAYCONFIG_PATH_INFO> paths; std::vector<DISPLAYCONFIG_MODE_INFO> modes;
    LONG r = ERROR_INSUFFICIENT_BUFFER;
    for (int i = 0; i < 3 && r == ERROR_INSUFFICIENT_BUFFER; ++i) {   // a screen can be plugged in between the two calls
        UINT32 np = 0, nm = 0;
        if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS) return out;
        paths.resize(np); modes.resize(nm);
        r = QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths.data(), &nm, modes.data(), nullptr);
        paths.resize(np); modes.resize(nm);
    }
    if (r != ERROR_SUCCESS) return out;
    for (auto& p : paths) {
        Screen s; s.adapter = p.targetInfo.adapterId; s.id = p.targetInfo.id;
        auto n = request<DISPLAYCONFIG_TARGET_DEVICE_NAME>(s, DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME);
        if (DisplayConfigGetDeviceInfo(&n.header) != ERROR_SUCCESS) continue;
        s.path = n.monitorDevicePath;
        if (p.sourceInfo.modeInfoIdx < modes.size()) { auto& at = modes[p.sourceInfo.modeInfoIdx].sourceMode.position; s.main = at.x == 0 && at.y == 0; }
        out.push_back(s);
    }
    return out;
}
static wstr note_file() { return g_data_dir + L"hdr.ini"; }
// Tests: SURREAL_TEST_HDR is a file holding 0 or 1 that stands in for the main screen. SURREAL_TEST_HDR_MODE: "late" (Windows reports the
// change a second later) or "ignored" (Windows says yes and does nothing).
static bool newer_calls(const Screen& s, ColorInfo2& now) {
    now = request<ColorInfo2>(s, GET_COLOR_INFO_2);
    return DisplayConfigGetDeviceInfo(&now.header) == ERROR_SUCCESS;
}
static bool is_on(const Screen& s, bool& supported) {
    if (wstr f = test_file(); !f.empty()) { str v; supported = read_file(f, v); return v == "1"; }
    ColorInfo2 now;
    if (newer_calls(s, now)) { supported = now.flags & HDR_SUPPORTED; return now.mode == 2; }
    auto old = request<DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO>(s, DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO);
    // Bit 2: Windows' color management uses advanced color on an SDR screen. Not HDR, and the older call would switch that instead.
    supported = DisplayConfigGetDeviceInfo(&old.header) == ERROR_SUCCESS && (old.value & 1) && !(old.value & 4);
    return supported && (old.value & 2);
}
static LONG ask(const Screen& s, bool on) {   // Windows' answer to the call; the screen itself changes later
    if (wstr f = test_file(); !f.empty()) {
        wstr mode = env(L"SURREAL_TEST_HDR_MODE");
        if (mode == L"ignored") return ERROR_SUCCESS;
        if (mode == L"late") { std::thread([f, on] { Sleep(1000); write_file(f, on ? "1" : "0"); }).detach(); return ERROR_SUCCESS; }
        return write_file(f, on ? "1" : "0") ? ERROR_SUCCESS : ERROR_GEN_FAILURE;
    }
    // Never the older call where the newer one exists: there it can also switch "Automatically manage color for apps".
    if (ColorInfo2 now; newer_calls(s, now)) { auto r = request<SetState>(s, SET_HDR); r.on = on; return DisplayConfigSetDeviceInfo(&r.header); }
    auto r = request<DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE>(s, DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE);
    r.value = on;
    return DisplayConfigSetDeviceInfo(&r.header);
}
static wstr color_text(const Screen& s) {   // for the log: what Windows says about the screen
    ColorInfo2 now;
    if (!test_file().empty()) return L"test";
    return newer_calls(s, now) ? fmt(L"mode %u, flags 0x%x, %u bit", now.mode, now.flags, now.bits) : wstr(L"older Windows");
}
// Windows says yes before the screen has switched, so this waits for the change.
// always: asks even when it already looks right, to undo a change that may still be on its way.
static bool set_on(const Screen& s, bool on, bool always) {
    bool sup, ok = false;
    if (!always && is_on(s, sup) == on) return true;
    wstr before = color_text(s);
    ULONGLONG t0 = GetTickCount64();
    LONG r = ask(s, on);
    while (r == ERROR_SUCCESS && !(ok = is_on(s, sup) == on) && GetTickCount64() - t0 < 5000) Sleep(50);
    log_line(fmt(L"Windows HDR %s: answer %d, %s after %d ms", on ? L"on" : L"off", (int)r, ok ? L"done" : L"no change", (int)(GetTickCount64() - t0)) + L" (" + before + L"; then " + color_text(s) + L")");
    return ok;
}
// "Automatically manage color for apps" (Windows 11 24H2 and later). After HDR goes off, Windows can show it as on without using it, so colors
// look dull until it's switched off and on again. Data\colors.ini names the screens that are owed this, from before HDR goes off until
// it's done, so it also happens after a late switch or a stop halfway, and the setting is never left off.
static wstr colors_note() { return g_data_dir + L"colors.ini"; }
static bool colors_owed(const Screen& s) { return ini_read(colors_note(), L"Colors", s.path) == L"1"; }
static bool set_colors_owed(const Screen& s, bool owed) {
    wstr one = L"1"; str left;
    if (!ini_write(colors_note(), L"Colors", s.path, owed ? &one : nullptr)) return false;
    int enc;
    if (!owed && read_file(colors_note(), left) && decode_text(left, &enc).find(L"=1") == wstr::npos) delete_file(colors_note());
    return true;
}
static bool colors_on(const Screen& s) {
    if (wstr f = test_file(); !f.empty()) { str v; read_file(f + L".colors", v); return !v.empty() && v.back() == '1'; }   // tests: every change, in order
    ColorInfo2 now;
    return newer_calls(s, now) && (now.flags & WIDE_COLOR_ON);
}
static bool set_colors(const Screen& s, bool on) {
    LONG r = ERROR_SUCCESS;
    if (wstr f = test_file(); !f.empty()) { str v; read_file(f + L".colors", v); if (env(L"SURREAL_TEST_COLORS_MODE").empty()) write_file(f + L".colors", v + (on ? "1" : "0")); }
    else { auto c = request<SetState>(s, SET_WIDE_COLOR); c.on = on; r = DisplayConfigSetDeviceInfo(&c.header); }
    ULONGLONG t0 = GetTickCount64();
    while (r == ERROR_SUCCESS && colors_on(s) != on && GetTickCount64() - t0 < 3000) Sleep(50);
    bool ok = colors_on(s) == on;
    log_line(fmt(L"Windows color management %s: answer %d, %s (", on ? L"on" : L"off", (int)r, ok ? L"done" : L"no change") + color_text(s) + L")");
    return ok;
}
static bool colors_cycle(const Screen& s) {   // for a screen that's owed it, with HDR off
    if (colors_on(s) && !set_colors(s, false)) {   // Windows refused, or is late: make sure it ends up on
        if (set_colors(s, true)) set_colors_owed(s, false);
        return false;
    }
    Sleep(500);
    for (int i = 0; i < 3; ++i) if (set_colors(s, true)) return set_colors_owed(s, false);
    return false;
}
bool colors_waiting() { return is_file(colors_note()); }
bool colors_finish() {
    bool sup;
    for (auto& s : screens()) if (colors_owed(s) && !is_on(s, sup)) colors_cycle(s);
    return !colors_waiting();
}
bool colors_reset() {
    bool sup;
    for (auto& s : screens()) if (s.main) return !is_on(s, sup) && (colors_owed(s) || (colors_on(s) && set_colors_owed(s, true))) && colors_cycle(s);
    return false;
}
HdrState hdr_state() {
    HdrState h;
    for (auto& s : screens()) if (s.main) { h.on = is_on(s, h.supported); h.colors = colors_on(s); h.screen = s.path; break; }
    return h;
}
static bool set_screen(const wstr& path, bool on, bool always = false) {
    for (auto& s : screens()) if (ieq(s.path, path)) {
        bool sup;
        if (!on && (always || is_on(s, sup)) && colors_on(s)) set_colors_owed(s, true);
        bool ok = set_on(s, on, always);
        if (ok && !on && colors_owed(s)) { Sleep(500); colors_cycle(s); }
        return ok;
    }
    log_line(L"Windows HDR: the screen isn't connected");
    return false;
}
bool hdr_turn(bool on) {
    HdrState h = hdr_state();
    if (!h.supported || !set_screen(h.screen, on)) return false;
    delete_file(note_file());   // the user's own choice now, so it isn't undone after a game
    return true;
}

bool hdr_switch(const Game& g) { return ini_read(game_file(g, L".ini"), L"HDR", L"Switch") == L"1"; }
bool set_hdr_switch(const Game& g, bool on) {
    wstr one = L"1";
    bool ok = ini_write(game_file(g, L".ini"), L"HDR", L"Switch", on ? &one : nullptr);
    settings_changed();
    return ok;
}
wstr hdr_waiting_for() { return ini_read(note_file(), L"HDR", L"Exe"); }
bool hdr_before_play(const Game& g) {
    wstr before = hdr_waiting_for(), exe = file_part(g.exe);
    if (!hdr_switch(g)) {   // still on for the last game, which has closed: this one starts without it
        if (!before.empty() && !find_process(before)) hdr_put_back();
        return true;
    }
    HdrState h = hdr_state();
    if (h.on) return before.empty() || ini_write(note_file(), L"HDR", L"Exe", &exe);   // on for the last game: off after this one
    if (!before.empty()) hdr_put_back();   // that was for another screen
    // Written down first, so it's undone even if Surreal or Windows stops in between.
    if (!h.supported || !ini_write(note_file(), L"HDR", L"Screen", &h.screen) || !ini_write(note_file(), L"HDR", L"Exe", &exe)) return false;
    if (set_screen(h.screen, true)) return true;
    if (set_screen(h.screen, false, true)) delete_file(note_file());
    return false;
}
void hdr_play_failed(const wstr& before) {
    if (before.empty()) hdr_put_back();
    else if (!hdr_waiting_for().empty()) ini_write(note_file(), L"HDR", L"Exe", &before);
}
bool hdr_put_back() {
    if (hdr_waiting_for().empty()) return true;
    if (!set_screen(ini_read(note_file(), L"HDR", L"Screen"), false)) return false;   // for example, that screen isn't connected now: tried again later
    return delete_file(note_file());
}
Tri game_hdr(const Game& g) {
    wstr v = menu_setting(g, L"bUseHDRDisplayOutput");
    return ieq(v, L"True") ? T_YES : ieq(v, L"False") ? T_NO : T_UNKNOWN;
}
bool renodx_installed(const Game& g) { return !g.bin_dir.empty() && !list_dir(g.bin_dir, L"renodx*.addon*").empty(); }
