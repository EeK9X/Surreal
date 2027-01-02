// Surreal: game model, tweak catalog, apply engine, Live mode and external tools.
#pragma once
#include "common.h"

// ---------------------------------------------------------------- games
enum Store { ST_STEAM, ST_EPIC, ST_GOG, ST_XBOX, ST_MANUAL, ST_EA };
enum Engine { E_UNREAL, E_UNITY, E_FROSTBITE, E_RE, E_OTHER };
enum Tri { T_UNKNOWN = -1, T_NO = 0, T_YES = 1 };

struct Game {
    wstr id;                 // steam:1462040, epic:<AppName>, gog:<id>, xbox:<folder>, manual:<hash>
    wstr name;
    int store = ST_MANUAL;
    wstr install_dir;        // the store's install folder (game root)
    wstr exe;                // the real (shipping) executable
    wstr bin_dir;            // folder of exe, with slash (Binaries\Win64\ or WinGDK\)
    wstr project;            // Unreal project name (folder above Binaries)
    wstr platform;           // Windows | WindowsNoEditor | WinGDK (Saved\Config subfolder)
    int ue_major = 0, ue_minor = 0;
    bool ver_guessed = true;
    wstr ver_source;         // "build string", "IoStore", "pak", "file version", "guess"
    wstr anticheat;          // name of the anti-cheat found, empty if none
    wstr config_dir;         // ...\Saved\Config\<Platform>\ (empty: unknown yet)
    bool config_confirmed = false;   // the game itself wrote there (GameUserSettings.ini or Engine.ini present)
    wstr saved_dir;          // ...\Saved\ (with slash)
    wstr steam_appid, epic_app, epic_ns, epic_item;
    wstr art_hero, art_capsule;      // local library art, may be empty
    // Engines other than Unreal (engines.cpp)
    int engine = E_UNREAL;
    int eng_ver = 0;                 // Unity: year*100+minor (2022.3 -> 202203, 5.6 -> 506); 0 unknown or no versions
    wstr eng_text;                   // "2022.3.20f1"
    wstr data_dir;                   // Unity: <Game>_Data\ (boot.config lives here)
    bool il2cpp = false;             // Unity: compiled scripts (GameAssembly.dll) rather than Mono
    int ver() const { return ue_major * 100 + ue_minor; }
    int ev() const { return engine == E_UNREAL ? ver() : eng_ver; }   // version for catalog guards
    bool unreal() const { return engine == E_UNREAL; }
    wstr engine_name() const;        // "Unreal Engine 5.3", "Unity 2022.3.20f1", "Frostbite", "RE Engine", "Other engine"
    bool ue5() const { return ue_major >= 5; }
    wstr ver_text() const { return ue_major ? fmt(L"%d.%d", ue_major, ue_minor) : wstr(L"?"); }
    wstr store_text() const;
};

int game_group(const Game& g);   // sidebar group: 0 UE5, 1 UE4, 2 Unity, 3 Frostbite, 4 RE Engine, 5 other
std::vector<Game> scan_games(const std::function<void(const wstr&)>& progress);
bool game_from_path(const wstr& exe_or_folder, Game& g, wstr& why);   // manual add
void detect_engine(Game& g);
// Upscaler settings compiled into the game's program. Reading it takes a moment the first time, so the window does that on another thread.
enum ProgramName { PN_READABLE, PN_DLSS, PN_DLSS_QUALITY, PN_DLSS_QUALITY_SCALE, PN_DLAA, PN_DLSS_PRESET, PN_MODEL_K, PN_MODEL_L, PN_MODEL_M,
                   PN_FSR4, PN_FSR, PN_FSR3, PN_FSR2, PN_XESS, PN_XESS_SCALE, PN_COUNT };
bool program_known(const Game& g);               // already read (never reads it)
bool program_tried(const Game& g);               // read, or couldn't be
bool program_has(const Game& g, int name);       // false until it's read
void program_read(const Game& g);                // reads it unless that's done; blocks
wstr menu_setting(const Game& g, const wchar_t* key);   // from GameUserSettings.ini, whatever the section: games put their own class name there
int menu_fps_cap(const Game& g);                 // the frame-rate limit set in the game's own menu, 0 if none; read again after 2 s
void resolve_config(Game& g);
wstr find_config_written_since(const Game& g, unsigned long long since);   // watches for the game creating its config folder
wstr detect_anticheat(const wstr& root, const wstr& bin_dir);
std::vector<wstr> saved_candidates(const Game& g);
bool game_running(const Game& g);
wstr launch_uri(const Game& g, const wstr& args);   // through the game's store; empty: started directly
wstr launch_game(const Game& g, const wstr& args);   // returns an error text, empty on success

