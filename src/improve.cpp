// Surreal: an improvement that isn't a line in a settings file: intro videos a game plays whatever Game.ini says.
#include "surreal.h"

// Dead Island 2 plays its logo videos itself. Without the files it goes on to the next one. Surreal renames them and never deletes them.
// BootLoop stays: the game shows it while loading. The legal and autosave screens aren't videos.
static const wchar_t* OFF = L".surreal-off";
static const wchar_t* const MOVIES[] = { L"Movies\\BootAMDLogo.mp4", L"Movies\\BootLogo.mp4", L"Movies\\BootLogo_4K.mp4", L"DI2\\Movies\\Intro.mp4", L"DI2\\Movies\\Intro_4K.mp4",
                                         L"DI2\\Movies\\DeadIsland_Titles.mp4", L"DI2\\Movies\\DeadIsland_Titles_4K.mp4" };
static std::vector<wstr> movies(const Game& g) {
    std::vector<wstr> out;
    if (!g.install_dir.empty() && ieq(g.project, L"DeadIsland")) for (auto f : MOVIES) out.push_back(g.install_dir + L"DeadIsland\\Content\\" + f);
    return out;
}
bool has_movies(const Game& g) { return !movies(g).empty(); }
bool movies_off(const Game& g) {
    for (auto& m : movies(g)) if (is_file(m + OFF)) return true;
    return false;
}
bool set_movies(const Game& g, bool off, wstr& err) {
    if (!has_movies(g)) return true;
    bool ok = true;
    int renamed = 0;
    for (auto& m : movies(g)) {
        wstr aside = m + OFF;
        // Both there: a game update or repair brought the video back, so the older copy goes.
        if (is_file(m) && is_file(aside)) ok = delete_file(aside) && ok;
        wstr from = off ? m : aside;
        if (!is_file(from)) continue;
        if (MoveFileExW(from.c_str(), (off ? aside : m).c_str(), 0)) ++renamed; else ok = false;
    }
    if (renamed) log_line(fmt(L"Intro videos: %d renamed", renamed));
    if (!ok) err = L"Surreal couldn't rename the intro videos in " + g.install_dir + L"DeadIsland\\Content.";
    else if (off && !movies_off(g)) {   // another store's copy can name them differently: the log says what is there
        for (auto d : { L"Movies", L"DI2\\Movies" }) {
            wstr names;
            for (auto& f : list_dir(g.install_dir + L"DeadIsland\\Content\\" + d, L"*")) names += L" " + f;
            log_line(wstr(L"Intro videos: none known in ") + d + L", found:" + (names.empty() ? L" nothing" : names));
        }
        err = L"Surreal found none of the intro videos it knows in " + g.install_dir + L"DeadIsland\\Content.";
        ok = false;
    }
    return ok;
}
