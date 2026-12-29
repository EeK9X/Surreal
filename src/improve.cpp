// Surreal: improvements that aren't lines in a settings file: intro videos a game plays whatever Game.ini says, and the game's own HDR switch.
#include "surreal.h"

// Dead Island 2 plays its logo videos itself. Without the files it goes on to the next one. Surreal renames them and never deletes them.
// BootLoop stays: the game shows it while loading.
static const wchar_t* OFF = L".surreal-off";
static std::vector<wstr> movies(const Game& g) {
    std::vector<wstr> out;
    if (!g.install_dir.empty() && ieq(g.project, L"DeadIsland"))
        for (auto f : { L"BootAMDLogo.mp4", L"BootLogo.mp4", L"BootLogo_4K.mp4" }) out.push_back(g.install_dir + L"DeadIsland\\Content\\Movies\\" + f);
    return out;
}
bool has_movies(const Game& g) { return !movies(g).empty(); }
bool movies_off(const Game& g) {
    for (auto& m : movies(g)) if (is_file(m + OFF)) return true;
    return false;
}
bool set_movies(const Game& g, bool off, wstr& err) {
    bool ok = true;
    for (auto& m : movies(g)) {
        wstr aside = m + OFF;
        // Both there: a game update or repair brought the video back, so the older copy goes.
        if (is_file(m) && is_file(aside)) ok = delete_file(aside) && ok;
        if (is_file(off ? m : aside)) ok = MoveFileExW((off ? m : aside).c_str(), (off ? aside : m).c_str(), 0) && ok;
    }
    if (!ok) err = L"Surreal couldn't rename the intro videos in " + g.install_dir + L"DeadIsland\\Content\\Movies.";
    return ok;
}

// The game's own HDR switch in GameUserSettings.ini, where its menu keeps it. Games\<game>.ini remembers what it was.
static const wchar_t* HDR_KEY = L"bUseHDRDisplayOutput";
static bool write_game_hdr(const Game& g, const wstr& value) {
    wstr p = g.config_dir + L"GameUserSettings.ini";
    str raw; int enc = ENC_UTF8;
    if (g.config_dir.empty() || !read_file(p, raw)) return false;
    wstr t = decode_text(raw, &enc);
    for (size_t at = 0; at < t.size();) {
        size_t end = t.find(L'\n', at), eq = t.find(L'=', at);
        if (end == wstr::npos) end = t.size();
        if (eq < end && ieq(trim(t.substr(at, eq - at)), HDR_KEY)) {
            size_t stop = end > eq + 1 && t[end - 1] == L'\r' ? end - 1 : end;
            t.replace(eq + 1, stop - eq - 1, value);
            return write_file(p, encode_text(t, enc));
        }
        at = end + 1;
    }
    return false;
}
bool game_hdr_switch(const Game& g) { return ini_read(game_file(g, L".ini"), L"HDR", L"Game") == L"1"; }
bool game_hdr_changed(const Game& g) { return !ini_read(game_file(g, L".ini"), L"HDR", L"GameWas").empty(); }
bool set_game_hdr_switch(const Game& g, bool on) {
    wstr one = L"1", err;
    if (on && !remember_game(g, err)) return false;   // so uninstall can put it back
    return (on || game_hdr_back(g)) && ini_write(game_file(g, L".ini"), L"HDR", L"Game", on ? &one : nullptr);
}
void game_hdr_before_play(const Game& g) {
    if (!hdr_switch(g) || !game_hdr_switch(g) || game_hdr(g) != T_NO) return;
    wstr was = menu_setting(g, HDR_KEY);
    if (!ini_write(game_file(g, L".ini"), L"HDR", L"GameWas", &was) || !write_game_hdr(g, L"True")) log_line(L"The game's own HDR couldn't be turned on for " + g.name);
}
bool game_hdr_back(const Game& g) {
    wstr f = game_file(g, L".ini"), was = ini_read(f, L"HDR", L"GameWas");
    if (was.empty()) return true;
    if (game_hdr(g) != T_UNKNOWN && !write_game_hdr(g, was)) return false;   // no such setting any more: nothing to put back
    return ini_write(f, L"HDR", L"GameWas", nullptr);
}