// ---------------------------------------------------------------- tweak catalog
enum Cat { C_STUTTER, C_CLARITY, C_QUALITY, C_LIGHTING, C_INPUT, C_UPSCALER, C_IMPROVE, C_COUNT };
enum Need : unsigned { N_RT = 1, N_LUMEN = 2, N_NANITE = 4, N_HWRT_LUMEN = 8, N_NO_LUMEN = 16, N_DX12 = 32,
                      N_DLSS_RR = 64,      // the game ships DLSS Ray Reconstruction and this PC has an NVIDIA card
                      N_VRAM12 = 128,      // not preset below 12 GB of graphics memory (shown with a warning)
                      N_VRAM16 = 256,      // hidden below 16 GB of graphics memory
                      N_ISHIMURA = 512,    // Dead Space with Ishimura Patch installed
                      N_NO_ISHIMURA = 1024 };   // hidden when Ishimura Patch is installed (it does the same job)
enum TFlag : unsigned { F_COSTLY = 1, F_EXPERIMENTAL = 2, F_MENU = 4, F_ULTRAWIDE = 8, F_RISKY = 16,
                        F_LIVE = 32,       // only takes effect when set in the running game (in-game check or UUU)
                        F_LAG = 64,        // adds some input lag
                        F_DLSS = 128,      // needs DLSS chosen in the game's menu
                        F_KEEP = 512,      // the user's own choice: presets leave it alone, and it stays when switching between them
                        F_OWN = 1024,      // like F_KEEP for presets, for one of the Improvements
                        F_ARGS = 256 };    // a launch option: only when the game is started from Surreal
enum Profile { P_GAME, P_FIXES, P_RECOMMENDED, P_MAX, P_CUSTOM, P_STUTTER, P_COUNT };   // saved as numbers: new ones go last

struct Choice { const wchar_t* label; const wchar_t* lines; };
struct Tweak {
    const char* id;
    int cat;
    const wchar_t* group;      // section inside the tab
    const wchar_t* title;
    const wchar_t* desc;
    int min_ver, max_ver;      // 0 / 9999 = any
    unsigned needs, flags;
    int pre[3];                // choice index for Fixes only, Recommended, Max quality (Least stutter: stutter_choice)
    Choice ch[6];              // ch[0] is always the game's own value (no lines)
    const wchar_t* only = nullptr;   // game-specific: "steam:1774580|project:SwGame|exe:Name.exe" (null: every game)
    int engine = E_UNREAL;           // the engine the lines are for
    int count() const { int n = 0; while (n < 6 && ch[n].label) ++n; return n; }
};
extern const Tweak TWEAKS[];
extern const int TWEAK_COUNT;
const wchar_t* cat_name(int c);
int tweak_index(const char* id);
bool tweak_for_game(const Tweak& t, const Game& g);
wstr choice_lines(const Tweak& t, int ch, const Game& g);     // what a choice writes for this game; empty: nothing, so it isn't offered
bool choice_usable(const Tweak& t, int ch, const Game& g);

// Capabilities, learned from Live mode's probe or the game's log
struct Caps {
    int rt = T_UNKNOWN;          // the game ships with ray tracing (r.RayTracing project setting)
    int lumen_gi = T_UNKNOWN;    // uses Lumen global illumination
    int lumen_refl = T_UNKNOWN;
    int hw_lumen = T_UNKNOWN;    // already uses hardware Lumen
    int nanite = T_UNKNOWN;
    int vsm = T_UNKNOWN;
    int readback = T_UNKNOWN;    // the engine can read CVars back (KismetSystemLibrary getters)
    wstr source;                 // "Live mode, 21 Nov 22:14" or "game log"
    unsigned long long when = 0;
};

// Per-game choices, saved in Data\Games\<id>.ini
struct Selection {
    int profile = P_RECOMMENDED;
    std::map<str, int> pick;     // tweak id -> choice
    wstr custom;                 // Advanced: extra lines (same syntax as the catalog)
    bool live = false;           // Live mode (UE4SS + Surreal's Lua mod)
    bool live_after_off = false;   // the preset Off took the in-game check out; the next preset brings it back
    bool lock_file = true;       // set Engine.ini read-only after writing
    bool device_profile = true;  // also write CVars into DeviceProfiles.ini (beats the game's device profile)
    bool console = false;        // unlock the in-game console (Live mode)
    wstr launch_args;            // extra launch options (-dx11 / -dx12 ...)
    bool unread = false;         // the saved ones are there but couldn't be read: save_selection leaves them alone
};

