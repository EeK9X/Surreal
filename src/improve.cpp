// Surreal: an improvement that isn't a line in a settings file: intro videos a game plays whatever Game.ini says.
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
