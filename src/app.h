// Surreal: application state shared by the window code (app.cpp) and the screens (views.cpp).
#pragma once
#include "surreal.h"
#include "ui.h"

enum Tab { TAB_OVERVIEW, TAB_STUTTER, TAB_CLARITY, TAB_QUALITY, TAB_LIGHTING, TAB_INPUT, TAB_VERIFY, TAB_TOOLS, TAB_ADVANCED, TAB_MYSETUP, TAB_UPSCALER, TAB_HDR, TAB_IMPROVE };   // grouped in GROUPS (views.cpp); numbers kept for --tab
enum BtnKind { K_PRIMARY, K_SECONDARY, K_GHOST, K_DANGER };
enum GameStatus { GS_NONE, GS_APPLIED, GS_VERIFIED, GS_WARN };

struct Dialog {
    wstr title, body;
    std::vector<wstr> buttons;      // left to right
    int primary = -1, danger = -1;
    int ghost = -1;                 // drawn as a quiet button on the far left
    int link = -1;                  // drawn as a text link under the body
    bool cancelable = false;        // progress: shows Cancel
    std::function<void(int)> done;  // index of the button, -1 for Esc
    bool progress = false;
    double frac = -1;               // <0: indeterminate
    wstr detail;
};

static const float GRIP = 16;       // size of the bottom-right resize grip, in design units
#define KOFI_TEXT L"Support me on Ko-fi: ko-fi.com/eek9x"
#define GUIDE_URL L"https://github.com/EeK9X/Surreal/blob/main/docs/GUIDE.md#"
#define KOFI_URL L"https://ko-fi.com/eek9x"

enum { STRIP_TABS, STRIP_PAGES };   // the main tabs; the pages of the tab in use
struct TabDrag { int strip = -1, key = -1; bool on = false; };
struct TabMenu { int strip = -1, key = -1; float x = 0, y = 0; };
struct AppState {
    HWND hwnd = nullptr;
    float scale = 1;                // pixels per design unit: dpi * zoom
    float dpi = 1;                  // the monitor's Windows scale (1 = 100%)
    float zoom = 1;                 // size of the whole UI: the text size when Surreal opens, then follows the window's width
    int text_size = 100;            // Settings > Text size, in percent (70, 85, 100, 125, 150)
    bool shot = false;              // rendering to a PNG (no native controls)
    std::vector<Game> games;
    std::vector<int> status;        // GameStatus per game
    int sel = -1;
    Selection s;
    Caps caps;
    Report report;
    std::vector<Entry> entries;
    wstr entry_errors;
    // what the last Apply put in the game, to show what's changed
    std::map<str, int> applied_picks;
    bool applied_ever = false, applied_live = false, applied_lock = true, applied_dp = true, applied_console = false;
    wstr applied_custom;
    unsigned long long applied_when = 0;
    int tab = TAB_OVERVIEW;
    bool settings_open = false;
    bool credits_open = false;      // the Credits line in About
    bool scanning = false;
    wstr scan_text;
    float body_scroll = 0, body_max = 0, side_scroll = 0, side_max = 0;
    wstr search;
    std::unique_ptr<Dialog> dlg;
    bool presets_open = false;      // the preset cards, opened from the bar on the other tabs
    TabDrag drag;                   // a tab being moved
    std::vector<wstr> order[2];     // of each strip, by name: read once, saved on each change
    TabMenu tab_menu;               // right-click on a tab
    std::vector<std::pair<wstr, R>> spots;   // where tabs and presets are in a picture (tests press them)
    wstr toast; ULONGLONG toast_until = 0; int toast_kind = 0;
    wstr tip; float tip_x = 0, tip_y = 0;   // tooltip under the mouse this frame
    wstr tip_shown; ULONGLONG tip_since = 0; // the tooltip text being timed: shows after 500 ms, hides after 8 s
    bool show_tech = false;
    bool running = false;
    unsigned long long watch_since = 0;
    wstr theme_pref = L"dark";
    // native text boxes (hidden when not on screen)
    HWND ed_search = nullptr, ed_custom = nullptr, ed_args = nullptr;
    R r_slider;                     // the Text size track this frame: x0, x1 = x + w, y (tests click it)
    R r_settings_btn;               // the sidebar's Settings button this frame (tests click it)
    R r_kofi;                       // where About drew the Ko-fi link this frame (tests check it fits)
    bool update_checking = false;   // a check is running
    bool update_silent = false;     // it's the one at startup: nothing shows until it finds a newer version
    wstr update_known;              // the newer version, once a check found it
    bool check_at_startup = true;   // Settings > About
    R r_update, r_startup;          // the sidebar's update button and the Check at startup switch this frame (tests click them)
    wstr update_label;              // what the button says
    R r_search, r_custom, r_args;   // where the screens want them this frame (empty: hide)
    bool busy = false;              // a background job is running
    // stutter check
    std::vector<Run> runs;          // for the selected game, oldest first
    bool measuring = false;
    wstr measuring_id;              // game being measured
    ULONGLONG measure_t0 = 0, measure_ms = 0;
    std::vector<Upscaler> upscalers;
    HdrState hdr;                   // Windows HDR on the main screen
    bool hdr_busy = false;          // it's being switched
    bool hdr_play = false, renodx = false;   // for the selected game: the HDR switch; RenoDX is in its folder
    Tri game_hdr = T_UNKNOWN;       // the game's own HDR setting
    // other engines (refreshed with the rest in refresh_derived)
    Ishimura ish;
    UnityLog ulog;
    bool reframework = false;
    wstr shader_cache;              // RE Engine shader cache in the game folder
    bool shader_saved = false;      // Surreal holds the previous one
    // Read from disk in refresh_derived, never while drawing
    LiveState ls;                   // the in-game check in the game folder
    wstr live_err;                  // why its helper didn't start, from its log
    bool surreal_lines = false;     // Surreal's lines are in the game's files
    bool proof_on = false;          // the proof test is on
    std::vector<wstr> backups;      // newest first
    // Other tools: looked for when a game is picked and when the window gets the focus (find_tools)
    wstr scs, uuu;                  // SCSKiller's folder, UuuClient.exe; empty if not found
    wstr dlssx, dlssx_version;      // DLSSX.exe picked by the user
    bool dlssx_old = false;         // too old to work with
    bool dlssx_busy = false;        // it's running for Surreal
    bool dlssx_stale = false;       // ask again: it may have changed something meanwhile
    DlssxGame dlssx_now;            // what it said about the selected game
    bool uuu_dump = false;          // UUU left a dump next to the game
    bool live_left = false;         // the game has anti-cheat now, but the in-game check is still in it
    wstr proof_result;              // "yes" / "no" / "" from the last proof test (read once per refresh, not per frame)
    bool ish_switched = false;      // Surreal renamed Ishimura Patch's loader to dinput8.dll
    // My setup (Unreal games)
    MySetup my;                     // the saved copy
    MyState mys;                    // what's in the game's files now
    std::vector<CmpRow> cmp;        // compared with Surreal's settings (cmp_profile)
    int cmp_profile = P_RECOMMENDED;
    Selection my_target;            // Surreal's settings that "Add to Surreal" changes: the kept-aside ones while Game's own or My setup is in use
    bool my_stash = false;          // my_target is the kept-aside copy
    int my_now = 0;                 // the user's own lines in the files now (before saving)
    wstr my_now_files;              // "Engine.ini, Scalability.ini"
    int cmp_filter = -1;            // CmpKind shown, 4 all, -1 not chosen yet
    wstr my_prev;                   // when the previous copy was saved (file time text), empty if none
};
extern AppState A;
enum { TM_TICK = 1, TM_FRAMES, TM_TOAST, TM_TIP, TM_TIP_END, TM_SAVE, TM_ANIM, TM_UPDATE };   // the window's timers