struct Availability { bool shown = true, usable = true, never = false; wstr why; };   // never: this game has nothing it could change
Availability tweak_available(const Tweak& t, const Game& g, const Caps& c);
int preset_choice(const Tweak& t, int profile, const Game& g, const Caps& c);
void load_selection(const Game& g, Selection& s);
bool save_selection(const Game& g, const Selection& s);   // false: not all of it could be written
Caps load_caps(const Game& g);
void save_caps(const Game& g, const Caps& c);
int effective_choice(const Tweak& t, const Selection& s, const Game& g, const Caps& c);
void keep_own_picks(Selection& s);               // drops the picks a preset replaces, keeps the F_KEEP and F_OWN ones
bool dlss_from_mod(const Game& g);               // DLSS files in the folder of a game that can't use them itself
int detect_profile(const Selection& s, const Game& g, const Caps& c);   // P_CUSTOM when picks differ from every preset
bool hw_lumen_active(const Selection& s, const Game& g, const Caps& c);
int pool_mb();                                   // texture pool for this PC's graphics card, 0 if unknown
wstr game_file(const Game& g, const wstr& ext);  // Data\Games\<id><ext>
wstr safe_id(const wstr& id);                    // the id as a file name
bool game_named(const wstr& name);               // a file or folder Surreal named after a game's id
std::vector<wstr> game_files_in(const wstr& dir);   // the ones in dir\Games. Another program can keep its own files there.
bool is_custom_header(const wstr& line);         // an Advanced line that is only a [Section], not one with the section in front
wstr add_lines(const wstr& custom, const wstr& more);   // Advanced lines, each under the section it had
extern const wchar_t* const PROFILE_NAMES[P_COUNT];
void settings_changed();                         // mirrors settings to the optional backup folder (app.cpp)

// ---------------------------------------------------------------- apply engine
struct Entry {               // one concrete setting
    wstr file;               // Engine | Game | Input | DeviceProfiles
    wstr section;            // SystemSettings, /Script/Engine.StreamingSettings, ...
    wstr key, value;
    bool cvar = false;       // a console variable (Live mode sets it and reads it back)
    bool startup = false;    // only read at startup: Live mode verifies but doesn't set it
    str tweak;               // owning tweak id ("custom" for Advanced lines)
};
std::vector<Entry> build_entries(const Game& g, const Selection& s, const Caps& c, wstr* errors = nullptr);
bool parse_lines(const wstr& lines, const Game& g, const str& tweak, std::vector<Entry>& out, wstr* errors);

struct ApplyResult { bool ok = true; wstr summary, error; int count = 0, args = 0; std::vector<wstr> files; };   // args: start-up options (other engines)
ApplyResult apply_game(const Game& g, const Selection& s, const Caps& c);
ApplyResult restore_game(const Game& g);       // removes Surreal's blocks and Live mode
bool has_surreal_blocks(const Game& g);
wstr backups_dir(const Game& g);
std::vector<wstr> list_backups(const Game& g);
bool restore_backup(const Game& g, const wstr& stamp, wstr& err);
wstr config_file(const Game& g, const wstr& name);               // <config_dir>\<name>.ini
bool make_backup(const Game& g, wstr& err);                      // copies every file Surreal may change into Data\Backups\<id>\<stamp>; false: nothing may be changed
bool remember_game(const Game& g, wstr& err);                    // what uninstall needs to undo this game's changes; before the first change
bool settle_folder(const Game& g, wstr& err);                    // remember_game, after taking Surreal's lines out of the settings folder used before

