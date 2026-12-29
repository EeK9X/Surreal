// Surreal: Windows HDR. The check only reads. The switch (Experimental, off by default, per game) turns HDR on for the main screen
// before Play and off again after the game, and only when Surreal turned it on: Data\hdr.ini says for which screen and game. That note isn't
// in Surreal.ini, because the settings backup copies that one and would bring an old note back.
#include "surreal.h"

// Windows 11 24H2's HDR calls, not in MinGW's headers yet. Windows refuses a call whose size it doesn't know, and then the older ones are used.
// They are needed there because the older "advanced color" also counts Windows' color management on SDR screens.
struct ColorInfo2 { DISPLAYCONFIG_DEVICE_INFO_HEADER header; UINT32 flags; UINT32 encoding; UINT32 bits; UINT32 mode; };   // mode: 0 SDR, 1 wide color, 2 HDR
struct SetHdr { DISPLAYCONFIG_DEVICE_INFO_HEADER header; UINT32 on; };
static const int GET_COLOR_INFO_2 = 15, SET_HDR = 16, HDR_SUPPORTED = 1 << 4;

struct Screen { LUID adapter = {}; UINT32 id = 0; wstr path; bool main = false; };   // path: the same after a restart, unlike the other two
template <class T> static T request(const Screen& s, int type) {
    T t = {};
    t.header.type = (DISPLAYCONFIG_DEVICE_INFO_TYPE)type; t.header.size = sizeof(t); t.header.adapterId = s.adapter; t.header.id = s.id;
    return t;
}
static std::vector<Screen> screens() {
    std::vector<Screen> out;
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
static bool is_on(const Screen& s, bool& supported) {
    auto now = request<ColorInfo2>(s, GET_COLOR_INFO_2);
    if (DisplayConfigGetDeviceInfo(&now.header) == ERROR_SUCCESS) { supported = now.flags & HDR_SUPPORTED; return now.mode == 2; }
    auto old = request<DISPLAYCONFIG_GET_ADVANCED_COLOR_INFO>(s, DISPLAYCONFIG_DEVICE_INFO_GET_ADVANCED_COLOR_INFO);
    supported = DisplayConfigGetDeviceInfo(&old.header) == ERROR_SUCCESS && (old.value & 1);
    return supported && (old.value & 2);
}
static bool set_on(const Screen& s, bool on) {
    auto now = request<SetHdr>(s, SET_HDR);
    now.on = on;
    auto newer = request<ColorInfo2>(s, GET_COLOR_INFO_2);
    if (DisplayConfigGetDeviceInfo(&newer.header) == ERROR_SUCCESS) {
        if (DisplayConfigSetDeviceInfo(&now.header) != ERROR_SUCCESS) return false;
    } else {
        auto old = request<DISPLAYCONFIG_SET_ADVANCED_COLOR_STATE>(s, DISPLAYCONFIG_DEVICE_INFO_SET_ADVANCED_COLOR_STATE);
        old.value = on;
        if (DisplayConfigSetDeviceInfo(&old.header) != ERROR_SUCCESS) return false;
    }
    bool sup;
    return is_on(s, sup) == on;
}
// Tests: SURREAL_TEST_HDR is a file holding 0 or 1 that stands in for the main screen.
static wstr test_file() { return env(L"SURREAL_TEST_HDR"); }
HdrState hdr_state() {
    HdrState h;
    if (wstr f = test_file(); !f.empty()) { str v; h.supported = read_file(f, v); h.on = v == "1"; h.screen = L"test"; return h; }
    for (auto& s : screens()) if (s.main) { h.on = is_on(s, h.supported); h.screen = s.path; break; }
    return h;
}
static bool set_screen(const wstr& path, bool on) {
    if (wstr f = test_file(); !f.empty()) return write_file(f, on ? "1" : "0");
    for (auto& s : screens()) if (ieq(s.path, path)) return set_on(s, on);
    return false;
}

bool hdr_switch(const Game& g) { return ini_read(game_file(g, L".ini"), L"HDR", L"Switch") == L"1"; }
bool set_hdr_switch(const Game& g, bool on) {
    wstr one = L"1";
    bool ok = ini_write(game_file(g, L".ini"), L"HDR", L"Switch", on ? &one : nullptr);
    settings_changed();
    return ok;
}
static wstr note_file() { return g_data_dir + L"hdr.ini"; }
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
    hdr_put_back();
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