Game* G();
void select_game(int i);
void refresh_derived();            // entries, report, pending
int pending_count();
bool tweak_changed(const Tweak& t);
void set_pick(const Tweak& t, int choice);
void set_profile(int p);
std::vector<wstr> tab_order(const wchar_t* key, const std::vector<wstr>& all);   // the saved order; tabs it doesn't know go after their usual neighbor
void save_tab_order(const wchar_t* key, const std::vector<wstr>& order);         // empty: back to the usual one
bool save_sel();                   // the selected game's choices, then refresh_derived. False: they couldn't be read before, so the change wasn't kept
void discard_changes();
void do_apply(bool play_after);
void do_play();
void show_toast(const wstr& text, int kind = 0);
void invalidate();
void show_dialog(const wstr& title, const wstr& body, std::vector<wstr> buttons, int primary, std::function<void(int)> done, int danger = -1);
void start_scan();
void add_game_dialog();
void find_config_by_launching();
void choose_config_folder();
void open_settings_backup_choice(bool first_run);
void uninstall_flow();
void check_updates_flow();
void set_check_at_startup(bool on);
void apply_theme_pref();
#define TEXT_STOP_COUNT 5
extern const int TEXT_STOPS[TEXT_STOP_COUNT];   // Settings > Text size: the 5 stops, 100% in the middle
int clamp_text_size(int percent);   // a stop; 175% and 200% (older versions) become 150%, anything else 100%
void set_text_size(int percent);  // saves it and shows it at once
void reset_window();              // not maximized, at the text size's default size
void proof_start();
void proof_end(int result);    // 0: cancel, 1: looked blurry, 2: looked normal
void toggle_live(bool on);
bool put_back_backup(const wstr& stamp, wstr& err);   // the selected game
void restore_game_flow();
void copy_uuu_commands();
void pick_uuu_client();
void pick_scskiller();
void pick_dlssx();
void dlssx_look_if_needed();
void dlssx_set(const wchar_t* option, const wstr& value);   // the game's NVIDIA driver settings
void dlssx_files_flow(bool update);     // the game's DLSS files: update them, or put the originals back
void update_status(int i);
void measure_flow();
void measure_stop();
void clear_runs_flow();
void game_settings_flow();
void rescan_upscalers();
void toggle_hdr_switch();
void turn_hdr(bool on);           // Windows HDR now
void reset_colors();              // Windows' color management off and on again
void open_guide(const wstr& section);   // a heading of docs/GUIDE.md, in the browser
void open_licenses();
void cfg_steps_dialog();          // Control Flow Guard steps (Windows Security; Surreal changes nothing)
void ishimura_switch_flow();
void rebuild_cache_flow();
wstr play_args(const Game& g);     // start-up options from the applied settings
void restore_cache_flow();
bool tab_shown(int tab);          // the tab applies to the selected game's engine
void mysetup_save_flow();
void mysetup_switch_flow(int target);   // 0 Game's own, 1 My setup, 2 Surreal's settings
void mysetup_add(const std::vector<CmpRow>& rows);   // the rows' own values into Surreal's Advanced lines
void mysetup_remove(const CmpRow& r);
bool mysetup_added(const CmpRow& r);
void mysetup_previous_flow();

void draw_app();