// A text file as lines. What Surreal doesn't change (encoding, each line's own end, blank lines at the end, a missing last line end)
// is kept, so undoing gives the file back byte for byte.
struct TextFile {
    wstr path;
    std::vector<wstr> lines;                                     // without the \n; a \r before it stays
    int enc = ENC_UTF8;
    bool existed = false, crlf = true, final_nl = true;
    bool foreign = false;                                        // in a format Surreal can't write back; load gives an error too
    bool load(const wstr& p, wstr& err);                         // empty when the file isn't there; an error when it is and can't be read
    str bytes() const;
    void insert(size_t at, const std::vector<wstr>& texts);
    bool blank() const;
};
bool proof_test(const Game& g, bool on, wstr& err);              // 25% render scale for one start
bool proof_test_on(const Game& g);
bool engine_has_tweaks(const Game& g);            // any catalog entry for this engine is shown
int tab_count_for(const Game& g, int cat);       // visible catalog rows in a category

// My setup (Unreal games): the user's own lines (by hand or from other tools), saved in Data\Games, compared and switched.
struct MyLine { wstr file, section, key, value; };   // file: Engine | Game | Input | Scalability | DeviceProfiles
struct MySetup { bool have = false; unsigned long long when = 0; std::vector<wstr> files; std::vector<MyLine> lines; };
MySetup mysetup_load(const Game& g);
std::vector<MyLine> mysetup_lines_now(const Game& g);           // the user's lines in the game's files now (Surreal's left out)
bool mysetup_save(const Game& g, int& count, wstr& err);        // reads only; the previous copy is kept as .mysetup-previous
struct MyState { bool surreal = false, mine_off = false, matches = false; };
MyState mysetup_state(const Game& g, const MySetup& m);         // mine_off: "Game defaults" switched the saved lines off
bool mysetup_use(const Game& g, bool mine, wstr& err);          // mine: the saved copy back; else the saved lines switched off. Run after restore_game.
wstr couldnt_read(const wstr& path);                           // the message for a file that can't be read
bool mysetup_put_back_previous(const Game& g, wstr& err);       // swaps the saved copy with the previous one
enum CmpKind { CMP_DIFF, CMP_MINE, CMP_REC, CMP_SAME };
struct CmpRow { int kind = CMP_SAME; wstr file, section, key, mine, rec, def, title; str tweak; bool cvar = false; };
std::vector<CmpRow> mysetup_compare(const Game& g, const MySetup& m, const Selection& s, const Caps& c);   // s: Surreal's settings to compare with
wstr mysetup_custom_line(const CmpRow& r);                      // the row's own value as an Advanced line

// Verification
enum VStat { V_CONFIRMED, V_OVERRIDDEN, V_ABSENT, V_STARTUP_MISMATCH, V_NOT_CHECKED, V_SET_NO_READBACK };
struct VRow { wstr name, wanted, got; int stat = V_NOT_CHECKED; str tweak; wstr note; };
struct Report {
    bool have = false;
    wstr source;             // "Live mode", "game log", "UUU dump"
    unsigned long long when = 0;
    std::vector<VRow> rows;
    int confirmed = 0, overridden = 0, absent = 0, unchecked = 0;
    wstr engine;             // as the runtime saw it
    bool ini_intact = true;  // Surreal's block still in Engine.ini after the game ran
};
Report load_report(const Game& g, const std::vector<Entry>& wanted);
bool ini_block_intact(const Game& g);
wstr latest_game_log(const Game& g);
bool caps_from_log(const Game& g, Caps& c);

// ---------------------------------------------------------------- Live mode (UE4SS + Surreal's Lua mod)
struct LiveState {
    bool installed = false;      // our mod present
    bool ue4ss = false;          // a UE4SS install present in the game
    bool ours = false;           // Surreal installed UE4SS here (and may remove it), also when UE4SS.dll itself is gone
    wstr ue4ss_dir;              // the folder with UE4SS.dll (bin_dir\ue4ss\ or bin_dir)
    bool present() const { return installed || ours; }   // something of Surreal's to take out
};
LiveState live_state(const Game& g);
bool live_allowed(const Game& g);                // false: anti-cheat, or a game the helper crashes
wstr live_problem(const LiveState& s);           // from UE4SS.log: why it didn't start, empty if it did
// Downloads (or reuses) UE4SS, installs it with Surreal's mod. progress(text, fraction)
bool live_install(const Game& g, const Selection& s, const std::vector<Entry>& entries, const std::function<void(const wstr&, double)>& progress, wstr& err);
bool live_write_list(const Game& g, const Selection& s, const std::vector<Entry>& entries, wstr& err);
bool live_pause_scale(const Game& g, bool pause);   // for the proof test
bool live_remove(const Game& g, wstr& err);
wstr ue4ss_cache_dir();
void delete_ue4ss_cache();
wstr live_report_path(const Game& g);
bool read_live_caps(const Game& g, Caps& c);

// ---------------------------------------------------------------- upscalers and frame generation in the game folder
struct Upscaler { wstr what, file, version, path; };
std::vector<Upscaler> game_upscalers(const Game& g, bool rescan = false);   // cached per game
bool game_has_file(const Game& g, const wchar_t* file_name);               // from the same scan
bool nvidia_gpu();

// ---------------------------------------------------------------- Windows HDR (hdr.cpp)
struct HdrState { bool supported = false, on = false, colors = false; wstr screen; };   // colors: Windows manages color for apps
HdrState hdr_state();                            // the main screen
bool hdr_switch(const Game& g);                  // turn Windows HDR on for this game (Experimental, off by default)
bool set_hdr_switch(const Game& g, bool on);
bool hdr_turn(bool on);                          // now, by hand. This and the next three can wait for the screen for seconds: not on the window's thread
bool hdr_before_play(const Game& g);             // false: it's wanted but couldn't be turned on
wstr hdr_waiting_for();                          // the program Surreal turned HDR on for; empty: nothing to put back
bool hdr_put_back();                             // off again, if Surreal turned it on
bool colors_reset();                            // Windows' color management off and on again: it can stop working after HDR. Waits, like the ones above
bool colors_waiting();                          // that's still to be done for a screen after HDR
bool colors_finish();                           // does it. False: not everywhere, for example a screen isn't connected
void hdr_play_failed(const wstr& before);        // the game didn't start: back to what hdr_waiting_for said before Play
// Improvements outside the settings files (improve.cpp)
bool has_movies(const Game& g);                 // intro videos that only go away by renaming them
bool movies_off(const Game& g);                 // Surreal renamed them
bool set_movies(const Game& g, bool off, wstr& err);
Tri game_hdr(const Game& g);                     // the game's own HDR switch, from its settings file
bool renodx_installed(const Game& g);

// ---------------------------------------------------------------- stutter measurement (PresentMon, MIT, Intel; downloaded once)
#define SURREAL_OFF L"Surreal off"
struct Run {
    unsigned long long when = 0;   // file time
    wstr label;                    // the settings in effect (SURREAL_OFF, "Recommended", ...)
    double seconds = 0, avg_fps = 0, low1 = 0, low01 = 0, stutter_pct = 0, worst_ms = 0;
    int frames = 0, stutters = 0, freezes = 0;
};
extern const int MEASURE_SECONDS, MEASURE_LEAD;
wstr presentmon_exe();                                                     // cached copy, empty until downloaded
bool presentmon_ensure(const std::function<void(const wstr&, double)>& progress, wstr& err);
bool measure_capture(const Game& g, const wstr& csv, const std::function<void()>& started, wstr& err);   // elevated; blocks until done
bool analyze_frames(const wstr& csv, const wstr& exe_name, double skip_seconds, Run& r, wstr& err);
std::vector<Run> load_runs(const Game& g);                                 // oldest first
bool save_run(const Game& g, const Run& r);
void clear_runs(const Game& g);
void delete_presentmon();
wstr run_compare(const std::vector<Run>& runs, int* better = nullptr);     // latest run against the last one with other settings; better: 1, -1, 0 mixed

// ---------------------------------------------------------------- external tools
wstr scs_folder();                       // SCSKiller install with cli\scskiller.exe, empty if none
wstr scs_cli();
wstr scs_command(const Game& g, const wstr& cli);
bool scs_compile(const Game& g, wstr& err);
bool scs_cache_size(wstr& err);
// DLSSX: EeK's own app for DLSS files and the NVIDIA driver's DLSS settings. Surreal only runs the copy the user picked, and DLSSX keeps
// what it changes and undoes it itself.
extern const wchar_t* const DLSSX_MIN;   // the oldest version Surreal works with
struct DlssxGame { wstr id, preset, scale, dll, error; bool originals = false, blocked = false; };   // originals: it can put files back; blocked: anti-cheat, or files it doesn't manage
wstr dlssx_exe();
wstr dlssx_version(const wstr& exe);
bool dlssx_run(const wstr& exe, const Game& g, const wstr& command, std::vector<wstr>& lines, wstr& err);   // {game} becomes its folder. Waits for it.
DlssxGame dlssx_look(const wstr& exe, const Game& g);
wstr uuu_client();                       // UuuClient.exe chosen once, empty if none
void set_uuu_client(const wstr& p);
wstr uuu_command_line(const std::vector<Entry>& entries);   // commands chained with '|'
Report load_uuu_dump(const Game& g, const std::vector<Entry>& wanted);
wstr uuu_dump_path(const Game& g);
bool uuu_game_settings(const Game& g, wstr& out_file, int& count, wstr& err);   // game-made settings from the dump, written to a text file

// ---------------------------------------------------------------- engines other than Unreal (engines.cpp)
const wchar_t* engine_label(int e);              // sidebar group: "Unity", "Frostbite", "RE Engine", "Other games"
bool detect_other_engine(Game& g, const wstr& root);   // Unity, Frostbite or RE Engine in this folder
void other_engine_fill(Game& g);                 // config_dir and friends for a non-Unreal game
wstr launch_args_for(const Selection& s, const std::vector<Entry>& entries);
int refresh_rate();                              // main display, Hz (60 if unknown)
// what Apply writes for non-Unreal engines (boot.config, user.cfg, ishimurapatch.ini) with undo
ApplyResult apply_other(const Game& g, const Selection& s, const Caps& c);
ApplyResult restore_other(const Game& g);
bool other_has_changes(const Game& g);
wstr other_file_path(const Game& g, const wstr& file);   // Boot, UserCfg, Ishimura -> full path
std::vector<std::pair<wstr, wstr>> backup_files(const Game& g);   // name, path of every file Surreal may change
bool other_proof_test(const Game& g, bool on, wstr& err);
bool other_proof_on(const Game& g);
Report other_report(const Game& g, const std::vector<Entry>& wanted);
bool other_intact(const Game& g);                // the files still hold what Surreal wrote
// Unity log
struct UnityLog { bool have = false; unsigned long long when = 0; wstr version, api, jobs; };
UnityLog unity_log(const Game& g);
// Ishimura Patch (Dead Space; a separate mod by lukeman3000 that Surreal can't redistribute)
struct Ishimura { bool installed = false; wstr asi, ini, loader, log; unsigned long long log_time = 0; int hitches = 0; bool ran = false; };
Ishimura ishimura_state(const Game& g);
bool ishimura_game(const Game& g);
bool ishimura_switch_loader(const Game& g, wstr& err);   // winmm.dll <-> dinput8.dll
// RE Engine
bool reframework_installed(const Game& g);
wstr re_shader_cache(const Game& g);             // shader.cache2 / shader.cache in the game folder, empty if none
bool re_rebuild_shader_cache(const Game& g, wstr& err);   // moves it into Surreal's backups
bool scs_supports(const Game& g);                // SCSKiller handles this engine
bool ishimura_installed_cached(const Game& g);   // checked again after 2 s, for the catalog

// ---------------------------------------------------------------- updates (update.cpp): check (on click, and once a day at start) and install from the builds branch
struct UpdateInfo { wstr version, notes, zip, sha256; };
struct UpdateCheck { enum { FAILED, UP_TO_DATE, NEWER } ; int state = FAILED; UpdateInfo info; wstr message; };
int compare_versions(const wstr& a, const wstr& b);          // <0 older, 0 same, >0 newer
bool parse_latest_json(const str& text, UpdateInfo& out, wstr& err);
void update_forget_token();                                 // removes the access token older versions kept
UpdateCheck update_check(bool quick = false);                  // blocking: call on a worker thread. An answer is noted in Data\update.ini
bool update_check_due();                                      // no answer in the last 24 hours
wstr update_known();                                          // the newer version the last answer named, else empty
bool update_install(const UpdateInfo& info, wstr& err, const std::function<void(const wstr&, double)>& progress);   // blocking
void update_rollback();                                       // puts the old files back
bool update_start_new(wstr& err);                             // starts the new Surreal.exe /updated <pid> and waits until it's up; rolls back if not
DWORD update_started_by(int argc, wchar_t** argv);            // the old copy's pid after /updated, else 0
void update_signal_started(DWORD old_pid);                    // the new copy: "my window is up"
void update_wait_for(DWORD old_pid);                          // the new copy: wait for the old one to close
wstr update_finish();                                         // removes the old files (or undoes an interrupted swap); returns the installed version
void update_delete_files();                                   // what updates keep in Data, for uninstall
std::vector<wstr> update_leftovers();                         // .old files an update may leave, for uninstall
std::vector<wstr> surreal_docs();                              // the README and license files next to Surreal.exe that are its own
