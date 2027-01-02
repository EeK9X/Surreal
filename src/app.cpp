// Surreal: the window, application flows, first run, settings backup, uninstall and the test/command-line modes.
#include "tdialog.h"
#include "app.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <shlobj.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>
#include <thread>
#include <atomic>
#include <algorithm>
#include <cstdio>

AppState A;
static const wchar_t* CLASS = L"SurrealMain";
static ID2D1HwndRenderTarget* g_rt = nullptr;
static HFONT g_font_ui = nullptr, g_font_mono = nullptr;
static HBRUSH g_br_surf2 = nullptr;
static bool g_setting_text = false;
static wstr g_launched_id;
static bool g_launched_running = false;
static unsigned long long g_watch_started = 0;
static wstr g_typed;   // the game whose text typed in Advanced isn't saved yet
#define WM_APP_RUN (WM_APP + 1)
#define WM_APP_DEFER (WM_APP + 2)
#define IDC_SEARCH 101
#define IDC_CUSTOM 102
#define IDC_ARGS 103

void invalidate() { if (A.hwnd) InvalidateRect(A.hwnd, nullptr, FALSE); }
// Runs f on the window's thread (from worker threads).
static void post_ui(std::function<void()> f) {
    if (!A.hwnd) { f(); return; }
    PostMessageW(A.hwnd, WM_APP_RUN, 0, (LPARAM)new std::function<void()>(std::move(f)));
}

// ---------------------------------------------------------------- state
Game* G() { return A.sel >= 0 && A.sel < (int)A.games.size() ? &A.games[A.sel] : nullptr; }
static int applied_pick(const Tweak& t) { auto it = A.applied_picks.find(t.id); return it == A.applied_picks.end() ? 0 : it->second; }
bool needs_rt_lighting(const Tweak& t) { return (t.needs & N_HWRT_LUMEN) != 0; }   // does nothing without Ray-traced lighting, listed right above it
// Settings that do nothing in this game, or with the choices made now, aren't drawn or counted.
bool row_shown(const Tweak& t) {
    Game* g = G();
    if (!g) return false;
    Availability a = tweak_available(t, *g, A.caps);
    return a.shown && !a.never && (!needs_rt_lighting(t) || hw_lumen_active(A.s, *g, A.caps));
}
bool tweak_changed(const Tweak& t) {
    Game* g = G();
    if (!g || !row_shown(t)) return false;
    return effective_choice(t, A.s, *g, A.caps) != applied_pick(t);
}
int pending_count() {
    Game* g = G();
    if (!g) return 0;
    int n = 0;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (tweak_changed(TWEAKS[i])) ++n;
    if (trim(A.s.custom) != trim(A.applied_custom)) ++n;
    if (live_allowed(*g) ? A.s.live != A.applied_live : A.live_left) ++n;
    if (A.applied_ever && A.s.lock_file != A.applied_lock) ++n;
    if (A.applied_ever && A.s.device_profile != A.applied_dp) ++n;
    if (A.applied_ever && A.s.live && A.s.console != A.applied_console) ++n;
    return n;
}
static void load_applied(const Game& g) {
    wstr f = game_file(g, L".ini");
    A.applied_picks.clear();
    for (auto& k : ini_keys(f, L"AppliedPicks")) A.applied_picks[narrow(k)] = _wtoi(ini_read(f, L"AppliedPicks", k).c_str());
    if (has_movies(g)) A.applied_picks["intros"] = movies_off(g);   // the files say it better: a rename can fail
    A.applied_ever = !ini_read(f, L"Applied", L"Signature").empty();
    A.applied_live = ini_read(f, L"Applied", L"Live") == L"1";
    A.applied_lock = ini_read(f, L"Applied", L"Lock", L"1") == L"1";
    A.applied_dp = ini_read(f, L"Applied", L"DeviceProfile", L"1") == L"1";
    A.applied_console = ini_read(f, L"Applied", L"Console") == L"1";
    A.applied_when = wcstoull(ini_read(f, L"Applied", L"When", L"0").c_str(), nullptr, 10);
    str raw; A.applied_custom.clear();
    if (read_file(game_file(g, L".applied-custom.txt"), raw)) { int e; A.applied_custom = decode_text(raw, &e); }
    else if (is_file(game_file(g, L".applied-custom.txt"))) A.s.unread = true;
}
static void save_applied(const Game& g) {
    wstr f = game_file(g, L".ini");
    std::vector<std::pair<wstr, wstr>> picks;
    for (int i = 0; i < TWEAK_COUNT; ++i)
        if (tweak_available(TWEAKS[i], g, A.caps).shown) picks.push_back({ widen(TWEAKS[i].id), fmt(L"%d", effective_choice(TWEAKS[i], A.s, g, A.caps)) });
    ini_write_section(f, L"AppliedPicks", picks);
    auto put = [&](const wchar_t* k, bool b) { wstr v = b ? L"1" : L"0"; ini_write(f, L"Applied", k, &v); };
    put(L"Live", A.s.live); put(L"Lock", A.s.lock_file); put(L"DeviceProfile", A.s.device_profile); put(L"Console", A.s.console);
    if (A.s.custom.empty()) delete_file(game_file(g, L".applied-custom.txt")); else write_file(game_file(g, L".applied-custom.txt"), encode_text(A.s.custom, ENC_UTF8BOM));
    load_applied(g);
    settings_changed();
}
void update_status(int i) {
    if (i < 0 || i >= (int)A.games.size()) return;
    A.status[i] = _wtoi(ini_read(game_file(A.games[i], L".ini"), L"Status", L"Value", L"0").c_str());
}
static void sync_edits() {
    g_setting_text = true;
    if (A.ed_custom) SetWindowTextW(A.ed_custom, replace_all(replace_all(A.s.custom, L"\r\n", L"\n"), L"\n", L"\r\n").c_str());
    if (A.ed_args) SetWindowTextW(A.ed_args, A.s.launch_args.c_str());
    g_setting_text = false;
}
static Selection unstash_surreal(const Game& g);
void refresh_derived() {
    Game* g = G();
    if (!g) return;
    if (!live_allowed(*g)) A.s.live = false;
    A.ls = live_state(*g);
    A.live_err = live_problem(A.ls);
    A.live_left = !live_allowed(*g) && A.ls.present();
    A.surreal_lines = has_surreal_blocks(*g);
    A.proof_on = proof_test_on(*g);
    A.backups = list_backups(*g);
    A.entry_errors.clear();
    A.entries = build_entries(*g, A.s, A.caps, &A.entry_errors);
    A.report = load_report(*g, A.entries);
    A.runs = load_runs(*g);
    A.upscalers = game_upscalers(*g);
    A.hdr = hdr_state(); A.hdr_play = hdr_switch(*g); A.renodx = renodx_installed(*g); A.game_hdr = game_hdr(*g);
    A.ish = ishimura_state(*g);
    A.ulog = unity_log(*g);
    A.reframework = g->engine == E_RE && reframework_installed(*g);
    A.shader_cache = g->engine == E_RE ? re_shader_cache(*g) : wstr();
    A.shader_saved = g->engine == E_RE && is_file(backups_dir(*g) + L"ShaderCache\\where.txt");
    A.proof_result = ini_read(game_file(*g, L".ini"), L"Proof", L"Result");
    A.ish_switched = ini_read(game_file(*g, L".ini"), L"Ishimura", L"Switched") == L"1";
    // My setup
    A.my = MySetup(); A.mys = MyState(); A.cmp.clear(); A.my_now = 0; A.my_now_files.clear(); A.my_prev.clear();
    if (g->unreal()) {
        A.my = mysetup_load(*g);
        A.mys = mysetup_state(*g, A.my);
        if (A.my.have) {
            A.my_stash = A.s.profile == P_GAME && A.s.custom.empty();
            A.my_target = A.my_stash ? unstash_surreal(*g) : A.s;
            Selection cs = A.my_target; cs.custom.clear();
            if (cs.profile == P_GAME) { cs.profile = P_RECOMMENDED; cs.pick.clear(); }
            A.cmp_profile = detect_profile(cs, *g, A.caps);
            A.cmp = mysetup_compare(*g, A.my, cs, A.caps);
            unsigned long long pw = wcstoull(ini_read(game_file(*g, L".ini"), L"MySetup", L"PreviousWhen", L"0").c_str(), nullptr, 10);
            if (pw) A.my_prev = time_text(pw);
        } else {
            auto now = mysetup_lines_now(*g);
            A.my_now = (int)now.size();
            for (auto& l : now) { wstr f = l.file + L".ini"; if (A.my_now_files.find(f) == wstr::npos) A.my_now_files += (A.my_now_files.empty() ? L"" : L", ") + f; }
        }
    }
    if (!tab_shown(A.tab)) A.tab = TAB_OVERVIEW;
    int st = GS_NONE;
    if (A.applied_ever) st = A.report.have ? (A.report.overridden || !A.report.ini_intact ? GS_WARN : GS_VERIFIED) : GS_APPLIED;
    if (A.applied_ever && !A.report.ini_intact) st = GS_WARN;
    wstr v = fmt(L"%d", st);
    if (st != GS_NONE || is_file(game_file(*g, L".ini"))) ini_write(game_file(*g, L".ini"), L"Status", L"Value", &v);
    update_status(A.sel);
    invalidate();
}
static void find_tools() {
    struct Found { wstr scs, uuu; bool dump; wstr dlssx, dlssx_version; };
    auto look = [g = G() ? *G() : Game()] { bool any = !g.id.empty(); return Found{ scs_folder(), any && g.unreal() ? uuu_client() : wstr(), any && !uuu_dump_path(g).empty(), dlssx_exe(), dlssx_version(dlssx_exe()) }; };
    auto show = [](const Found& f) { A.scs = f.scs; A.uuu = f.uuu; A.uuu_dump = f.dump; A.dlssx = f.dlssx; A.dlssx_version = f.dlssx_version; A.dlssx_old = compare_versions(f.dlssx_version, DLSSX_MIN) < 0; invalidate(); };
    if (!A.hwnd) { show(look()); return; }
    static int latest = 0;   // only the newest look counts
    std::thread([look, show, mine = ++latest] { Found f = look(); post_ui([show, f, mine] { if (mine == latest) show(f); }); }).detach();
}
// Which upscaler settings the game's program has. The first look at a program reads all of it, so the window does that on another thread.
static void find_upscalers(const Game& g) {
    if (!g.unreal() || program_known(g)) return;
    if (!A.hwnd) { program_read(g); return; }
    static bool reading = false;   // one at a time: tick asks again for the next one
    if (reading) return;
    reading = true;
    std::thread([g] {
        bool first = !program_tried(g);
        program_read(g);
        post_ui([g, first] { reading = false; if (G() && G()->id == g.id && (first || program_known(g))) refresh_derived(); });
    }).detach();
}
static void learn_caps(Game& g) {
    Caps c = load_caps(g);
    bool live = read_live_caps(g, c);
    bool log = !live && caps_from_log(g, c);
    if (live || log) save_caps(g, c);
    A.caps = load_caps(g);
}
static const wchar_t* UNREAD = L"Surreal couldn't read this game's saved choices, so it changed nothing. Try again.";
static const wchar_t* UNSAVED = L"Surreal couldn't save this game's choices. Its file is in use or read-only.";
// False when the saved choices couldn't be read when the game was selected: nothing may be saved or applied over them. Tries again, and keeps what was typed since.
static bool choices_ready() {
    if (!A.s.unread) return true;
    Game& g = *G();
    Selection was = A.s;
    load_selection(g, A.s);
    load_applied(g);
    if (A.s.unread) { A.s = was; show_toast(UNREAD, 2); return false; }
    A.s.custom = add_lines(A.s.custom, was.custom);
    if (!was.launch_args.empty()) A.s.launch_args = was.launch_args;
    learn_caps(g);
    save_selection(g, A.s);
    sync_edits();
    show_toast(L"Your saved choices could only be read now. Make your last change again.", 2);
    return false;
}
bool save_sel() {
    if (!G()) return false;
    bool ok = choices_ready();
    if (ok && !save_selection(*G(), A.s)) { ok = false; show_toast(UNSAVED, 2); }
    refresh_derived();
    return ok;
}
// Typing in Advanced is saved after a short pause, and at once when the box loses the focus, another game is selected or the window closes.
static void save_typed() {
    if (g_typed.empty()) return;
    wstr id; id.swap(g_typed);
    KillTimer(A.hwnd, TM_SAVE);
    if (G() && G()->id == id && !save_sel()) g_typed = id;   // tried again when the box loses the focus or the window closes
}
void select_game(int i) {
    save_typed(); g_typed.clear();
    if (i < 0 || i >= (int)A.games.size()) { A.sel = -1; invalidate(); return; }
    A.sel = i;
    Game& g = A.games[i];
    load_selection(g, A.s);
    learn_caps(g);
    load_applied(g);
    // Presets set these before 1.11.0: what's in the game stays until it's changed here.
    if (A.applied_ever && !A.s.unread && A.s.profile != P_GAME)
        for (int i = 0; i < TWEAK_COUNT; ++i)
            if ((TWEAKS[i].flags & F_OWN) && !A.s.pick.count(TWEAKS[i].id) && applied_pick(TWEAKS[i])) A.s.pick[TWEAKS[i].id] = applied_pick(TWEAKS[i]);
    A.running = game_running(g);
    A.body_scroll = 0;
    ini_write(app_ini(), L"App", L"LastGame", &g.id);
    sync_edits();
    find_upscalers(g);
    refresh_derived();
    find_tools();
    if (A.live_left) show_toast(g.anticheat.empty() ? L"The in-game check crashes " + g.name + L". Press Apply to take it out." : g.name + L" has anti-cheat now. Press Apply before you play, so Surreal takes its in-game check out.", 2);
}
void set_pick(const Tweak& t, int choice) {
    Game* g = G(); if (!g) return;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (!(TWEAKS[i].flags & (F_KEEP | F_OWN))) A.s.pick[TWEAKS[i].id] = effective_choice(TWEAKS[i], A.s, *g, A.caps);   // the others can be unusable for now
    A.s.pick[t.id] = choice;
    A.s.profile = detect_profile(A.s, *g, A.caps);
    save_sel();
}
void set_profile(int p) {
    Game* g = G(); if (!g) return;
    auto go = [p] {
        A.s.profile = p;
        // Off takes the in-game check out too; the next preset brings it back.
        if (p == P_GAME) {
            A.s.pick.clear(); A.s.custom.clear(); sync_edits();
            if (A.s.live) A.s.live = false, A.s.live_after_off = true;
        } else {
            keep_own_picks(A.s);
            if (A.s.live_after_off) A.s.live = live_allowed(*G()), A.s.live_after_off = false;
        }
        save_sel();
    };
    if (p != P_GAME || trim(A.s.custom).empty()) { go(); return; }
    show_dialog(L"Clear your Advanced lines too?", L"Off writes nothing to the game, so those lines are cleared as well.", { L"Cancel", L"Turn off" }, 1,
                [go](int b) { if (b == 1 && G()) go(); });
}
void discard_changes() {
    Game* g = G(); if (!g) return;
    A.s.pick.clear();
    for (int i = 0; i < TWEAK_COUNT; ++i) A.s.pick[TWEAKS[i].id] = applied_pick(TWEAKS[i]);
    A.s.live = A.applied_live; A.s.live_after_off = false;
    if (A.applied_ever) { A.s.lock_file = A.applied_lock; A.s.device_profile = A.applied_dp; A.s.console = A.applied_console; }
    A.s.custom = A.applied_custom;
    A.s.profile = detect_profile(A.s, *g, A.caps);
    if (A.s.profile != P_CUSTOM) keep_own_picks(A.s);
    sync_edits();
    if (save_sel()) show_toast(L"Back to what's in the game now.");
}
void show_toast(const wstr& text, int kind) { A.toast = text; A.toast_kind = kind; A.toast_until = GetTickCount64() + (kind ? 6000 : 4000); if (A.hwnd) SetTimer(A.hwnd, TM_TOAST, kind ? 6100 : 4100, nullptr); invalidate(); }
void show_dialog(const wstr& title, const wstr& body, std::vector<wstr> buttons, int primary, std::function<void(int)> done, int danger) {
    A.dlg.reset(new Dialog());
    A.dlg->title = title; A.dlg->body = body; A.dlg->buttons = std::move(buttons); A.dlg->primary = primary; A.dlg->danger = danger; A.dlg->done = std::move(done);
    invalidate();
}
static void show_progress(const wstr& title, const wstr& body) {
    A.dlg.reset(new Dialog());
    A.dlg->title = title; A.dlg->body = body; A.dlg->progress = true; A.dlg->frac = -1; A.dlg->cancelable = true;
    A.busy = true;
    if (A.hwnd) SetTimer(A.hwnd, TM_FRAMES, 33, nullptr);
    invalidate();
}
static void end_progress() { A.dlg.reset(); A.busy = false; invalidate(); }

// ---------------------------------------------------------------- apply, play
// live_added: the in-game check went in just before, for this Apply. When that fails, it comes out again.
static ApplyResult apply_now(const Game& g, bool live_added) {
    ApplyResult r;
    if (A.s.unread) { r.ok = false; r.error = UNREAD; } else r = apply_game(g, A.s, A.caps);
    if (r.ok) save_applied(g);
    else if (wstr e; live_added && !live_remove(g, e)) r.error += L"\n\n" + e;
    return r;
}
static void finish_apply(bool play_after, bool live_added = false) {
    Game* g = G(); if (!g) return;
    ApplyResult r = apply_now(*g, live_added);
    refresh_derived();   // also after an error: a backup was made and some files may have changed
    if (!r.ok) { show_dialog(L"Couldn't apply", r.error, { L"OK" }, 0, nullptr); return; }
    wstr msg = r.count ? fmt(L"Applied %d settings. They take effect next time the game starts.", r.count) : r.summary + L".";
    if (r.args) msg = (r.count ? fmt(L"Applied %d settings and %d start-up options.", r.count, r.args) : fmt(L"Set %d start-up options.", r.args))
                      + L" Start-up options work when you start the game with Play here.";
    if (!r.error.empty()) show_dialog(L"Applied, with a note", r.error, { L"OK" }, 0, nullptr);
    else show_toast(msg);
    if (!play_after) return;
    if (A.dlg) A.dlg->done = [](int) { do_play(); };   // a note to read first
    else do_play();
}
void do_apply(bool play_after) {
    Game* g = G(); if (!g || A.busy) return;
    if (game_running(*g)) { A.running = true; show_toast(L"Close the game first. Settings take effect at the next start.", 2); return; }
    if (!choices_ready()) { refresh_derived(); return; }
    auto go = [play_after]() {
        Game* g = G();
        LiveState ls = live_state(*g);
        if (g->unreal() && A.s.live && live_allowed(*g) && !ls.installed) {
            g_http_cancel = false;
            show_progress(L"Turning on in-game check", L"Surreal downloads a free helper (UE4SS) into the game folder once.");
            Game copy = *g; Selection s = A.s; std::vector<Entry> es = A.entries;
            std::thread([copy, s, es, play_after] {
                wstr err;
                bool ok = live_install(copy, s, es, [](const wstr& t, double f) { post_ui([t, f] { if (A.dlg && A.dlg->progress) { A.dlg->detail = t; A.dlg->frac = f; } invalidate(); }); }, err);
                post_ui([ok, err, play_after] {
                    end_progress();
                    if (!ok) {
                        A.s.live = false; save_sel();
                        if (g_http_cancel) show_toast(L"In-game check stays off. Your other settings are applied.", 2);
                        else show_dialog(L"The in-game check couldn't be set up", err + L"\n\nYour other settings are applied as usual.", { L"OK" }, 0, nullptr);
                    }
                    finish_apply(play_after, ok);
                });
            }).detach();
            return;
        }
        finish_apply(play_after);
    };
    // A fix that only works inside the running game, or an upscaler that the game's menu would win over, with the in-game check off: offer it once per game.
    if (g->unreal() && !A.s.live && live_allowed(*g) && ini_read(game_file(*g, L".ini"), L"Selection", L"LiveAsked") != L"1") {
        const Tweak* need = nullptr;
        for (int i = 0; i < TWEAK_COUNT && !need; ++i) if ((TWEAKS[i].flags & (F_LIVE | F_KEEP)) && effective_choice(TWEAKS[i], A.s, *g, A.caps) > 0) need = &TWEAKS[i];
        if (need) {
            show_dialog(L"Turn on the in-game check too?",
                wstr(need->title) + (need->flags & F_KEEP ? L" can be overruled by the game's own menu." : L" only works inside the running game.") + L" The in-game check holds it there. It downloads a free helper (UE4SS) once.",
                { L"Apply without it", L"Turn on and apply" }, 1, [play_after](int b) {
                    if (b < 0 || !G()) return;   // Esc: nothing applied, ask again next time
                    wstr one = L"1";
                    ini_write(game_file(*G(), L".ini"), L"Selection", L"LiveAsked", &one);
                    if (b == 1) { A.s.live = true; save_sel(); }
                    do_apply(play_after);
                });
            return;
        }
    }
    if (!g->config_confirmed) {
        show_dialog(L"Surreal hasn't seen this game's settings yet",
            L"Surreal can write to the usual place (" + g->config_dir + L"), but starting the game once first is safer.",
            { L"Cancel", L"Apply anyway", L"Start and find it" }, 2, [go](int b) { if (b == 1) go(); else if (b == 2) find_config_by_launching(); });
        return;
    }
    go();
}
// Start-up options from what was last applied (picks not applied yet don't count, the same as the files).
wstr play_args(const Game& g) {
    Selection s = A.s;
    s.profile = P_CUSTOM;
    s.pick.clear();
    for (int i = 0; i < TWEAK_COUNT; ++i) s.pick[TWEAKS[i].id] = applied_pick(TWEAKS[i]);
    s.custom = A.applied_custom;
    return launch_args_for(s, build_entries(g, s, A.caps));
}
static unsigned long long g_launched_ft = 0;   // when Surreal last started a game (FILETIME), and which one
static wstr g_launched_ft_id;
static bool start_game(const Game& g) {
    wstr e;
    if (A.live_left) {   // never start a game with anti-cheat, or one it crashes, with Surreal's mod still in it
        if (!live_remove(g, e)) { show_dialog(L"The in-game check is still in the game", e + L"\n\n" + (g.anticheat.empty() ? L"It crashes " + g.name : g.name + L" has anti-cheat now") + L", so Surreal won't start it like this.", { L"OK" }, 0, nullptr); return false; }
        refresh_derived();
    }
    if (movies_off(g) && !set_movies(g, true, e)) log_line(e);   // an update can bring them back
    if (!env(L"SURREAL_TEST_SLOW_START").empty()) {   // tests: Windows can take seconds to start a game, and runs Surreal's timer meanwhile
        MSG m; ULONGLONG t0 = GetTickCount64();
        while (GetTickCount64() - t0 < 3000) { while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(10); }
    }
    e = launch_game(g, play_args(g));
    if (!e.empty()) show_toast(e, 2);
    return e.empty();
}
// Turns Windows HDR back off once the game it was turned on for has closed. Games can restart themselves while starting, so a short gap
// doesn't count, and a store can update the game first. Without a Play in this session it's left over from the last one: then it goes off
// as soon as the game isn't running.
static ULONGLONG g_hdr_play = 0, g_hdr_seen = 0;
static bool hdr_game_starting() { return g_hdr_play && !g_hdr_seen && GetTickCount64() - g_hdr_play < 30 * 60000; }
static bool g_starting = false;   // the game is being started: Windows can run Surreal's timer meanwhile, which would take HDR for a leftover
static bool g_close_after_hdr = false;   // the window was closed meanwhile
// Changes Windows HDR away from the window's thread: a screen can take seconds to switch.
static void hdr_job(const std::function<bool()>& work, const std::function<void(bool)>& done) {
    if (A.hdr_busy) return;
    A.hdr_busy = true;
    std::thread([work, done] {
        bool ok = work();
        post_ui([ok, done] { A.hdr_busy = false; A.hdr = hdr_state(); done(ok); invalidate(); if (g_close_after_hdr) PostMessageW(A.hwnd, WM_CLOSE, 0, 0); });
    }).detach();
}
static void watch_hdr() {
    if (A.hdr_busy || g_starting) return;
    static ULONGLONG retry = 0;
    static bool told = false;
    wstr exe = hdr_waiting_for();
    ULONGLONG now = GetTickCount64();
    if (exe.empty()) {
        told = false;
        if (colors_waiting() && now >= retry) { retry = now + 30000; hdr_job([] { return colors_finish(); }, [](bool) {}); }
        return;
    }
    if (find_process(exe)) { g_hdr_seen = now; return; }
    if (hdr_game_starting() || (g_hdr_seen && now - g_hdr_seen < 10000) || now < retry) return;
    hdr_job([] { return hdr_put_back(); }, [](bool ok) {
        if (ok) { g_hdr_play = g_hdr_seen = 0; show_toast(L"Windows HDR is off again."); return; }
        retry = GetTickCount64() + 30000;   // for example, the screen is unplugged
        if (!told) { told = true; show_toast(L"Windows HDR is still on. Surreal keeps trying to turn it off.", 2); }
    });
}
void turn_hdr(bool on) {
    hdr_job([on] { return hdr_turn(on); }, [on](bool ok) {
        if (ok) show_toast(on ? L"Windows HDR is on." : L"Windows HDR is off.");
        else show_toast(L"Windows didn't switch HDR. Try it in Windows' display settings.", 2);
    });
}
void reset_colors() {
    hdr_job([] { return colors_reset(); }, [](bool ok) {
        if (ok) show_toast(L"Windows' color management was switched off and on again.");
        else show_toast(L"Windows didn't switch it. Try it in Windows' display settings, under Color profile.", 2);
    });
}
void toggle_hdr_switch() {
    Game* g = G(); if (!g) return;
    if (!set_hdr_switch(*g, !A.hdr_play)) show_toast(UNSAVED, 2);
    refresh_derived();
}
static void play_now(const wstr& before) {   // before: what hdr_waiting_for said before HDR was changed for this start
    Game* g = G(); if (!g) return;
    g_starting = true;
    bool started = start_game(*g);
    g_starting = false;
    if (!started) { hdr_job([before] { hdr_play_failed(before); return true; }, [](bool) {}); return; }
    if (ieq(hdr_waiting_for(), file_part(g->exe))) { g_hdr_play = GetTickCount64(); g_hdr_seen = 0; }
    g_launched_id = g->id; g_launched_running = false; g_watch_started = GetTickCount64(); g_launched_ft = now_ft(); g_launched_ft_id = g->id;
    show_toast(L"Starting " + g->name + L". Surreal checks the result when it closes.");
}
void do_play() {
    Game* g = G(); if (!g || A.busy || A.hdr_busy || g_starting) return;
    wstr before = hdr_waiting_for();
    bool want = hdr_switch(*g);
    if ((!want && before.empty()) || (want && hdr_state().on)) { hdr_before_play(*g); play_now(before); return; }
    // The game must not start before the screen has switched.
    show_progress(want ? L"Turning on Windows HDR" : L"Turning off Windows HDR", L"The screen can go black for a moment. Then the game starts.");
    A.dlg->cancelable = false;
    hdr_job([g = *g, want] { bool ok = hdr_before_play(g); if (ok && want) Sleep(1000); return ok; }, [before](bool ok) {
        end_progress();
        if (ok) { play_now(before); return; }
        show_dialog(L"Windows HDR couldn't be turned on", L"Turn it on in Windows' display settings, then press Play again, or play without it.",
                    { L"Cancel", L"Open display settings", L"Play without HDR" }, 2, [before](int b) {
                        if (b == 1) open_shell(L"ms-settings:display");
                        else if (b == 2) play_now(before);
                    });
    });
}

// ---------------------------------------------------------------- watching the game
static void use_config_folder(Game& g, const wstr& dir) {   // found by starting the game, or picked by hand
    ini_write(app_ini(), L"ConfigFolders", g.id, &dir);
    settings_changed();
    resolve_config(g);
    select_game(A.sel);
}
static int game_index(const wstr& id) { for (int i = 0; i < (int)A.games.size(); ++i) if (A.games[i].id == id) return i; return -1; }
static void on_game_closed(int i) {
    if (i != A.sel) { update_status(i); return; }
    Game& g = A.games[i];
    learn_caps(g);
    refresh_derived();
    if (proof_test_on(g) && !g.unreal()) {
        show_dialog(L"Did a frame-rate counter appear?", L"The proof test should have shown one in a corner of the screen.", { L"Ask me later", L"No counter", L"Yes, I saw it" }, 2,
                    [](int b) { if (b == 1) proof_end(2); else if (b == 2) proof_end(1); });
        return;
    }
    // Ishimura Patch writes its log each start (unless its logging is off): no new log after Surreal's Play means it didn't load.
    bool ish_logs = !A.ish.ini.empty() ? ini_read(A.ish.ini, L"Advanced", L"Logging", L"1") != L"0" : true;
    bool ish_missing = g_launched_ft && g_launched_ft_id == g.id && (A.ish.log.empty() || A.ish.log_time + 50000000ULL < g_launched_ft);
    if (g_launched_ft_id == g.id) g_launched_ft = 0;
    if (ishimura_game(g) && A.ish.installed && ish_logs && ish_missing) {
        show_toast(L"Ishimura Patch didn't load. EA app copies need the EA app version: see Tools.", 2);
        return;
    }
    if (proof_test_on(g)) {
        show_dialog(L"How did the game look?", L"With the proof test on, the game should have looked very blurry (25% resolution).", { L"Ask me later", L"It looked normal", L"It looked blurry" }, 2,
                    [](int b) { if (b == 1) proof_end(2); else if (b == 2) proof_end(1); });
        return;
    }
    const Report& r = A.report;
    if (r.have) {
        int total = r.confirmed + r.overridden + r.absent;
        if (r.overridden) show_toast(fmt(L"Checked: %d of %d confirmed, %d overridden by the game. See Verify.", r.confirmed, total, r.overridden), 2);
        else show_toast(fmt(L"Checked: %d of %d settings confirmed in the game.", r.confirmed, total));
    } else if (A.applied_ever && !r.ini_intact) show_toast(g.unreal() ? L"The game removed Surreal's lines from Engine.ini. See Overview." : L"A game update replaced Surreal's settings file. Apply again.", 3);
}
// "Start and find it": waits for the game it was started for, whichever game is selected by now.
static wstr g_watch_id;
static void config_found(const wstr& d) {
    int i = A.watch_since ? game_index(g_watch_id) : -1;
    if (i < 0 || d.empty()) return;
    A.watch_since = 0;
    use_config_folder(A.games[i], d);
    show_toast(L"Found " + A.games[i].name + L"'s settings folder: " + d);
}
static void watch_config() {
    int i = A.watch_since ? game_index(g_watch_id) : -1;
    if (i < 0) return;
    const Game& g = A.games[i];
    if (GetTickCount64() - g_watch_started > 15 * 60000) { A.watch_since = 0; show_toast(L"Surreal didn't see " + g.name + L" write its settings. Use Tools, Choose folder.", 2); return; }
    // Off the window's thread: it goes through the folders in AppData and My Games.
    static bool looking = false;
    if (looking) return;
    looking = true;
    std::thread([g, since = A.watch_since] {
        wstr d = find_config_written_since(g, since);
        post_ui([d, since] { looking = false; if (since == A.watch_since) config_found(d); });
    }).detach();
}
static void tick() {
    watch_hdr();
    if (A.tab == TAB_UPSCALER && !A.settings_open) dlssx_look_if_needed();
    if (A.tab == TAB_HDR && !A.settings_open) { bool was = A.hdr.on; A.hdr = hdr_state(); if (A.hdr.on != was) invalidate(); }
    if (A.measuring) invalidate();
    Game* g = G();
    static ULONGLONG look = 0;   // a program that's being updated can be read a moment later
    if (g && (!program_tried(*g) || GetTickCount64() - look > 30000)) { look = GetTickCount64(); find_upscalers(*g); }
    if (g) {
        bool run = game_running(*g);
        if (A.running && !run) { A.running = false; on_game_closed(A.sel); }
        else if (run != A.running) { A.running = run; invalidate(); }
    }
    if (!g_launched_id.empty() && (!g || g->id != g_launched_id)) {
        int i = game_index(g_launched_id);
        if (i >= 0) {
            bool run = game_running(A.games[i]);
            if (run) g_launched_running = true;
            else if (g_launched_running) { g_launched_id.clear(); on_game_closed(i); }
            else if (GetTickCount64() - g_watch_started > 300000) g_launched_id.clear();
        }
    }
    watch_config();
}
void find_config_by_launching() {
    Game* g = G(); if (!g) return;
    g_watch_id = g->id;
    A.watch_since = now_ft() - 10000000ULL;   // 1 s of slack for file time rounding
    g_watch_started = GetTickCount64();
    if (!start_game(*g)) { A.watch_since = 0; return; }
    show_toast(L"Starting the game. Get to the main menu, then close it.");
}

// ---------------------------------------------------------------- file pickers
static wstr pick(bool folder, const wchar_t* title, const wchar_t* filter_name, const wchar_t* filter) {
    IFileOpenDialog* d = nullptr;
    wstr out;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return out;
    DWORD o = 0; d->GetOptions(&o);
    d->SetOptions(o | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
    d->SetTitle(title);
    if (!folder && filter) { COMDLG_FILTERSPEC f[] = { { filter_name, filter } }; d->SetFileTypes(1, f); }
    if (SUCCEEDED(d->Show(A.hwnd))) {
        IShellItem* it = nullptr;
        if (SUCCEEDED(d->GetResult(&it))) { PWSTR p = nullptr; if (SUCCEEDED(it->GetDisplayName(SIGDN_FILESYSPATH, &p))) { out = p; CoTaskMemFree(p); } it->Release(); }
    }
    d->Release();
    return out;
}
void add_game_dialog() {
    wstr p = pick(false, L"Choose the game's program file (.exe)", L"Programs", L"*.exe");
    if (p.empty()) return;
    Game g; wstr why;
    if (!game_from_path(p, g, why)) { show_dialog(L"Surreal couldn't add that", why, { L"OK" }, 0, nullptr); return; }
    for (int i = 0; i < (int)A.games.size(); ++i) if (ieq(A.games[i].exe, g.exe)) { A.settings_open = false; select_game(i); show_toast(L"Already in the list."); return; }
    ini_write(app_ini(), L"ManualGames", g.id, &p);
    settings_changed();
    A.games.push_back(g);
    A.status.push_back(GS_NONE);
    A.settings_open = false;
    select_game((int)A.games.size() - 1);
    show_toast(L"Added " + g.name + L" (" + g.engine_name() + L").");
}
void choose_config_folder() {
    Game* g = G(); if (!g) return;
    wstr d = pick(true, L"Choose the folder with the game's Engine.ini or GameUserSettings.ini", nullptr, nullptr);
    if (d.empty()) return;
    d = with_slash(d);
    if (list_dir(d, L"*.ini").empty()) {
        show_dialog(L"No settings files there", L"Unreal games keep them in ...\\Saved\\Config\\Windows or WindowsNoEditor. Use this folder anyway?", { L"Cancel", L"Use it" }, 1,
            [d](int b) { if (b == 1 && G()) use_config_folder(*G(), d); });
        return;
    }
    use_config_folder(*g, d);
    show_toast(L"Using " + d);
}
void pick_uuu_client() {
    wstr p = pick(false, L"Find UuuClient.exe", L"UuuClient.exe", L"UuuClient.exe;*.exe");
    if (p.empty()) return;
    set_uuu_client(p); settings_changed(); find_tools();
}
// DLSSX (EeK's own app) runs as a separate program, away from the window's thread. note: what to show when it worked.
// files: it changes the game's files, so nothing else may happen meanwhile.
static void dlssx_job(const std::vector<wstr>& commands, const wstr& note, bool files = false) {
    Game* g = G(); if (!g || A.dlssx.empty()) return;
    if (A.dlssx_busy) { show_toast(L"DLSSX is still busy. Try again in a moment.", 2); return; }
    if (files && game_running(*g)) { A.running = true; show_toast(L"Close the game first.", 2); return; }
    A.dlssx_busy = true; A.dlssx_stale = false;
    if (files) { show_progress(L"Changing DLSS files", L"DLSSX is working on this game's files."); A.dlg->cancelable = false; }
    invalidate();
    std::thread([g = *g, exe = A.dlssx, commands, note, files] {
        wstr err; std::vector<wstr> lines;
        for (auto& c : commands) if (err.empty()) dlssx_run(exe, g, c, lines, err);
        DlssxGame now = dlssx_look(exe, g);
        post_ui([err, note, now, files] {
            if (files) end_progress();
            A.dlssx_busy = false; A.dlssx_now = now;
            if (!err.empty()) show_toast(err, 2);
            else if (!note.empty()) { show_toast(note); if (G()) { A.upscalers = game_upscalers(*G(), true); refresh_derived(); } }
            invalidate();
        });
    }).detach();
}
void dlssx_look_if_needed() { if (!A.dlssx.empty() && !A.dlssx_old && G() && !A.dlssx_busy && (A.dlssx_stale || A.dlssx_now.id != G()->id)) dlssx_job({}, L""); }
void dlssx_set(const wchar_t* option, const wstr& value) { dlssx_job({ wstr(L"--driver {game} ") + option + L" \"" + value + L"\"" }, L"Saved in the NVIDIA driver. It works from the game's next start."); }
void dlssx_files_flow(bool update) {
    Game* g = G(); if (!g) return;
    if (!update) { dlssx_job({ L"--restore {game}" }, L"The game's original DLSS files are back.", true); return; }
    show_dialog(L"Update this game's DLSS files?", L"DLSSX replaces them with the newest ones in its library and keeps the originals.\n\nDon't do this in a game with online anti-cheat: it can get you banned.",
                { L"Cancel", L"Update DLSS files" }, 1, [](int b) { if (b == 1) dlssx_job({ L"--swap {game}" }, L"DLSSX is done. Look at the versions below.", true); });
}
void pick_dlssx() {
    wstr p = pick(false, L"Find DLSSX.exe", L"DLSSX.exe", L"DLSSX.exe");
    if (p.empty()) return;
    ini_write(app_ini(), L"Tools", L"DLSSX", &p); settings_changed();
    A.dlssx_now = DlssxGame();   // read again once it's found
    find_tools();
}
void pick_scskiller() {
    wstr p = pick(false, L"Find SCSKiller.exe", L"SCSKiller.exe", L"SCSKiller.exe");
    if (p.empty()) return;
    wstr d = parent_of(p);
    ini_write(app_ini(), L"Tools", L"SCSKiller", &d); settings_changed(); find_tools();
}
void copy_uuu_commands() {
    wstr c = uuu_command_line(A.entries);
    if (c.empty()) { show_toast(L"Nothing to copy: no console settings are selected.", 2); return; }
    copy_to_clipboard(A.hwnd, c);
    show_toast(L"Copied. Paste it into UUU's console after injecting, then press Dump CVars.");
}

// ---------------------------------------------------------------- Live mode, proof test, restore
void toggle_live(bool on) {
    Game* g = G(); if (!g || !live_allowed(*g)) return;
    A.s.live = on;
    A.s.live_after_off = false;   // chosen by hand now
    if (save_sel()) show_toast(on ? L"The in-game check turns on when you apply." : L"The in-game check is removed when you apply.");
}
void proof_start() {
    Game* g = G(); if (!g) return;
    wstr e;
    if (!proof_test(*g, true, e)) { refresh_derived(); show_toast(e, 2); return; }
    refresh_derived();
    do_play();
}
void proof_end(int result) {
    Game* g = G(); if (!g) return;
    wstr e;
    if (!proof_test(*g, false, e)) { refresh_derived(); show_toast(e, 2); return; }
    wstr gf = game_file(*g, L".ini");
    if (result) { wstr v = result == 1 ? L"yes" : L"no"; ini_write(gf, L"Proof", L"Result", &v); }
    refresh_derived();
    if (result == 1) show_toast(L"Proven: the game reads Surreal's settings file. The proof test is off.");
    else if (result == 2 && !g->unreal())
        show_dialog(L"The game ignored the file", L"This game doesn't read user.cfg, so those settings do nothing. The stutter check and the tools still work." +
            wstr(ishimura_game(*g) ? L" For Dead Space, Ishimura Patch's own settings still apply." : L""), { L"OK" }, 0, nullptr);
    else if (result == 2)
        show_dialog(L"The game didn't read the file", L"This game doesn't read Engine.ini from " + g->config_dir +
            L". Find the right folder under Tools, or use UUU.",
            { L"Close", L"Open Tools" }, 1, [](int b) { if (b == 1) { A.tab = TAB_TOOLS; A.body_scroll = 0; invalidate(); } });
    else show_toast(L"Proof test is off.");
}
static void forget_applied(const Game& g) {   // after Restore or a backup put back: nothing counts as applied
    wstr f = game_file(g, L".ini");
    for (auto& k : ini_keys(f, L"AppliedPicks")) ini_write(f, L"AppliedPicks", k, nullptr);
    for (auto k : { L"Signature", L"Live", L"Console" }) ini_write(f, L"Applied", k, nullptr);
    delete_file(game_file(g, L".applied-custom.txt"));
    ini_write(f, L"Status", L"Value", nullptr);
    load_applied(g); sync_edits(); refresh_derived();
}
bool put_back_backup(const wstr& stamp, wstr& err) {
    bool ok = restore_backup(*G(), stamp, err);
    if (ini_read(game_file(*G(), L".ini"), L"Applied", L"Signature").empty()) forget_applied(*G());   // also when it stopped halfway: Surreal's settings are out
    else refresh_derived();
    return ok;
}
void restore_game_flow() {
    Game* g = G(); if (!g) return;
    wstr typed = trim(A.s.custom).empty() ? L"" : L" Your lines under Advanced are cleared as well.";
    show_dialog(L"Restore the game's own settings?", (g->unreal() ? L"Surreal takes its lines out of " + g->name + L"'s settings files, unlocks them and removes the in-game check. A backup is made first."
                                                                 : L"Surreal puts back every line it changed in " + g->name + L"'s files and removes the files it created. A backup is made first.") + typed,
        { L"Cancel", L"Restore" }, -1, [](int b) {
            if (b != 1) return;
            Game* g = G();
            ApplyResult r = restore_game(*g);
            if (!r.ok) { refresh_derived(); show_dialog(L"Couldn't restore", r.error, { L"OK" }, 0, nullptr); return; }
            wstr note = r.error;   // the in-game check couldn't be taken out
            if (A.s.unread) load_selection(*g, A.s);   // the start-up options and switches stay
            A.s.live = false; A.s.custom.clear(); A.s.profile = P_GAME; A.s.pick.clear();
            save_selection(*g, A.s);
            forget_applied(*g);
            if (note.empty()) show_toast(L"The game's own settings are back.");
            else show_dialog(L"Restored, with a note", L"The game's own settings are back. " + note, { L"OK" }, 0, nullptr);
        }, 1);
}

// ---------------------------------------------------------------- My setup (Unreal games)
// Surreal's own choices are kept aside while Game's own or My setup is in the game, and come back with "Surreal's settings".
static Game stash_game(const Game& g) { Game s = g; s.id += L"~surreal"; return s; }
static Selection unstash_surreal(const Game& g) {
    Selection s;
    if (is_file(game_file(stash_game(g), L".ini"))) load_selection(stash_game(g), s);
    else s = A.s;
    if (s.profile == P_GAME) { s.profile = P_RECOMMENDED; s.pick.clear(); }
    return s;
}
// Advanced lines and start-up options typed while Game's own or My setup is in the game: they go to Surreal's settings, where they work.
static bool stash_typed(const Game& g) {
    if (A.s.custom.empty() && A.s.launch_args.empty()) return true;
    Selection s = unstash_surreal(g);
    s.custom = add_lines(s.custom, A.s.custom);
    if (!A.s.launch_args.empty()) s.launch_args = A.s.launch_args;
    return save_selection(stash_game(g), s);
}
static bool stash_surreal(const Game& g) {
    if (A.s.profile == P_GAME && A.s.custom.empty() && A.s.pick.empty()) return stash_typed(g);   // at most start-up options
    return save_selection(stash_game(g), A.s);
}
static wstr my_files_text() {
    wstr t;
    for (auto& f : A.my.files) t += (t.empty() ? L"" : L", ") + f + L".ini";
    return t.empty() ? wstr(L"its settings files") : t;
}
void mysetup_save_flow() {
    Game* g = G(); if (!g || A.busy) return;
    auto go = [] {
        Game* g = G(); if (!g) return;
        int n = 0; wstr e;
        if (!mysetup_save(*g, n, e)) { show_dialog(L"Couldn't save My setup", e, { L"OK" }, 0, nullptr); return; }
        refresh_derived();
        show_toast(n ? fmt(L"Saved My setup: %d of your lines. Nothing in the game changed.", n) : wstr(L"Saved My setup. The game's files have no lines of your own yet."));
    };
    if (!A.my.have) { go(); return; }
    show_dialog(L"Save My setup again?", L"Surreal replaces My setup with " + g->name + L"'s files as they are now. You can put the current copy back later.",
                { L"Cancel", L"Save again" }, 1, [go](int b) { if (b == 1) go(); });
}
void mysetup_previous_flow() {
    Game* g = G(); if (!g || A.my_prev.empty()) return;
    show_dialog(L"Put back the previous copy?", L"My setup goes back to the copy saved " + A.my_prev + L". You can undo this the same way. Nothing in the game changes until you switch.",
                { L"Cancel", L"Put back" }, 1, [](int b) {
                    if (b != 1 || !G()) return;
                    wstr e;
                    if (!mysetup_put_back_previous(*G(), e)) { show_dialog(L"Couldn't put it back", e, { L"OK" }, 0, nullptr); return; }
                    refresh_derived();
                    show_toast(L"The previous copy of My setup is back.");
                });
}
static wstr g_my_err;   // the last switch's error, for the command line
static bool mysetup_switch_now(int target, bool cli = false) {
    Game* g = G(); if (!g) return false;
    g_my_err.clear();
    if (game_running(*g)) { A.running = true; g_my_err = L"Close the game first."; if (!cli) show_toast(g_my_err, 2); return false; }
    if (!choices_ready()) { g_my_err = UNREAD; refresh_derived(); return false; }
    // They're reset below, so nothing goes on until they're safely kept aside.
    bool kept = A.mys.surreal || A.s.profile != P_GAME ? stash_surreal(*g) : stash_typed(*g);
    Selection back = unstash_surreal(*g);
    if (!kept || back.unread) { g_my_err = back.unread ? UNREAD : UNSAVED; refresh_derived(); if (!cli) show_dialog(L"Couldn't switch", g_my_err, { L"OK" }, 0, nullptr); return false; }
    ApplyResult r = restore_game(*g);   // Surreal's lines and the in-game check out, switched-off lines back on
    if (!r.ok) { g_my_err = r.error; refresh_derived(); if (!cli) show_dialog(L"Couldn't switch", r.error, { L"OK" }, 0, nullptr); return false; }
    wstr e;
    if (!mysetup_use(*g, target == 1, e)) { g_my_err = e; if (!cli) show_dialog(L"Couldn't switch", e, { L"OK" }, 0, nullptr); forget_applied(*g); return false; }
    A.s = Selection(); A.s.profile = P_GAME;
    A.s.lock_file = back.lock_file; A.s.device_profile = back.device_profile;
    save_selection(*g, A.s);
    forget_applied(*g);
    if (target == 2) {
        A.s = back;
        save_selection(*g, A.s);
        sync_edits(); refresh_derived();
        if (cli) { ApplyResult a = apply_now(*g, false); if (!a.ok) { g_my_err = a.error; return false; } refresh_derived(); return true; }
        do_apply(false);   // asks what Apply always asks (in-game check, settings folder) and shows the result
        return true;
    }
    if (!cli && !r.error.empty()) show_dialog(L"Switched, with a note", r.error, { L"OK" }, 0, nullptr);
    else if (!cli) show_toast(target == 1 ? L"My setup is back in the game. Surreal adds nothing." : L"The game's own settings are in use. Your lines are switched off, not deleted.");
    return true;
}
void mysetup_switch_flow(int target) {
    Game* g = G(); if (!g || A.busy || !A.my.have) return;
    if (game_running(*g)) { A.running = true; show_toast(L"Close the game to switch.", 2); return; }
    refresh_derived();   // the files may have been edited since the game was selected
    wstr files = my_files_text();
    wstr title, body, go_label;
    if (target == 0) {
        title = L"Use the game's own settings?";
        body = L"Surreal takes its own lines out, and your " + fmt(L"%d", (int)A.my.lines.size()) + L" saved lines in " + files
             + L" are switched off, not deleted.";
        go_label = L"Use game's own";
    } else if (target == 1) {
        title = L"Put My setup back?";
        body = L"Surreal takes its own lines out and puts your saved " + files + L" back exactly as they were when you saved them (" + time_text(A.my.when) + L").";
        go_label = L"Use My setup";
    } else {
        Selection b = unstash_surreal(*g);
        int p = detect_profile(b, *g, A.caps);
        title = L"Use Surreal's settings?";
        body = wstr(L"Your saved lines are switched off, not deleted. Then Surreal applies its ") + PROFILE_NAMES[p] + L" preset.";
        go_label = L"Use Surreal's";
    }
    body += L"\n\nOnly settings files change. A backup is made first.";
    auto confirm = [title, body, go_label, target] {
        show_dialog(title, body, { L"Cancel", go_label }, 1, [target](int b) { if (b == 1) mysetup_switch_now(target); });
    };
    // Hand edits made after saving would be overwritten (My setup) or switched off only in part: offer to save them first.
    if (!A.mys.matches && !A.mys.mine_off && !A.mys.surreal) {
        show_dialog(L"Save your changes first?", L"You changed " + g->name + L"'s settings files after saving My setup. Save these changes as My setup first?",
                    { L"Cancel", L"Switch anyway", L"Save, then switch" }, 2, [confirm](int b) {
                        if (b == 2) { Game* g = G(); int n = 0; wstr e; if (!g || !mysetup_save(*g, n, e)) { show_dialog(L"Couldn't save My setup", e, { L"OK" }, 0, nullptr); return; } refresh_derived(); confirm(); }
                        else if (b == 1) confirm();
                    });
        return;
    }
    confirm();
}
// Advanced lines with what each one sets: nothing for a header, a comment or a line Surreal can't use.
struct Typed { wstr line; std::vector<Entry> sets; };
static std::vector<Typed> typed_lines(const Game& g, const wstr& custom) {
    std::vector<Typed> v; wstr sec;
    for (auto& l : split(replace_all(custom, L"\r", L""), L'\n')) {
        v.push_back({ l, {} });
        if (is_custom_header(l)) sec = l; else parse_lines(sec + L"\n" + l, g, "custom", v.back().sets, nullptr);
    }
    return v;
}
// Whether the line does what this row does, however it's written: under a [Section] line or with the section in front.
static bool sets_row(const Typed& t, const CmpRow& r) {
    if (t.sets.empty()) return ieq(trim(t.line), mysetup_custom_line(r));
    const Entry& e = t.sets[0];
    return ieq(e.file, r.cvar ? L"Engine" : r.file.c_str()) && ieq(e.section, r.cvar ? L"SystemSettings" : r.section.c_str()) && ieq(e.key, r.key) && ieq(e.value, trim(r.mine));
}
bool mysetup_added(const CmpRow& r) {
    static wstr of; static std::vector<Typed> have;   // called while drawing: parsed again only when the lines changed
    Game* g = G(); if (!g) return false;
    if (wstr now = g->id + L"\n" + A.my_target.custom; of != now) { of = now; have = typed_lines(*g, A.my_target.custom); }
    for (auto& t : have) if (sets_row(t, r)) return true;
    return false;
}
// Saves Surreal's settings after "Add to Surreal": the kept-aside copy, or the current selection (then Apply writes it).
static bool save_target(const Game& g) {
    A.my_target.profile = detect_profile(A.my_target, g, A.caps);
    bool ok;
    if (A.my_stash) ok = save_selection(stash_game(g), A.my_target);
    else { A.s = A.my_target; ok = save_selection(g, A.s); sync_edits(); }
    refresh_derived();
    if (!ok) show_toast(UNSAVED, 2);
    return ok;
}
static bool target_ready() {
    if (!A.my_target.unread) return true;
    if (choices_ready()) show_toast(UNREAD, 2);   // it's the kept-aside copy
    refresh_derived();   // reads it again
    return false;
}
void mysetup_add(const std::vector<CmpRow>& rows) {
    Game* g = G(); if (!g || !target_ready()) return;
    int n = 0;
    for (auto& r : rows) {
        if ((r.kind != CMP_DIFF && r.kind != CMP_MINE) || mysetup_added(r)) continue;
        A.my_target.custom = add_lines(A.my_target.custom, mysetup_custom_line(r));
        ++n;
    }
    if (!n) return;
    bool stash = A.my_stash;
    if (!save_target(*g)) return;
    wstr what = n == 1 ? wstr(L"Added to Surreal's settings.") : fmt(L"Added %d of your lines to Surreal's settings.", n);
    show_toast(what + (stash ? L" They're used when you switch to Surreal's settings." : L" Apply to write them into the game."));
}
void mysetup_remove(const CmpRow& r) {
    Game* g = G(); if (!g || !target_ready()) return;
    wstr out;
    for (auto& t : typed_lines(*g, A.my_target.custom)) if (!sets_row(t, r)) out += (out.empty() ? L"" : L"\r\n") + t.line;
    A.my_target.custom = trim(out).empty() ? L"" : out;
    if (save_target(*g)) show_toast(L"Taken out of Surreal's settings.");
}

// ---------------------------------------------------------------- other engines
// ---------------------------------------------------------------- tab order
std::vector<wstr> tab_order(const wchar_t* key, const std::vector<wstr>& all) {
    std::vector<wstr> out;
    auto in = [](const std::vector<wstr>& v, const wstr& s) { return std::find(v.begin(), v.end(), s); };
    for (auto& s : split(ini_read(app_ini(), L"App", key), L',')) if (in(all, s) != all.end() && in(out, s) == out.end()) out.push_back(s);
    for (size_t i = 0; i < all.size(); ++i) if (in(out, all[i]) == out.end()) out.insert(i ? in(out, all[i - 1]) + 1 : out.begin(), all[i]);
    return out;
}
void save_tab_order(const wchar_t* key, const std::vector<wstr>& order) {
    wstr v; for (auto& s : order) v += (v.empty() ? L"" : L",") + s;
    ini_write(app_ini(), L"App", key, order.empty() ? nullptr : &v);
    settings_changed();
}
bool tab_shown(int tab) {
    Game* g = G();
    if (tab == TAB_MYSETUP) return g && g->unreal();
    if (tab == TAB_IMPROVE) return g && tab_count_for(*g, C_IMPROVE) > 0;
    if (!g || g->unreal()) return true;
    if (tab == TAB_TOOLS) return engine_has_tweaks(*g) || g->engine == E_RE;   // nothing there for the others
    if (tab >= TAB_STUTTER && tab <= TAB_INPUT) return tab_count_for(*g, tab - TAB_STUTTER) > 0;
    return true;
}
void cfg_steps_dialog() {
    Game* g = G(); if (!g) return;
    wstr exe = g->exe;
    show_dialog(L"Turn off Control Flow Guard for this game",
        L"In Windows Security, open App & browser control > Exploit protection > Program settings, add this game and switch Control flow guard (CFG) Off. "
        L"This game becomes less protected. The Guide has every step.",
        { L"Close", L"Guide", L"Copy game path", L"Open Windows Security" }, 3, [exe](int b) {
            if (b < 1) return;
            if (b == 1) open_guide(L"control-flow-guard");
            else if (b == 2) { copy_to_clipboard(A.hwnd, exe); show_toast(L"Copied the game's path."); }
            else if (!open_shell(L"windowsdefender://exploitprotection")) open_shell(L"windowsdefender:");
            cfg_steps_dialog();
        });
}
void open_guide(const wstr& section) {
    if (!open_shell(GUIDE_URL + replace_all(section, L" ", L"-"))) show_toast(L"Couldn't open the browser.", 2);
}
void open_licenses() {   // the file next to Surreal.exe, or the same one online when it's gone
    for (auto& f : surreal_docs()) if (file_part(f) == L"THIRD-PARTY-NOTICES.txt") { open_text(f); return; }
    if (!open_shell(L"https://github.com/" SURREAL_REPO L"/blob/main/THIRD-PARTY-NOTICES.txt")) show_toast(L"Couldn't open the browser.", 2);
}
void ishimura_switch_flow() {
    Game* g = G(); if (!g) return;
    bool back = A.ish.loader == L"dinput8.dll" && A.ish_switched;
    show_dialog(back ? L"Switch Ishimura Patch back?" : L"Switch Ishimura Patch to the EA app version?",
        back ? L"Surreal renames dinput8.dll back to winmm.dll in the game folder, as the patch ships."
             : L"Surreal renames winmm.dll to dinput8.dll in the game folder, as the patch's author advises. You can switch back here.",
        { L"Cancel", back ? L"Switch back" : L"Switch" }, 1, [](int b) {
            if (b != 1 || !G()) return;
            wstr e;
            if (ishimura_switch_loader(*G(), e)) { refresh_derived(); show_toast(L"Done. Start the game; Ishimura Patch writes its log if it loaded."); }
            else show_toast(e, 2);
        });
}
void rebuild_cache_flow() {
    Game* g = G(); if (!g) return;
    show_dialog(L"Rebuild the shader cache?",
        L"Surreal moves " + file_part(A.shader_cache) + L" into its backups. The game's next start can take a few minutes and stutter at first.",
        { L"Cancel", L"Rebuild" }, 1, [](int b) {
            if (b != 1 || !G()) return;
            wstr e;
            if (re_rebuild_shader_cache(*G(), e)) { refresh_derived(); show_toast(L"Moved. The game builds a fresh shader cache next time it starts."); }
            else show_toast(e, 2);
        });
}
void restore_cache_flow() {
    Game* g = G(); if (!g) return;
    wstr dir = backups_dir(*g) + L"ShaderCache\\";
    str where; read_file(dir + L"where.txt", where);
    wstr dst = trim(widen(where));
    if (dst.empty() || !is_file(dir + file_part(dst))) { show_toast(L"Surreal has no saved shader cache for this game.", 2); return; }
    if (game_running(*g)) { show_toast(L"Close the game first.", 2); return; }
    // Set the rebuilt cache aside first, so a failed move loses nothing.
    wstr aside = dst + L".surreal-new";
    bool had = is_file(dst);
    if (had && !MoveFileExW(dst.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING)) { show_toast(L"Couldn't put it back. Is the game folder read-only?", 2); return; }
    if (!MoveFileExW((dir + file_part(dst)).c_str(), dst.c_str(), MOVEFILE_COPY_ALLOWED)) {
        if (had) MoveFileExW(aside.c_str(), dst.c_str(), 0);
        show_toast(L"Couldn't put it back. Is the game folder read-only?", 2); return;
    }
    if (had) delete_file(aside);
    delete_tree(dir);
    refresh_derived();
    show_toast(L"The old shader cache is back.");
}

// ---------------------------------------------------------------- stutter check
static wstr settings_label() {
    Game* g = G();
    if (!g) return SURREAL_OFF;
    bool mine_on = A.my.have && !A.mys.mine_off && !A.my.lines.empty();
    if (!A.applied_ever || !has_surreal_blocks(*g)) return mine_on && A.mys.matches ? L"My setup" : mine_on ? L"My setup (changed)" : SURREAL_OFF;
    if (pending_count() > 0) return L"Surreal, applied " + time_text(A.applied_when);
    int p = detect_profile(A.s, *g, A.caps);
    return wstr(p >= 0 && p < P_COUNT ? PROFILE_NAMES[p] : L"Custom") + (mine_on ? L" + your lines" : L"");
}
static std::atomic<int> g_measure_gen{0};
void measure_stop() {
    ++g_measure_gen;   // PresentMon finishes on its own (it runs as administrator); its result is dropped
    A.measuring = false; A.measuring_id.clear();
    show_toast(L"Stopped. Nothing was saved.");
}
static void measure_go() {
    Game* g = G(); if (!g) return;
    if (!game_running(*g)) { show_toast(L"The game isn't running any more, so nothing was measured.", 2); return; }
    Game copy = *g;
    wstr label = settings_label();
    int gen = ++g_measure_gen;
    // A file per run: a stopped run's PresentMon may still be writing its own.
    wstr mdir = g_data_dir + L"Measure\\";
    for (auto& f : list_dir(mdir, L"run-*.csv")) delete_file(mdir + f);   // leftovers; one still open just stays
    wstr csv = mdir + fmt(L"run-%llu-%d.csv", (unsigned long long)GetTickCount64(), gen);
    A.measuring = true; A.measuring_id = g->id;
    A.measure_t0 = 0;   // set when Windows has given permission and PresentMon runs
    A.measure_ms = (MEASURE_LEAD + MEASURE_SECONDS) * 1000ULL;
    invalidate();
    std::thread([copy, label, csv, gen] {
        wstr err;
        Run r;
        bool captured = measure_capture(copy, csv, [gen] { post_ui([gen] { if (gen == g_measure_gen) { A.measure_t0 = GetTickCount64(); invalidate(); } }); }, err);
        bool ok = captured && analyze_frames(csv, file_part(copy.exe), MEASURE_LEAD, r, err);
        delete_file(csv);
        if (gen != g_measure_gen) return;
        if (captured && !ok && !game_running(copy)) err = L"The game closed before the minute was up. Nothing was saved.";
        post_ui([ok, err, r, copy, gen, label]() mutable {
            if (gen != g_measure_gen) return;
            if (ok) { r.when = now_ft(); r.label = label; if (!save_run(copy, r)) { ok = false; err = L"Measured, but the result couldn't be saved. Its file may be in use."; } }
            A.measuring = false; A.measuring_id.clear();
            MessageBeep(ok ? MB_ICONASTERISK : MB_ICONEXCLAMATION);
            FLASHWINFO fw = { sizeof(fw), A.hwnd, FLASHW_TRAY | FLASHW_TIMERNOFG, 3, 0 };
            if (A.hwnd) FlashWindowEx(&fw);
            if (G() && G()->id == copy.id) refresh_derived();
            if (!ok) { show_toast(err, 2); return; }
            show_toast(fmt(L"Measured: %d stutters a minute, %.0f fps on average. Results are on Verify.", (int)std::lround(r.seconds > 0 ? r.stutters * 60 / r.seconds : 0), r.avg_fps));
        });
    }).detach();
}
static void measure_after_download() {
    if (!presentmon_exe().empty()) { measure_go(); return; }
    g_http_cancel = false;
    show_progress(L"Getting PresentMon", L"Surreal is downloading PresentMon, Intel's free frame-timing tool (1 MB). This happens once.");
    std::thread([] {
        wstr err;
        bool ok = presentmon_ensure([](const wstr& t, double f) { post_ui([t, f] { if (A.dlg && A.dlg->progress) { A.dlg->detail = t; A.dlg->frac = f; } invalidate(); }); }, err);
        post_ui([ok, err] {
            end_progress();
            if (!ok) { if (!g_http_cancel) show_dialog(L"PresentMon couldn't be downloaded", err, { L"OK" }, 0, nullptr); return; }
            measure_go();
        });
    }).detach();
}
void measure_flow() {
    Game* g = G(); if (!g || A.busy || A.measuring) return;
    if (!game_running(*g)) {
        show_dialog(L"The game isn't running", L"Start the game, go somewhere it usually stutters, then press Measure one minute again.",
            { L"Cancel", L"Start the game" }, 1, [](int b) { if (b == 1) do_play(); });
        return;
    }
    show_dialog(L"Measure one minute of play",
        fmt(L"Windows asks for permission: frame timing needs administrator rights.\n\nSwitch to the game within %d seconds and play where it stutters. A chime ends the minute.", MEASURE_LEAD),
        { L"Cancel", L"Start" }, 1, [](int b) { if (b == 1) measure_after_download(); });
}
void clear_runs_flow() {
    Game* g = G(); if (!g) return;
    show_dialog(L"Clear the stutter results?", L"The measurements for " + g->name + L" are deleted. This can't be undone.", { L"Cancel", L"Clear" }, -1,
        [](int b) { if (b != 1 || !G()) return; clear_runs(*G()); refresh_derived(); }, 1);
}
void game_settings_flow() {
    Game* g = G(); if (!g) return;
    wstr f, err; int n = 0;
    if (!uuu_game_settings(*g, f, n, err)) { show_toast(err, 2); return; }
    open_text(f);
    show_toast(fmt(L"Saved %d hidden settings and opened them in Notepad.", n));
}
void rescan_upscalers() {
    Game* g = G(); if (!g) return;
    A.upscalers = game_upscalers(*g, true); A.dlssx_stale = true;
    refresh_derived();   // Ray Reconstruction rows depend on what was found
    show_toast(A.upscalers.empty() ? L"Still no DLSS, FSR or XeSS files in the game folder." : fmt(L"Found %d.", (int)A.upscalers.size()));
}

// ---------------------------------------------------------------- scanning
void start_scan() {
    if (A.scanning) return;
    A.scanning = true; A.scan_text = L"Starting";
    if (A.hwnd) SetTimer(A.hwnd, TM_FRAMES, 33, nullptr);
    invalidate();
    std::thread([] {
        auto* res = new std::vector<Game>(scan_games([](const wstr& t) { post_ui([t] { A.scan_text = t; }); }));
        post_ui([res] {
            wstr cur = G() ? G()->id : ini_read(app_ini(), L"App", L"LastGame");
            save_typed();
            A.games = std::move(*res); delete res;
            A.status.assign(A.games.size(), GS_NONE);
            for (int i = 0; i < (int)A.games.size(); ++i) update_status(i);
            A.scanning = false;
            int s = game_index(cur);
            select_game(s >= 0 ? s : (A.games.empty() ? -1 : 0));
            invalidate();
        });
    }).detach();
}

// ---------------------------------------------------------------- settings backup (portable: off unless chosen)
// The copy sits in a folder of its own: "Surreal Settings" inside the folder picked. 1.8.3 and older used the picked folder itself,
// so there the user's own files can be next to the copy: only files with Surreal's names are replaced or deleted, never the folder.
static const wchar_t* BK_NAME = L"Surreal Settings";
static const wchar_t* BK_NOTE = L"Surreal settings backup.txt";
static const wchar_t* BK_OLD = L"Previous ";   // an earlier copy moved aside: "Previous 20261224-221405" inside the backup folder
static const char* BK_MARK = "This folder holds a copy of Surreal's settings. Surreal can restore them from here.\r\n";
static wstr default_backup() { return join(roaming_appdata(), BK_NAME); }
static wstr backup_in_use() { return no_slash(ini_read(app_ini(), L"Backup", L"Folder")); }
static wstr backup_dir_in(const wstr& picked) {
    wstr d = no_slash(picked);
    return ieq(file_part(d), BK_NAME) || ieq(d, backup_in_use()) ? d : join(d, BK_NAME);
}
static bool mirror_to(const wstr& dir) {
    wstr from = g_data_dir + L"Games\\", to = join(dir, L"Games\\");
    bool ok = mkdirs(to) && write_file(join(dir, BK_NOTE), BK_MARK);
    ok = (!is_file(app_ini()) || copy_file(app_ini(), join(dir, L"Surreal.ini"))) && ok;
    for (auto& f : game_files_in(g_data_dir)) ok = copy_file(from + f, to + f) && ok;
    // Surreal's files deleted here are deleted there too.
    for (auto& f : game_files_in(dir)) if (!is_file(from + f)) delete_file(to + f);
    return ok;
}
void settings_changed() {
    wstr dir = backup_in_use();
    if (!dir.empty()) mirror_to(dir);
}
// Deletes a copy Surreal made. A folder goes only when it's Surreal's own and nothing else is left in it.
static void delete_backup(const wstr& dir) {
    if (!is_file(join(dir, BK_NOTE))) return;
    for (auto& f : game_files_in(dir)) delete_file(join(dir, L"Games\\" + f));
    delete_file(join(dir, L"Surreal.ini")); delete_file(join(dir, BK_NOTE));
    for (auto& d : list_dir(dir, wstr(BK_OLD) + L"*", true, false)) delete_backup(join(dir, d));
    RemoveDirectoryW(join(dir, L"Games").c_str());
    if (ieq(file_part(dir), BK_NAME) || starts_with_i(file_part(dir), BK_OLD)) RemoveDirectoryW(dir.c_str());
}
static bool saved_check_at_startup() { return ini_read(app_ini(), L"App", L"CheckAtStartup", L"1") != L"0"; }
static bool restore_from(const wstr& picked, wstr& err) {
    wstr dir = no_slash(picked);
    if (is_file(join(dir, BK_NAME) + L"\\Surreal.ini")) dir = join(dir, BK_NAME);
    if (!is_file(join(dir, L"Surreal.ini"))) { err = L"There's no Surreal backup in " + dir + L"."; return false; }
    wstr keep = backup_in_use();
    copy_file(join(dir, L"Surreal.ini"), app_ini());
    mkdirs(g_data_dir + L"Games");
    for (auto& f : game_files_in(dir)) copy_file(join(dir, L"Games\\" + f), g_data_dir + L"Games\\" + f);
    if (!keep.empty()) ini_write(app_ini(), L"Backup", L"Folder", &keep);
    g_typed.clear();   // lines that couldn't be saved before don't go over the restored ones
    for (auto& o : A.order) o.clear();   // read again from the restored file
    A.check_at_startup = saved_check_at_startup();
    return true;
}
// Keeps the copy in dir from now on ("" = no copy). note: where an earlier copy found there went.
static bool set_backup(const wstr& dir, wstr& note, wstr& err) {
    if (dir.empty()) { ini_write(app_ini(), L"Backup", L"Folder", nullptr); invalidate(); return true; }
    if (starts_with_i(with_slash(dir), g_data_dir)) { err = L"That folder goes away with Surreal. Pick one somewhere else."; return false; }
    if (!ieq(dir, backup_in_use()) && is_file(join(dir, L"Surreal.ini"))) {
        // Someone's earlier settings: move them aside instead of writing over them.
        SYSTEMTIME t; GetLocalTime(&t);
        wstr old = join(dir, BK_OLD + fmt(L"%04d%02d%02d-%02d%02d%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond)), base = old;
        for (int n = 2; is_dir(old); ++n) old = base + fmt(L"-%d", n);
        mkdirs(old);
        bool ok = !is_dir(join(dir, L"Games")) || MoveFileExW(join(dir, L"Games").c_str(), join(old, L"Games").c_str(), 0);
        if (ok && !MoveFileExW(join(dir, L"Surreal.ini").c_str(), join(old, L"Surreal.ini").c_str(), 0)) { ok = false; MoveFileExW(join(old, L"Games").c_str(), join(dir, L"Games").c_str(), 0); }
        if (ok) write_file(join(old, BK_NOTE), BK_MARK);
        if (!ok) { err = L"There's an older backup in " + dir + L" that Surreal couldn't move aside, so it left it as it is."; return false; }
        note = L" The backup that was there is now in " + file_part(old) + L" inside it.";
    }
    if (!mirror_to(dir)) { err = L"Surreal couldn't write to " + dir + L"."; return false; }
    ini_write(app_ini(), L"Backup", L"Folder", &dir);
    copy_file(app_ini(), join(dir, L"Surreal.ini"));   // with the folder just saved in it
    invalidate();
    return true;
}
static void use_backup(const wstr& dir) {
    wstr note, err;
    if (!set_backup(dir, note, err)) show_dialog(L"No backup was made", err, { L"OK" }, 0, nullptr);
    else if (!dir.empty()) show_toast(L"A copy is kept in " + dir + L"." + note);
}
void open_settings_backup_choice(bool first_run) {
    wstr body = L"Deleting the Surreal folder also deletes your settings. A backup in your user folder survives that.";
    show_dialog(first_run ? L"Keep a backup of your settings?" : L"Settings backup", body,
        { L"No backup", L"Restore from a backup", L"Choose a folder", L"Keep a backup (recommended)" }, 3, [](int b) {
            if (b == 0) use_backup(L"");
            else if (b == 3) use_backup(default_backup());
            else if (b == 2) { wstr d = pick(true, L"Choose where to keep a copy of Surreal's settings", nullptr, nullptr); if (!d.empty()) use_backup(backup_dir_in(d)); }
            else if (b == 1) {
                wstr d = pick(true, L"Choose the folder with Surreal's settings backup", nullptr, nullptr);
                if (d.empty()) return;
                wstr e;
                if (restore_from(d, e)) { show_toast(L"Settings restored."); start_scan(); }
                else show_dialog(L"Nothing to restore", e, { L"OK" }, 0, nullptr);
            }
        });
    A.dlg->link = 1;
}
static void first_run_flow() {
    wstr def = default_backup();
    if (is_file(def + L"\\Surreal.ini")) {
        show_dialog(L"Restore your Surreal settings?", L"Surreal found a copy of your settings from before in " + def + L".",
            { L"Start fresh", L"Restore" }, 1, [def](int b) {
                if (b == 1) { wstr e; if (restore_from(def, e)) { ini_write(app_ini(), L"Backup", L"Folder", &def); show_toast(L"Settings restored."); start_scan(); return; } }
                open_settings_backup_choice(true);
            });
        return;
    }
    open_settings_backup_choice(true);
}

// ---------------------------------------------------------------- theme
static bool windows_light() {
    DWORD v = 0, n = sizeof(v);
    return RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &n) == ERROR_SUCCESS && v == 1;
}
static COLORREF cref(Col c) { return RGB((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255)); }
void apply_theme_pref() {
    bool dark = A.theme_pref == L"light" ? false : A.theme_pref == L"system" ? !windows_light() : true;
    set_theme(dark);
    td_set_style(dark, A.text_size / 100.f);
    if (g_br_surf2) DeleteObject(g_br_surf2);
    g_br_surf2 = CreateSolidBrush(cref(T.surf2));
    if (A.hwnd) {
        BOOL d = dark; DwmSetWindowAttribute(A.hwnd, 20, &d, sizeof(d));
        COLORREF cap = cref(T.side), txt = cref(T.text);
        DwmSetWindowAttribute(A.hwnd, 35, &cap, sizeof(cap));
        DwmSetWindowAttribute(A.hwnd, 36, &txt, sizeof(txt));
        for (HWND e : { A.ed_search, A.ed_custom, A.ed_args }) if (e) { SetWindowTheme(e, dark ? L"DarkMode_Explorer" : L"Explorer", nullptr); InvalidateRect(e, nullptr, TRUE); }
    }
    invalidate();
}

// ---------------------------------------------------------------- uninstall
struct Touched { Game g; bool blocks = false, live = false, switched = false; };
static std::vector<Touched> touched_games() {
    std::vector<Touched> out;
    for (auto& f : list_dir(g_data_dir + L"Games", L"*.ini")) {
        wstr p = g_data_dir + L"Games\\" + f;
        Game g;
        g.id = ini_read(p, L"Game", L"Id");
        if (g.id.empty()) continue;
        g.name = ini_read(p, L"Game", L"Name"); g.exe = ini_read(p, L"Game", L"Exe"); g.bin_dir = ini_read(p, L"Game", L"BinDir");
        g.config_dir = ini_read(p, L"Game", L"ConfigDir"); g.saved_dir = ini_read(p, L"Game", L"SavedDir"); g.platform = ini_read(p, L"Game", L"Platform");
        g.project = ini_read(p, L"Game", L"Project"); g.install_dir = ini_read(p, L"Game", L"InstallDir");
        g.engine = _wtoi(ini_read(p, L"Game", L"Engine", L"0").c_str()); g.data_dir = ini_read(p, L"Game", L"DataDir");
        Touched t; t.g = g; t.blocks = has_surreal_blocks(g) || proof_test_on(g) || (g.unreal() && mysetup_state(g, MySetup()).mine_off) || movies_off(g);
        t.live = g.unreal() && live_state(g).present();
        t.switched = ini_read(p, L"Ishimura", L"Switched") == L"1" && ishimura_state(g).loader == L"dinput8.dll";   // not when the user renamed it back
        if (t.blocks || t.live || t.switched) out.push_back(t);
    }
    return out;
}
// Deletes what Surreal keeps in Data, by name, and each folder once it's empty: another program in the same folder can use Data too.
static void delete_data() {
    auto each = [](const wchar_t* dir, bool dirs, const std::function<bool(const wstr&)>& ours) {
        wstr d = g_data_dir + dir + L"\\";
        for (auto& f : list_dir(d, L"*", dirs, !dirs)) if (ours(f)) delete_tree(d + f);   // a file here, or a folder of ours
        RemoveDirectoryW(no_slash(d).c_str());
    };
    delete_file(app_ini()); delete_file(g_data_dir + L"hdr.ini"); delete_file(g_data_dir + L"colors.ini");
    each(L"Games", false, [](const wstr& f) { return game_named(f) && (wild(L"*.ini", f.c_str()) || wild(L"*.txt", f.c_str()) || wild(L"*.was", f.c_str()) || wild(L"*.surreal-tmp", f.c_str())); });
    each(L"Backups", true, game_named);
    each(L"Reports", false, game_named);
    each(L"Measure", false, [](const wstr& f) { return wild(L"run-*.csv", f.c_str()); });
    delete_ue4ss_cache(); delete_presentmon();
    each(L"Cache", false, [](const wstr& f) { return ieq(f, L"engines.ini"); });
    update_delete_files();
    each(L"Logs", false, [](const wstr& f) { return starts_with_i(f, L"surreal.log"); });
    RemoveDirectoryW(no_slash(g_data_dir).c_str());
}
// mode: 0 ask, 1 keep settings, 2 delete everything. revert: -1 ask (checkbox), 0/1 forced.
static int run_uninstall(HWND owner, int mode, int revert) {
    const bool interactive = mode == 0;
    // Close another running Surreal first.
    for (int i = 0; i < 50; ++i) {
        HWND other = nullptr;
        while ((other = FindWindowExW(nullptr, other, CLASS, nullptr)) != nullptr) if (other != A.hwnd) break;
        if (!other) break;
        PostMessageW(other, WM_CLOSE, 0, 0);
        Sleep(100);
    }
    auto games = touched_games();
    int n_live = 0; for (auto& t : games) if (t.live) ++n_live;
    wstr keep_dir = backup_in_use();
    if (keep_dir.empty()) keep_dir = default_backup();
    BOOL revert_b = TRUE;
    if (mode == 0) {
        wstr content = L"Surreal removes its own files.";
        if (!games.empty()) content += fmt(L" It has changed %d %s", (int)games.size(), games.size() == 1 ? L"game:" : L"games:");
        for (auto& t : games) content += L"\n  \x2022 " + t.g.name;
        if (n_live) content += L"\n\nThe in-game check (UE4SS and Surreal's mod) is removed from every game it was added to.";
        wstr keep_detail = L"A copy of your choices goes to " + keep_dir;
        TdButton b[] = { { 100, L"Uninstall and keep my settings", keep_detail.c_str(), TD_NORMAL },
                         { 101, L"Keep my settings in another folder", L"Choose where the copy goes", TD_NORMAL },
                         { 102, L"Uninstall and delete everything", L"Also deletes any settings backup Surreal made", TD_DANGER },
                         { IDCANCEL, L"Cancel", nullptr, TD_NORMAL } };
        int check = 1;
        int pressed = td_show(owner, L"Uninstall Surreal", L"Uninstall Surreal?", content.c_str(), b, 4, IDCANCEL, IDCANCEL,
                              games.empty() ? nullptr : L"Also take Surreal's settings out of these games' files (recommended)", &check);
        revert_b = check ? TRUE : FALSE;
        if (pressed != 100 && pressed != 101 && pressed != 102) return 0;
        if (pressed == 101) {
            wstr d = pick(true, L"Choose where to keep a copy of Surreal's settings", nullptr, nullptr);
            if (d.empty()) return 0;
            keep_dir = backup_dir_in(d);
            mode = 1;
        } else mode = pressed == 100 ? 1 : 2;
    } else revert_b = revert != 0;
    // Games must be closed: their files are changed and Live mode's DLL is loaded into them.
    for (;;) {
        wstr running;
        for (auto& t : games) if (!t.g.exe.empty() && find_process(file_part(t.g.exe))) running += L"\n  \x2022 " + t.g.name;
        if (running.empty()) break;
        if (!interactive) return 0;
        if (td_message_box(owner, (L"Close these games first:" + running).c_str(), L"Uninstall Surreal", MB_RETRYCANCEL | MB_ICONWARNING) != IDRETRY) return 0;
    }
    wstr report;
    if (!hdr_put_back()) report += L"\nWindows HDR couldn't be turned back off. You can do it in Windows' display settings.";
    if (!colors_finish()) report += L"\nWindows' \"Automatically manage color for apps\" couldn't be switched off and on again after HDR. Check that it's on in Windows' display settings.";
    int reverted = 0, lived = 0;
    for (auto& t : games) {
        if (revert_b && t.blocks) { ApplyResult r = restore_game(t.g); if (r.ok) ++reverted; else report += L"\n" + t.g.name + L": " + r.error; }
        if (revert_b && t.switched) { wstr e; if (!ishimura_switch_loader(t.g, e)) report += L"\n" + t.g.name + L": " + e; else if (!t.blocks) ++reverted; }
        if (t.g.unreal() && live_state(t.g).present()) { wstr e; if (live_remove(t.g, e)) ++lived; else report += L"\n" + t.g.name + L": " + e; }
        else if (t.live) ++lived;
    }
    for (auto& f : game_files_in(g_data_dir)) if (str raw; !read_file(g_data_dir + L"Games\\" + f, raw)) report += L"\nCouldn't read Data\\Games\\" + f + L".";
    // Data holds the only record of what Surreal changed, so it stays when something couldn't be undone.
    bool keep_data = !report.empty();
    wstr kept, note, e;
    if (mode == 1) {
        if (set_backup(keep_dir, note, e)) kept = keep_dir;
        else { keep_data = true; report += L"\n" + e; }
    } else for (wstr d : { backup_in_use(), default_backup() }) if (!d.empty()) delete_backup(d);
    log_line(L"Uninstall: reverted " + fmt(L"%d, live removed %d", reverted, lived) + report);
    // Surreal's own files. Never the whole folder: the user may have unzipped into Downloads.
    if (!keep_data) delete_data();
    for (auto& f : surreal_docs()) delete_file(f);
    for (auto& f : update_leftovers()) if (is_file(f)) delete_file(f);   // the previous version's files after an update
    wchar_t me[MAX_PATH]; GetModuleFileNameW(nullptr, me, MAX_PATH);
    // The paths go in as variables: written out, a % in a folder's name would be read as one.
    SetEnvironmentVariableW(L"SURREAL_EXE", me); SetEnvironmentVariableW(L"SURREAL_DIR", no_slash(g_app_dir).c_str());
    wstr exe = system_exe(L"cmd.exe"), cmd = L"cmd.exe /d /c ping 127.0.0.1 -n 4 >nul & del /f /q \"%SURREAL_EXE%\" & rmdir \"%SURREAL_DIR%\"";
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = {};
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    std::vector<wchar_t> cl(cmd.begin(), cmd.end()); cl.push_back(0);
    // CREATE_NO_WINDOW only: DETACHED_PROCESS cancels it and Windows then shows a console for ping.
    if (CreateProcessW(exe.c_str(), cl.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, parent_of(exe).c_str(), &si, &pi)) { CloseHandle(pi.hThread); CloseHandle(pi.hProcess); }
    wstr done = L"Surreal is removed.";
    if (reverted) done += fmt(L" Its settings were taken out of %d %s.", reverted, reverted == 1 ? L"game" : L"games");
    if (lived) done += fmt(L" The in-game check was removed from %d %s.", lived, lived == 1 ? L"game" : L"games");
    if (!kept.empty()) done += L"\n\nYour settings are kept in " + kept + L"." + note + (ieq(kept, default_backup()) ? L" A new copy of Surreal offers to restore them." : L" To restore them, open Settings backup in a new copy of Surreal.");
    if (!report.empty()) done += L"\n\nSome things couldn't be finished:" + report;
    if (keep_data) done += L"\n\nSurreal kept its Data folder, which has the originals: " + no_slash(g_data_dir) + L". To try again, put Surreal.exe back next to it and uninstall again.";
    if (interactive) td_message_box(owner, done.c_str(), L"Uninstall Surreal", MB_OK | MB_ICONINFORMATION);
    return 1;
}
void uninstall_flow() {
    if (run_uninstall(A.hwnd, 0, -1) && A.hwnd) DestroyWindow(A.hwnd);
}

// ---------------------------------------------------------------- updates
static void install_update(UpdateInfo info) {
    g_http_cancel = false;
    show_progress(L"Installing Surreal " + info.version, L"Surreal downloads it, checks it, backs up your settings and restarts.");
    std::thread([info] {
        wstr err;
        bool ok = update_install(info, err, [](const wstr& t, double f) {
            post_ui([t, f] { if (A.dlg && A.dlg->progress) { A.dlg->detail = t; A.dlg->frac = f; if (f >= 0.9) A.dlg->cancelable = false; } invalidate(); });
        });
        wstr e2;
        bool started = ok && update_start_new(e2);   // waits until the new version's window is up
        post_ui([ok, started, err, e2] {
            end_progress();
            if (!ok) { if (err != L"Canceled.") show_dialog(L"The update wasn't installed", err + L"\n\nSurreal " SURREAL_VERSION L" is unchanged.", { L"OK" }, 0, nullptr); return; }
            if (!started) { show_dialog(L"The update wasn't installed", e2, { L"OK" }, 0, nullptr); return; }
            if (A.hwnd) PostMessageW(A.hwnd, WM_CLOSE, 0, 0);   // saves the window position, then closes
        });
    }).detach();
}
static void update_checked(const UpdateCheck& r) {
    post_ui([r] {
        bool quiet = A.update_silent || A.dlg || A.busy;   // something else is on screen by now: the button still shows a newer version
        A.update_checking = A.update_silent = false;
        if (r.state != UpdateCheck::FAILED) A.update_known = r.state == UpdateCheck::NEWER ? r.info.version : wstr();
        invalidate();
        if (quiet) return;
        if (r.state == UpdateCheck::FAILED) { show_dialog(L"Couldn't check for updates", r.message, { L"OK" }, 0, nullptr); return; }
        if (r.state == UpdateCheck::UP_TO_DATE) { show_toast(L"You have the newest version."); return; }
        // Long notes are cut so the dialog stays on screen; the full notes are on GitHub.
        wstr notes = trim(r.info.notes);
        auto nl = split(replace_all(notes, L"\r", L""), L'\n');
        if (nl.size() > 12 || notes.size() > 900) {
            wstr cut; for (size_t i = 0; i < nl.size() && i < 12 && cut.size() < 900; ++i) cut += (i ? L"\n" : L"") + nl[i];
            notes = cut.substr(0, 900) + L"\n\x2026";
        }
        wstr bullets;
        for (auto& l : split(replace_all(notes, L"\r", L""), L'\n')) if (!trim(l).empty()) bullets += L"\n  \x2022 " + trim(l);
        show_dialog(L"Surreal " + r.info.version + L" is available",
            L"You have " SURREAL_VERSION L"." + (bullets.empty() ? wstr() : L"\n\nWhat's new:" + bullets) +
            (r.info.sha256.empty() ? wstr(L"\n\nSurreal downloads it, backs up your settings and restarts.")
                                   : wstr(L"\n\nSurreal downloads it, checks it, backs up your settings and restarts.")) +
            L" If anything goes wrong, you keep " SURREAL_VERSION L".",
            { L"Not now", L"Install update" }, 1, [r](int b) { if (b == 1) install_update(r.info); });
    });
}
void check_updates_flow() {
    if (A.busy) return;
    if (A.update_checking) { A.update_silent = false; invalidate(); return; }   // the one at startup still runs: now its result shows
    A.update_checking = true;
    g_http_cancel = false;   // left on by an earlier canceled download
    invalidate();
    std::thread([] { update_checked(update_check()); }).detach();
}
static void check_updates_at_startup() {
    if (!A.check_at_startup || A.update_checking || !update_check_due()) return;
    A.update_checking = A.update_silent = true;
    std::thread([] {
        SetThreadPriority(GetCurrentThread(), THREAD_MODE_BACKGROUND_BEGIN);
        update_checked(update_check(true));
    }).detach();
}
void set_check_at_startup(bool on) {
    A.check_at_startup = on;
    wstr v = on ? L"1" : L"0";
    ini_write(app_ini(), L"App", L"CheckAtStartup", &v);
    settings_changed();
}
// ---------------------------------------------------------------- window
// Layout is designed for a 1320 x 860 window at 100%. The whole UI scales with the window's width (dragging wider makes
// everything larger); height only shows more or less. Surreal always opens maximized. Restored, it has the
// default size for the text size, made smaller only when the screen is too small for it. A dragged size is never saved.
static const float DESIGN_W = 1320, DESIGN_H = 860, MIN_ZOOM = 0.5f, MAX_ZOOM = 4.f;
const int TEXT_STOPS[TEXT_STOP_COUNT] = { 70, 85, 100, 125, 150 };
int clamp_text_size(int v) { for (int t : TEXT_STOPS) if (t == v) return v; return v > 150 && v <= 200 ? 150 : 100; }
static RECT work_area(HWND h) {
    MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}
// The frame Windows adds around the client area at this DPI.
static SIZE frame_size(UINT dpi) {
    RECT r = { 0, 0, 100, 100 };
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, dpi);
    return SIZE{ r.right - r.left - 100, r.bottom - r.top - 100 };
}
// The window size for the text size on this work area: (zoom, outer width, outer height).
static void default_window(const RECT& wa, float dpi, int text_size, float& zoom, int& w, int& h) {
    SIZE f = frame_size((UINT)lroundf(dpi * 96));
    float fit = (float)(wa.right - wa.left - f.cx) / (DESIGN_W * dpi);
    zoom = std::max(MIN_ZOOM, std::min(text_size / 100.f, fit));
    w = (int)lroundf(DESIGN_W * dpi * zoom) + f.cx;
    h = std::min<int>((int)lroundf(DESIGN_H * dpi * zoom) + f.cy, wa.bottom - wa.top);
}
static void apply_zoom(float zoom);
// Maximized, 100% fills the screen's width (less on ultrawide screens, or too little would fit in the height). Above 100%
// it grows half as fast, so every size still fits.
static float maximized_zoom(float w, float h, int text_size) {
    float fill = std::min(w / DESIGN_W, h / 640.f);
    return fill * (text_size <= 100 ? text_size / 100.f : 1 + (text_size - 100) / 200.f);
}
static void fit_zoom(HWND h) {
    RECT rc; GetClientRect(h, &rc);
    float w = rc.right / A.dpi, hh = rc.bottom / A.dpi;
    if (w > 0) apply_zoom(std::max(MIN_ZOOM, std::min(MAX_ZOOM, IsZoomed(h) ? maximized_zoom(w, hh, A.text_size) : w / DESIGN_W)));
}
// Maximized, it stays that way, and this is the size it goes back to.
static void size_to_default(HWND h, bool keep_corner) {
    WINDOWPLACEMENT wpl = { sizeof(wpl) }; GetWindowPlacement(h, &wpl);
    MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
    int ox = mi.rcWork.left - mi.rcMonitor.left, oy = mi.rcWork.top - mi.rcMonitor.top;   // rcNormalPosition leaves the taskbar out
    RECT cur; GetWindowRect(h, &cur);
    if (IsZoomed(h)) { cur = wpl.rcNormalPosition; OffsetRect(&cur, ox, oy); }
    RECT wa = work_area(h);
    float z; int w, hh; default_window(wa, A.dpi, A.text_size, z, w, hh);
    int x = keep_corner ? cur.left : wa.left + (wa.right - wa.left - w) / 2, y = keep_corner ? cur.top : wa.top + (wa.bottom - wa.top - hh) / 2;
    x = std::max<int>(wa.left, std::min<int>(x, wa.right - w)); y = std::max<int>(wa.top, std::min<int>(y, wa.bottom - hh));
    if (IsZoomed(h)) {
        wpl.rcNormalPosition = RECT{ x - ox, y - oy, x - ox + w, y - oy + hh };
        SetWindowPlacement(h, &wpl);
        fit_zoom(h);
        return;
    }
    apply_zoom(z);
    SetWindowPos(h, nullptr, x, y, w, hh, SWP_NOZORDER | SWP_NOACTIVATE);
}
void set_text_size(int percent) {
    A.text_size = clamp_text_size(percent);
    wstr v = fmt(L"%d", A.text_size);
    ini_write(app_ini(), L"App", L"TextSize", &v);
    td_set_style(T.dark, A.text_size / 100.f);
    settings_changed();
    if (A.hwnd && !A.shot) size_to_default(A.hwnd, true);
    invalidate();
}
void reset_window() { ShowWindow(A.hwnd, SW_RESTORE); size_to_default(A.hwnd, true); invalidate(); }
static void create_rt() {
    if (g_rt) return;
    RECT rc; GetClientRect(A.hwnd, &rc);
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96 * A.scale, 96 * A.scale);
    g_d2d->CreateHwndRenderTarget(p, D2D1::HwndRenderTargetProperties(A.hwnd, D2D1::SizeU(rc.right, rc.bottom)), &g_rt);
    if (g_rt) g_rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
}
static void place_edit(HWND e, const R& r) {
    if (!e) return;
    bool show = r.w > 0 && !A.dlg && !A.presets_open && A.tab_menu.strip < 0;
    if (show) {
        int x = (int)lroundf(r.x * A.scale), y = (int)lroundf(r.y * A.scale), w = (int)lroundf(r.w * A.scale), h = (int)lroundf(r.h * A.scale);
        RECT cur; GetWindowRect(e, &cur); MapWindowPoints(nullptr, A.hwnd, (POINT*)&cur, 2);
        if (cur.left != x || cur.top != y || cur.right - cur.left != w || cur.bottom - cur.top != h) {
            SetWindowPos(e, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE);
            InvalidateRect(e, nullptr, TRUE);   // redraw the placeholder at the new place
        }
        if (!IsWindowVisible(e)) { ShowWindow(e, SW_SHOWNA); invalidate(); }
    } else if (IsWindowVisible(e)) { if (GetFocus() == e) SetFocus(A.hwnd); ShowWindow(e, SW_HIDE); invalidate(); }
}
static void paint() {
    create_rt();
    if (!g_rt) return;
    RECT rc; GetClientRect(A.hwnd, &rc);
    ui.rt = g_rt;
    ui.W = rc.right / A.scale; ui.H = rc.bottom / A.scale;
    g_rt->BeginDraw();
    draw_app();
    HRESULT hr = g_rt->EndDraw();
    if (hr == (HRESULT)D2DERR_RECREATE_TARGET) { g_rt->Release(); g_rt = nullptr; bitmaps_reset(); invalidate(); }
    // Boxes sit 8 px left of where the text starts: their own 8 px inner margin brings it back in line.
    place_edit(A.ed_search, A.r_search.w > 0 ? R(A.r_search.x + 28, A.r_search.y + 6, A.r_search.w - 30, 20) : R());
    place_edit(A.ed_custom, A.r_custom.w > 0 ? R(A.r_custom.x - 8, A.r_custom.y, A.r_custom.w + 16, A.r_custom.h) : R());
    place_edit(A.ed_args, A.r_args.w > 0 ? R(A.r_args.x - 6, A.r_args.y - 1, A.r_args.w + 12, 18) : R());
    if (!ui.deferred.empty()) PostMessageW(A.hwnd, WM_APP_DEFER, 0, 0);
}
static void make_fonts() {
    if (g_font_ui) DeleteObject(g_font_ui);
    if (g_font_mono) DeleteObject(g_font_mono);
    g_font_ui = CreateFontW(-(int)lroundf(14 * A.scale), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI Variable Text");
    g_font_mono = CreateFontW(-(int)lroundf(13 * A.scale), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Cascadia Mono");
    for (HWND e : { A.ed_search, A.ed_args }) if (e) SendMessageW(e, WM_SETFONT, (WPARAM)g_font_ui, TRUE);
    int pad = (int)lroundf(8 * A.scale);
    for (HWND e : { A.ed_search, A.ed_args, A.ed_custom }) if (e) SendMessageW(e, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(pad, pad));
    if (A.ed_custom) SendMessageW(A.ed_custom, WM_SETFONT, (WPARAM)g_font_mono, TRUE);
    if (A.ed_args) SendMessageW(A.ed_args, WM_SETFONT, (WPARAM)g_font_mono, TRUE);
}
static void apply_zoom(float zoom) {
    if (std::fabs(zoom - A.zoom) < 0.0005f && std::fabs(A.scale - A.dpi * zoom) < 0.0005f) return;
    A.zoom = zoom; A.scale = A.dpi * zoom;
    if (g_rt) g_rt->SetDpi(96 * A.scale, 96 * A.scale);
    static float font_zoom = 1;   // small fonts follow the zoom only below 0.9, in half-DIP steps
    float need = zoom < 0.9f ? std::ceil(20.f / zoom) / 2.f : 0.f;
    if (need != font_zoom) { font_zoom = need; fonts_create(zoom); }
    make_fonts();
    A.tip.clear();
}
// Placeholders in text boxes: drawn by Surreal in its muted text color, because Windows' own placeholder gray is too
// faint on a dark field. Shown while the box is empty and not focused. Text has 8 px padding left and right.
static LRESULT CALLBACK placeholder_proc(HWND e, UINT m, WPARAM wp, LPARAM lp, UINT_PTR, DWORD_PTR ref) {
    LRESULT r = DefSubclassProc(e, m, wp, lp);
    if (m == WM_PAINT && GetWindowTextLengthW(e) == 0 && GetFocus() != e) {
        HDC dc = GetDC(e);
        RECT rc; GetClientRect(e, &rc);
        DWORD mg = (DWORD)SendMessageW(e, EM_GETMARGINS, 0, 0);
        rc.left += LOWORD(mg); rc.right -= HIWORD(mg);
        HGDIOBJ old = SelectObject(dc, (HFONT)SendMessageW(e, WM_GETFONT, 0, 0));
        SetBkMode(dc, TRANSPARENT); SetTextColor(dc, cref(T.text3));
        const wchar_t* text = (const wchar_t*)ref;
        DrawTextW(dc, text, -1, &rc, DT_LEFT | DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX);
        SelectObject(dc, old); ReleaseDC(e, dc);
    }
    if (m == WM_SETFOCUS || m == WM_KILLFOCUS) InvalidateRect(e, nullptr, TRUE);
    return r;
}
static void set_placeholder(HWND e, const wchar_t* text) {
    if (!e) return;
    SetWindowSubclass(e, placeholder_proc, 1, (DWORD_PTR)text);
}
static wstr edit_text(HWND e) { int n = GetWindowTextLengthW(e); wstr s(n, 0); if (n) GetWindowTextW(e, &s[0], n + 1); return s; }
static LRESULT CALLBACK wnd(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_CREATE: {
        A.hwnd = h;
        A.ed_search = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_SEARCH, nullptr, nullptr);
        A.ed_custom = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN | WS_VSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_CUSTOM, nullptr, nullptr);
        A.ed_args = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, h, (HMENU)IDC_ARGS, nullptr, nullptr);
        set_placeholder(A.ed_search, L"Search games");
        set_placeholder(A.ed_args, L"-dx12");
        SendMessageW(A.ed_custom, EM_SETLIMITTEXT, 200000, 0);
        make_fonts();
        apply_theme_pref();
        SetTimer(h, TM_TICK, 1500, nullptr);
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(wp) != WA_INACTIVE) { find_tools(); A.dlssx_stale = true; } break;   // back from DLSSX, for example
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT ps; BeginPaint(h, &ps); EndPaint(h, &ps); paint(); return 0; }
    case WM_SIZE:
        if (wp != SIZE_MINIMIZED && LOWORD(lp) > 0)
            fit_zoom(h);
        if (g_rt) g_rt->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
        invalidate(); return 0;
    case WM_GETMINMAXINFO: {
        auto* mm = (MINMAXINFO*)lp; SIZE f = frame_size((UINT)lroundf(A.dpi * 96));
        mm->ptMinTrackSize.x = (LONG)(DESIGN_W * MIN_ZOOM * A.dpi) + f.cx; mm->ptMinTrackSize.y = (LONG)(400 * MIN_ZOOM * A.dpi) + f.cy; return 0;
    }
    case WM_NCHITTEST: {   // the resize grip in the bottom-right corner
        LRESULT r = DefWindowProcW(h, m, wp, lp);
        if (r == HTCLIENT && !IsZoomed(h)) {
            POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(h, &p);
            RECT rc; GetClientRect(h, &rc);
            int g = (int)lroundf(GRIP * A.scale);
            if (p.x >= rc.right - g && p.y >= rc.bottom - g) return HTBOTTOMRIGHT;
        }
        return r;
    }
    case WM_DPICHANGED: {
        A.dpi = HIWORD(wp) / 96.f;
        A.scale = A.dpi * A.zoom;
        if (g_rt) { g_rt->Release(); g_rt = nullptr; bitmaps_reset(); }
        RECT* r = (RECT*)lp;
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
        fit_zoom(h);
        make_fonts();
        invalidate();
        return 0;
    }
    case WM_MOUSEMOVE: {
        float x = GET_X_LPARAM(lp) / A.scale, y = GET_Y_LPARAM(lp) / A.scale;
        TRACKMOUSEEVENT t = { sizeof(t), TME_LEAVE, h, 0 }; TrackMouseEvent(&t);
        int before = ui.top_hit(ui.mx, ui.my), tip_before = ui.tip_at(ui.mx, ui.my);
        ui.mx = x; ui.my = y;
        if (ui.top_hit(x, y) != before || ui.tip_at(x, y) != tip_before || ui.mouse_down) invalidate();
        return 0;
    }
    case WM_MOUSELEAVE: ui.mx = ui.my = -1; invalidate(); return 0;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        SetCapture(h); SetFocus(h);
        ui.mx = GET_X_LPARAM(lp) / A.scale; ui.my = GET_Y_LPARAM(lp) / A.scale;
        ui.mouse_down = true; ui.pressed = ui.top_hit(ui.mx, ui.my); ui.press_x = ui.mx; ui.press_y = ui.my;
        invalidate(); return 0;
    case WM_LBUTTONUP:
        ui.mx = GET_X_LPARAM(lp) / A.scale; ui.my = GET_Y_LPARAM(lp) / A.scale;
        if (ui.mouse_down && ui.pressed && ui.top_hit(ui.mx, ui.my) == ui.pressed) ui.clicked = ui.pressed;
        ui.mouse_down = false; ui.pressed = 0;
        ReleaseCapture();
        invalidate(); return 0;
    case WM_CAPTURECHANGED:   // the button came up somewhere else: nothing is pressed or dropped
        if (ui.mouse_down) { ui.mouse_down = false; ui.pressed = 0; A.drag = TabDrag(); invalidate(); }
        return 0;
    case WM_RBUTTONUP:
        SetFocus(h);   // so Esc closes the menu
        ui.mx = GET_X_LPARAM(lp) / A.scale; ui.my = GET_Y_LPARAM(lp) / A.scale;
        if (!ui.mouse_down) ui.rclicked = ui.top_hit(ui.mx, ui.my);
        invalidate(); return 0;
    case WM_MOUSEWHEEL: {
        POINT p = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) }; ScreenToClient(h, &p);
        ui.mx = p.x / A.scale; ui.my = p.y / A.scale;
        ui.wheel += GET_WHEEL_DELTA_WPARAM(wp) / 120.f * 72.f;
        invalidate(); return 0;
    }
    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT && (HWND)wp == h) { SetCursor(LoadCursorW(nullptr, ui.cursor_hand ? IDC_HAND : IDC_ARROW)); return TRUE; }
        break;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE && A.dlg && !A.dlg->progress) { auto cb = A.dlg->done; A.dlg.reset(); if (cb) cb(-1); invalidate(); return 0; }
        if (wp == VK_ESCAPE && !A.dlg) { if (A.drag.on) ui.pressed = 0; A.drag = TabDrag(); A.tab_menu = TabMenu(); A.presets_open = false; invalidate(); return 0; }
        if (wp == VK_RETURN && A.dlg && !A.dlg->progress && A.dlg->primary >= 0) { int k = A.dlg->primary; auto cb = A.dlg->done; A.dlg.reset(); if (cb) cb(k); invalidate(); return 0; }
        if (wp == 'F' && (GetKeyState(VK_CONTROL) & 0x8000)) { SetFocus(A.ed_search); return 0; }
        break;
    case WM_COMMAND:
        if (HIWORD(wp) == EN_CHANGE && !g_setting_text) {
            HWND e = (HWND)lp;
            if (e == A.ed_search) { A.search = edit_text(e); A.side_scroll = 0; invalidate(); }
            else if (G()) {
                if (e == A.ed_custom) A.s.custom = replace_all(edit_text(e), L"\r\n", L"\n");
                else A.s.launch_args = trim(edit_text(e));
                g_typed = G()->id; SetTimer(h, TM_SAVE, 400, nullptr);
            }
        }
        if (HIWORD(wp) == EN_KILLFOCUS) save_typed();
        if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) invalidate();
        return 0;
    case WM_CTLCOLOREDIT: {
        HDC dc = (HDC)wp;
        SetTextColor(dc, cref(T.text)); SetBkColor(dc, cref(T.surf2));
        return (LRESULT)g_br_surf2;
    }
    case WM_TIMER:
        if (wp == TM_TICK) tick();
        else if (wp == TM_SAVE) save_typed();
        else if (wp == TM_UPDATE) { KillTimer(h, wp); check_updates_at_startup(); }
        else { if (wp != TM_FRAMES || (!A.scanning && !A.busy)) KillTimer(h, wp); invalidate(); }
        return 0;
    case WM_APP_RUN: { auto* f = (std::function<void()>*)lp; (*f)(); delete f; return 0; }
    case WM_APP_DEFER: {
        auto d = std::move(ui.deferred); ui.deferred.clear();
        for (auto& f : d) f();
        invalidate();
        return 0;
    }
    case WM_CLOSE:
        if (A.busy) return 0;
        if (g_starting) return 0;
        if (A.hdr_busy) { g_close_after_hdr = true; return 0; }
        save_typed();
        if (wstr exe = hdr_waiting_for(); !exe.empty() && !hdr_game_starting() && !find_process(exe)) hdr_put_back();
        { WINDOWPLACEMENT wpl = { sizeof(wpl) }; GetWindowPlacement(h, &wpl);   // where it was, not its size
          // rcNormalPosition is in work-area coordinates: add the taskbar's offset to get screen coordinates.
          MONITORINFO mi = { sizeof(mi) }; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
          wstr v = fmt(L"%d %d", wpl.rcNormalPosition.left + mi.rcWork.left - mi.rcMonitor.left, wpl.rcNormalPosition.top + mi.rcWork.top - mi.rcMonitor.top);
          if (is_dir(g_data_dir)) ini_write(app_ini(), L"App", L"Window", &v); }
        DestroyWindow(h); return 0;
    case WM_DESTROY: if (g_rt) g_rt->Release(); g_rt = nullptr; PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, wp, lp);
}

// ---------------------------------------------------------------- command line (tests and scripting)
static FILE* g_out = nullptr;
static void out(const wstr& s) { str u = narrow(s) + "\n"; if (g_out) { fputs(u.c_str(), g_out); fflush(g_out); } else { DWORD w; WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), u.data(), (DWORD)u.size(), &w, nullptr); } }
static int find_game(const wstr& key) {
    for (int i = 0; i < (int)A.games.size(); ++i) if (A.games[i].id == key || ieq(A.games[i].name, key)) return i;
    int n = _wtoi(key.c_str());
    if (!key.empty() && iswdigit(key[0]) && n >= 0 && n < (int)A.games.size()) return n;
    return -1;
}
static wstr tri_s(int t) { return t == T_YES ? L"yes" : t == T_NO ? L"no" : L"unknown"; }
// A dialog or pop-up by name, for the pictures and the layout test.
static void open_dialog(const wstr& dialog) {
    if (dialog == L"firstrun") open_settings_backup_choice(true);
    else if (dialog == L"confirm") restore_game_flow();
    else if (dialog == L"switch") { A.mys.matches = true; mysetup_switch_flow(0); }   // as if the files were edited after the game was selected
    else if (dialog == L"progress") { show_progress(L"Turning on in-game check", L"Surreal downloads a free helper (UE4SS) into the game folder once."); A.dlg->frac = 0.42; A.dlg->detail = L"Downloading helper  \x00B7  3.7 of 8.8 MB"; }
    else if (dialog == L"apply") do_apply(false);   // what Apply asks first
    else if (dialog == L"presets") A.presets_open = true;
    else if (dialog == L"tabmenu") A.tab_menu = { STRIP_TABS, 1, 420, 190 };
    else if (dialog == L"cfg") cfg_steps_dialog();
    else if (dialog == L"question") show_dialog(L"How did the game look?", L"With the proof test on, the game should have looked very blurry (25% resolution).", { L"Ask me later", L"It looked normal", L"It looked blurry" }, 2, nullptr);
    else if (dialog == L"credits") A.credits_open = true;
    else if (dialog == L"toast") show_toast(L"Applied 27 settings. They take effect next time the game starts.");
}
static int shot(const wstr& path, int game, int tab, int w, int h, float scale, bool settings, const wstr& dialog, float scroll) {
    A.shot = true;
    if (game >= 0) select_game(game); else A.sel = -1;
    A.tab = tab; A.settings_open = settings;
    if (tab == TAB_UPSCALER && game >= 0 && !A.dlssx.empty()) A.dlssx_now = dlssx_look(A.dlssx, *G());
    open_dialog(dialog);
    IWICBitmap* bmp = nullptr;
    UINT pw = (UINT)(w * scale), ph = (UINT)(h * scale);
    if (FAILED(g_wic->CreateBitmap(pw, ph, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp))) return 2;
    ID2D1RenderTarget* rt = nullptr;
    D2D1_RENDER_TARGET_PROPERTIES p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96 * scale, 96 * scale);
    if (FAILED(g_d2d->CreateWicBitmapRenderTarget(bmp, p, &rt))) return 3;
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    ui.rt = rt; ui.W = (float)w; ui.H = (float)h;
    for (int pass = 0; pass < 3; ++pass) {       // a few passes so measured heights and scroll limits settle
        if (pass == 2) A.body_scroll = scroll;
        rt->BeginDraw(); draw_app(); rt->EndDraw();
        ui.deferred.clear();
    }
    bool ok = save_png(bmp, path);
    rt->Release(); bmp->Release();
    out(ok ? L"shot " + path : L"shot failed");
    if (A.dlg) out(L"dialog " + A.dlg->title + L"|" + replace_all(A.dlg->body, L"\n", L" "));
    for (auto& t : A.spots) out(L"spot " + t.first + fmt(L" %.1f %.1f", t.second.cx(), t.second.cy()));
    out(L"update " + A.update_label + fmt(L"|%.1f %.1f %.1f %.1f of %.0f %.0f", A.r_update.x, A.r_update.y, A.r_update.r(), A.r_update.b(), ui.W, ui.H));
    if (settings) out(fmt(L"startup %.1f %.1f %.1f %.1f %d", A.r_startup.x, A.r_startup.y, A.r_startup.r(), A.r_startup.b(), A.check_at_startup));
    if (settings) out(fmt(L"slider %.1f %.1f %.1f", A.r_slider.x, A.r_slider.r(), A.r_slider.y));
    out(fmt(L"settingsbtn %.1f %.1f", A.r_settings_btn.cx(), A.r_settings_btn.cy()));
    if (settings) out(fmt(L"kofi %d %d %d %d of %d", (int)A.r_kofi.x, (int)A.r_kofi.y, (int)A.r_kofi.w, (int)A.r_kofi.h, (int)ui.W));
    return ok ? 0 : 4;
}
// --layout: where everything is on every tab, in Settings and in the dialogs, for tests/test_layout.py. One game, or all of them.
static int layout(int game, int size) {   // size: one of SIZES, or -1 for all
    struct Size { int w, h; float zoom; };
    // Maximized at 70%, 100% and 150% text (150% is the narrowest), and a window of its own at 70%, where small text is raised.
    static const Size SIZES[] = { { 1886, 1060, 1 }, { 1320, 742, 1 }, { 1056, 594, 1 }, { 1320, 860, 0.7f } };
    A.shot = true; ui.marking = true;
    IWICBitmap* bmp = nullptr; ID2D1RenderTarget* rt = nullptr;
    if (FAILED(g_wic->CreateBitmap(8, 8, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bmp))) return 2;
    if (FAILED(g_d2d->CreateWicBitmapRenderTarget(bmp, D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &rt))) return 3;
    ui.rt = rt;
    for (auto& z : SIZES) {
        if (size >= 0 && &z != SIZES + size) continue;
        fonts_create(z.zoom < 0.9f ? z.zoom : 0);
        ui.W = (float)z.w; ui.H = (float)z.h;
        auto page = [&](const wstr& name) {
            A.body_scroll = 0;
            for (int pass = 0; pass < 3; ++pass) { rt->BeginDraw(); draw_app(); rt->EndDraw(); ui.deferred.clear(); }
            out(fmt(L"page %s|%d|%d|%.1f", name.c_str(), z.w, z.h, z.zoom));
            for (auto& m : ui.marks) out(widen(m.kind) + fmt(L"|%d|%d|%.1f|%.1f|%.1f|%.1f|%d|", m.layer, m.page, m.r.x, m.r.y, m.r.w, m.r.h, m.lines) + replace_all(m.text, L"\n", L" / "));
            A.dlg.reset(); A.presets_open = A.credits_open = false; A.toast.clear();
        };
        for (int i = 0; i < (int)A.games.size(); ++i) {
            if (game >= 0 && i != game) continue;
            if (A.sel != i) select_game(i);
            if (!A.dlssx.empty()) A.dlssx_now = dlssx_look(A.dlssx, *G());
            A.settings_open = false;
            for (int t = TAB_OVERVIEW; t <= TAB_IMPROVE; ++t) if (tab_shown(t)) { A.tab = t; page(A.games[i].name + fmt(L" tab %d", t)); }
        }
        A.tab = TAB_TOOLS;
        for (const wchar_t* d : { L"firstrun", L"confirm", L"progress", L"presets", L"cfg", L"toast", L"switch", L"question" }) { open_dialog(d); page(wstr(L"dialog ") + d); }
        A.settings_open = true;
        page(L"Settings");
        open_dialog(L"credits"); page(L"Settings credits");
    }
    return 0;
}
static int cli(int argc, wchar_t** argv) {
    auto arg = [&](const wchar_t* name, const wchar_t* def = L"") -> wstr { for (int i = 1; i + 1 < argc; ++i) if (!wcscmp(argv[i], name)) return argv[i + 1]; return def; };
    auto flag = [&](const wchar_t* name) { for (int i = 1; i < argc; ++i) if (!wcscmp(argv[i], name)) return true; return false; };
    wstr o = arg(L"--out");
    if (!o.empty()) g_out = _wfopen(o.c_str(), L"wb");
    A.theme_pref = arg(L"--theme", A.theme_pref.c_str());
    apply_theme_pref();
    if (flag(L"--uninstall-silent")) {
        int r = run_uninstall(nullptr, arg(L"--uninstall-silent") == L"delete" ? 2 : 1, arg(L"--revert", L"1") == L"1" ? 1 : 0);
        out(r ? L"uninstalled" : L"uninstall canceled");
        return r ? 0 : 1;
    }
    wstr add = arg(L"--add");
    if (!add.empty()) {
        Game g; wstr why;
        if (!game_from_path(add, g, why)) { out(L"error " + why); return 1; }
        ini_write(app_ini(), L"ManualGames", g.id, &add);
        wstr nm = arg(L"--name");
        if (!nm.empty()) ini_write(app_ini(), L"ManualNames", g.id, &nm);
        out(L"added " + g.id + L" " + g.name + L" " + (g.unreal() ? g.ver_text() + L" " + g.ver_source : g.engine_name()));
        if (!flag(L"--list") && arg(L"--apply").empty() && arg(L"--shot").empty() && arg(L"--entries").empty()) return 0;
    }
    A.games = scan_games(nullptr);
    A.status.assign(A.games.size(), 0);
    for (int i = 0; i < (int)A.games.size(); ++i) update_status(i);
    if (flag(L"--list")) {
        for (auto& g : A.games)
            out(g.id + L"|" + g.name + L"|" + g.ver_text() + (g.ver_guessed ? L"~" : L"") + L"|" + g.ver_source + L"|" + g.platform + L"|" + g.config_dir + L"|" + (g.config_confirmed ? L"confirmed" : L"default") + L"|" + (g.anticheat.empty() ? L"-" : g.anticheat) + L"|" + g.exe
                + L"|" + engine_label(g.engine) + L"|" + g.eng_text + fmt(L"|%d|", g.eng_ver) + (g.il2cpp ? L"il2cpp" : L"-") + L"|" + g.store_text());
        return 0;
    }
    auto game_arg = [&](const wchar_t* name) { int i = find_game(arg(name)); if (i < 0) out(L"error no game " + arg(name)); return i; };
    auto prep = [&](int i) {
        select_game(i);
        wstr p = arg(L"--profile");
        if (!p.empty()) { A.s.profile = _wtoi(p.c_str()); A.s.pick.clear(); }
        for (auto& kv : split(arg(L"--pick"), L',')) { auto q = split(kv, L'='); if (q.size() == 2) A.s.pick[narrow(q[0])] = _wtoi(q[1].c_str()); }
        if (wstr to = arg(L"--switch-profile"); !to.empty()) set_profile(_wtoi(to.c_str()));   // as in the window: keeps the upscaler
        if (flag(L"--discard")) discard_changes();
        if (auto q = split(arg(L"--set-pick"), L'='); q.size() == 2) if (int t = tweak_index(narrow(q[0]).c_str()); t >= 0) set_pick(TWEAKS[t], _wtoi(q[1].c_str()));   // as a click does
        wstr lv = arg(L"--live"); if (!lv.empty()) A.s.live = lv == L"1";
        wstr cu = arg(L"--custom"); if (!cu.empty()) A.s.custom = replace_all(cu, L"\\n", L"\n");
        wstr dp = arg(L"--dp"); if (!dp.empty()) A.s.device_profile = dp == L"1";
        wstr lk = arg(L"--lock"); if (!lk.empty()) A.s.lock_file = lk == L"1";
        save_selection(*G(), A.s);
        refresh_derived();
    };
    wstr caps = arg(L"--caps");
    if (!caps.empty()) {
        int i = game_arg(L"--game"); if (i < 0) return 1;
        Caps c = load_caps(A.games[i]);
        for (auto& kv : split(caps, L',')) {
            auto p = split(kv, L'='); if (p.size() != 2) continue;
            int v = p[1] == L"1" ? T_YES : p[1] == L"0" ? T_NO : T_UNKNOWN;
            if (p[0] == L"rt") c.rt = v; else if (p[0] == L"lumen") c.lumen_gi = c.lumen_refl = v; else if (p[0] == L"hwlumen") c.hw_lumen = v;
            else if (p[0] == L"nanite") c.nanite = v; else if (p[0] == L"vsm") c.vsm = v;
        }
        c.source = L"test"; c.when = now_ft();
        save_caps(A.games[i], c);
        out(L"caps set");
        if (arg(L"--shot").empty()) return 0;
    }
    if (!arg(L"--entries").empty()) {
        int i = game_arg(L"--entries"); if (i < 0) return 1;
        prep(i);
        for (auto& e : A.entries) out(e.file + L"|" + e.section + L"|" + e.key + L"=" + e.value + L"|" + widen(e.tweak) + (e.startup ? L"|startup" : L""));
        if (!A.entry_errors.empty()) out(L"errors " + A.entry_errors);
        out(fmt(L"count %d pending %d profile %d live=%d", (int)A.entries.size(), pending_count(), detect_profile(A.s, *G(), A.caps), A.s.live));
        return 0;
    }
    if (!arg(L"--apply").empty()) {
        int i = game_arg(L"--apply"); if (i < 0) return 1;
        prep(i);
        bool live_added = false;
        if (A.s.live && !live_state(*G()).installed && live_allowed(*G())) {
            wstr e;
            live_added = live_install(*G(), A.s, A.entries, nullptr, e);
            out(live_added ? L"live installed" : L"live error " + e);
        }
        ApplyResult r = apply_now(*G(), live_added);
        out(r.ok ? L"applied " + fmt(L"%d", r.count) + (r.error.empty() ? L"" : L" note " + r.error) : L"error " + r.error);
        for (auto& f : r.files) out(L"file " + f);
        out(fmt(L"pending %d", pending_count()));
        return r.ok ? 0 : 1;
    }
    if (!arg(L"--restore").empty()) {
        int i = game_arg(L"--restore"); if (i < 0) return 1;
        ApplyResult r = restore_game(A.games[i]);
        out(r.ok ? L"restored" + (r.error.empty() ? L"" : L" note " + r.error) : L"error " + r.error);
        return r.ok ? 0 : 1;
    }
    if (!arg(L"--my-save").empty()) {   // My setup from the command line (tests)
        int i = game_arg(L"--my-save"); if (i < 0) return 1;
        select_game(i);
        int n = 0; wstr e;
        bool ok = mysetup_save(A.games[i], n, e);
        out(ok ? fmt(L"saved %d", n) : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--my-use").empty()) {
        int i = game_arg(L"--my-use"); if (i < 0) return 1;
        select_game(i);
        bool ok = mysetup_switch_now(_wtoi(arg(L"--to", L"1").c_str()), true);
        out(ok ? L"switched" : L"error " + g_my_err);
        return ok ? 0 : 1;
    }
    if (!arg(L"--my-state").empty()) {
        int i = game_arg(L"--my-state"); if (i < 0) return 1;
        select_game(i);
        for (auto& r : A.cmp) out(fmt(L"row %d|", r.kind) + r.file + L"|" + r.section + L"|" + r.key + L"|" + r.mine + L"|" + r.rec + L"|" + r.title + (mysetup_added(r) ? L"|added" : L""));
        out(fmt(L"state have=%d surreal=%d off=%d matches=%d lines=%d now=%d profile=%d", A.my.have, A.mys.surreal, A.mys.mine_off, A.mys.matches, (int)A.my.lines.size(), A.my_now, A.s.profile));
        return 0;
    }
    if (!arg(L"--my-add").empty()) {   // --my-add <game> --key <key> [--remove]: that row's value into Advanced lines, or out of them
        int i = game_arg(L"--my-add"); if (i < 0) return 1;
        select_game(i);
        wstr k = arg(L"--key"); std::vector<CmpRow> v;
        for (auto& r : A.cmp) if (ieq(r.key, k) || k == L"*") v.push_back(r);
        if (flag(L"--remove")) for (auto& r : v) mysetup_remove(r); else mysetup_add(v);
        out(L"custom " + replace_all(A.my_target.custom, L"\r\n", L"\\n"));
        return 0;
    }
    if (flag(L"--update-check") || flag(L"--update-install")) {   // the update check and install, without the window
        UpdateCheck r = update_check();
        if (r.state == UpdateCheck::FAILED) { out(L"error " + r.message); return 1; }
        if (r.state == UpdateCheck::UP_TO_DATE) { out(L"uptodate " + r.info.version); return 0; }
        if (!flag(L"--update-install")) { out(L"newer " + r.info.version + L" " + r.info.zip + L" " + r.info.sha256 + L"|" + r.info.notes); return 0; }
        wstr e;
        if (!update_install(r.info, e, nullptr)) { out(L"error " + e); return 1; }
        out(L"installed " + r.info.version);
        if (flag(L"--restart")) { wstr e2; if (!update_start_new(e2)) { out(L"error " + e2); return 1; } out(L"restarted"); }
        return 0;
    }
    if (!arg(L"--restore-backup").empty()) {   // --restore-backup <id> [--stamp <folder>]: newest backup by default
        int i = game_arg(L"--restore-backup"); if (i < 0) return 1;
        auto bks = list_backups(A.games[i]);
        wstr st = arg(L"--stamp", bks.empty() ? L"" : bks[0].c_str());
        select_game(i);
        wstr e; bool ok = !st.empty() && put_back_backup(st, e);
        out(ok ? L"backup restored " + st : L"error " + (st.empty() ? wstr(L"no backups") : e));
        return ok ? 0 : 1;
    }
    if (!arg(L"--backup-to").empty() || !arg(L"--restore-from").empty()) {   // Settings backup, as if that folder was picked
        wstr note, e, d = backup_dir_in(arg(L"--backup-to"));
        bool ok = arg(L"--backup-to").empty() ? restore_from(arg(L"--restore-from"), e) : set_backup(d, note, e);
        out(ok ? L"done " + d + note : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--find-config").empty()) {   // --find-config <id> --selected <id>: "Start and find it" for one game with another one selected
        int i = game_arg(L"--find-config"), j = game_arg(L"--selected"); if (i < 0 || j < 0) return 1;
        select_game(j);
        g_watch_id = A.games[i].id; g_watch_started = GetTickCount64(); A.watch_since = now_ft() - 600000000ULL;   // files from the last minute
        config_found(find_config_written_since(A.games[i], A.watch_since));
        out(L"folder " + A.games[i].config_dir + L"|" + A.games[j].config_dir);
        return 0;
    }
    if (!arg(L"--proof").empty()) {
        int i = game_arg(L"--game"); if (i < 0) return 1;
        wstr e; bool ok = proof_test(A.games[i], arg(L"--proof") == L"on", e);
        out(ok ? L"proof " + arg(L"--proof") : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--report").empty()) {
        int i = game_arg(L"--report"); if (i < 0) return 1;
        select_game(i);
        const Report& r = A.report;
        out(L"report " + (r.have ? r.source : wstr(L"none")) + fmt(L" confirmed %d overridden %d absent %d unchecked %d intact %d", r.confirmed, r.overridden, r.absent, r.unchecked, r.ini_intact ? 1 : 0));
        for (auto& row : r.rows) out(row.name + L"|" + row.wanted + L"|" + row.got + fmt(L"|%d|", row.stat) + row.note);
        out(L"caps rt=" + tri_s(A.caps.rt) + L" lumen=" + tri_s(A.caps.lumen_gi) + L" hwlumen=" + tri_s(A.caps.hw_lumen) + L" nanite=" + tri_s(A.caps.nanite) + L" readback=" + tri_s(A.caps.readback) + L" source=" + A.caps.source);
        out(fmt(L"pending %d status %d", pending_count(), A.status[i]));
        out(L"helper " + A.live_err);
        return 0;
    }
    if (!arg(L"--engine").empty()) {   // --engine <id>: what Surreal found for a non-Unreal game
        int i = game_arg(L"--engine"); if (i < 0) return 1;
        select_game(i);
        Game& g = A.games[i];
        out(L"engine " + g.engine_name() + L"|" + engine_label(g.engine) + fmt(L"|%d", g.eng_ver));
        out(L"args " + play_args(g));
        out(L"uri " + launch_uri(g, play_args(g)));
        for (const wchar_t* f : { L"Boot", L"UserCfg", L"Ishimura" }) { wstr p = other_file_path(g, f); if (!p.empty()) out(wstr(L"path ") + f + L" " + p); }
        out(L"ishimura " + wstr(A.ish.installed ? L"1" : L"0") + L"|" + A.ish.loader + fmt(L"|%d|%d", A.ish.hitches, A.ish.ran ? 1 : 0));
        out(L"unitylog " + wstr(A.ulog.have ? L"1" : L"0") + L"|" + A.ulog.version + L"|" + A.ulog.api + L"|" + A.ulog.jobs + L"|");
        out(L"re " + wstr(A.reframework ? L"1" : L"0") + L"|" + A.shader_cache + L"|" + (A.shader_saved ? L"1" : L"0"));
        out(fmt(L"tabs %d %d %d %d %d", tab_count_for(g, 0), tab_count_for(g, 1), tab_count_for(g, 2), tab_count_for(g, 3), tab_count_for(g, 4)));
        out(fmt(L"hz %d intact %d changes %d", refresh_rate(), ini_block_intact(g) ? 1 : 0, has_surreal_blocks(g) ? 1 : 0));
        return 0;
    }
    if (!arg(L"--ishimura-switch").empty()) {
        int i = game_arg(L"--ishimura-switch"); if (i < 0) return 1;
        wstr e; bool ok = ishimura_switch_loader(A.games[i], e);
        out(ok ? L"switched " + ishimura_state(A.games[i]).loader : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--rebuild-cache").empty()) {
        int i = game_arg(L"--rebuild-cache"); if (i < 0) return 1;
        select_game(i);
        if (arg(L"--undo") == L"1") { restore_cache_flow(); out(is_file(A.shader_cache) ? L"cache restored" : L"error not restored"); return 0; }
        wstr e; bool ok = re_rebuild_shader_cache(A.games[i], e);
        out(ok ? L"cache moved" : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--analyze").empty()) {   // --analyze <PresentMon csv> --exe <name> [--skip seconds] [--game <id> --label <text>: saves the run]
        Run r; wstr e;
        if (!analyze_frames(arg(L"--analyze"), arg(L"--exe"), _wtof(arg(L"--skip", L"0").c_str()), r, e)) { out(L"error " + e); return 1; }
        out(fmt(L"frames %d seconds %.1f avg %.1f low1 %.1f low01 %.1f stutters %d freezes %d pct %.2f worst %.1f", r.frames, r.seconds, r.avg_fps, r.low1, r.low01, r.stutters, r.freezes, r.stutter_pct, r.worst_ms));
        int i = arg(L"--game").empty() ? -1 : find_game(arg(L"--game"));
        if (i >= 0) {
            r.when = now_ft(); r.label = arg(L"--label", L"test");
            save_run(A.games[i], r);
            auto runs = load_runs(A.games[i]);
            out(fmt(L"runs %d", (int)runs.size()));
            wstr c = run_compare(runs);
            if (!c.empty()) out(L"compare " + c);
        }
        return 0;
    }
    if (!arg(L"--measure").empty()) {   // --measure <id> --csv <file>: the capture part of "Measure one minute"
        int i = game_arg(L"--measure"); if (i < 0) return 1;
        wstr e; bool ok = measure_capture(A.games[i], arg(L"--csv"), nullptr, e);
        out(ok ? L"measured" : L"error " + e);
        return ok ? 0 : 1;
    }
    if (!arg(L"--textsize").empty()) {   // the stop a saved Text size loads as, and the list of stops
        out(fmt(L"textsize %d", clamp_text_size(_wtoi(arg(L"--textsize").c_str()))));
        wstr l; for (int t : TEXT_STOPS) l += fmt(L"%d ", t);
        out(L"stops " + l);
        if (wstr sz = arg(L"--size"); !sz.empty())   // the zoom of a maximized window with that much room
            out(fmt(L"zoom %.3f", maximized_zoom((float)_wtoi(sz.c_str()), (float)_wtoi(sz.c_str() + sz.find(L'x') + 1), clamp_text_size(_wtoi(arg(L"--textsize").c_str())))));
        return 0;
    }
    if (!arg(L"--scs-command").empty()) {   // what "Compile shaders now" would run for a game
        int i = game_arg(L"--scs-command"); if (i < 0) return 1;
        out(scs_command(A.games[i], L"scskiller.exe"));
        return 0;
    }
    if (!arg(L"--hdr").empty()) {   // --do on|off (the switch), play, failed (a Play that didn't start the game), closed, now (the HDR tab's button)
        int i = game_arg(L"--hdr"); if (i < 0) return 1;
        const Game& g = A.games[i];
        wstr what = arg(L"--do");
        wstr before = hdr_waiting_for();
        bool ok = what == L"on" || what == L"off" ? set_hdr_switch(g, what == L"on") : what == L"play" ? hdr_before_play(g) : what == L"failed" ? (hdr_before_play(g), hdr_play_failed(before), true) : what == L"closed" ? hdr_put_back() && colors_finish() : what == L"colors" ? colors_reset() : what == L"now" ? hdr_turn(!hdr_state().on) : true;
        HdrState h = hdr_state();
        out(fmt(L"ok=%d supported=%d on=%d switch=%d waiting=%s game=%d renodx=%d", ok, h.supported, h.on, hdr_switch(g), hdr_waiting_for().c_str(), game_hdr(g), renodx_installed(g)));
        return 0;
    }
    if (!arg(L"--dlssx").empty()) {   // --do look, or what DLSSX is asked, such as "--swap {game}"
        int i = game_arg(L"--dlssx"); if (i < 0) return 1;
        wstr exe = dlssx_exe(), what = arg(L"--do"), err; std::vector<wstr> lines;
        if (exe.empty()) { out(L"no DLSSX"); return 1; }
        if (what != L"look") dlssx_run(exe, A.games[i], what, lines, err);
        DlssxGame d = dlssx_look(exe, A.games[i]);
        program_read(A.games[i]);
        out(L"preset=" + d.preset + L" scale=" + d.scale + L" dll=" + d.dll + fmt(L" originals=%d blocked=%d old=%d mod=%d error=", d.originals, d.blocked, compare_versions(dlssx_version(exe), DLSSX_MIN) < 0, dlss_from_mod(A.games[i])) + (err.empty() ? d.error : err));
        return 0;
    }
    if (!arg(L"--upscalers").empty()) {
        int i = game_arg(L"--upscalers"); if (i < 0) return 1;
        for (auto& u : game_upscalers(A.games[i])) out(u.what + L"|" + u.file + L"|" + u.version);
        out(L"gpu " + gpu_name() + (nvidia_gpu() ? L" nvidia" : L""));
        return 0;
    }
    if (!arg(L"--gamesettings").empty()) {
        int i = game_arg(L"--gamesettings"); if (i < 0) return 1;
        wstr f, e; int n = 0;
        if (!uuu_game_settings(A.games[i], f, n, e)) { out(L"error " + e); return 1; }
        out(fmt(L"found %d ", n) + f);
        return 0;
    }
    if (flag(L"--layout")) {
        int gi = flag(L"--game") ? game_arg(L"--game") : -1;
        if (flag(L"--game") && gi < 0) return 1;
        if (gi >= 0 && !arg(L"--profile").empty()) prep(gi);
        A.show_tech = flag(L"--tech");
        return layout(gi, iswdigit(arg(L"--layout")[0]) ? _wtoi(arg(L"--layout").c_str()) : -1);
    }
    if (!arg(L"--shot").empty()) {
        wstr sz = arg(L"--size", L"1280x820");
        int w = _wtoi(sz.c_str()), h = _wtoi(sz.c_str() + sz.find(L'x') + 1);
        int gi = arg(L"--game").empty() ? -1 : find_game(arg(L"--game"));
        A.search = arg(L"--search");
        if (!arg(L"--profile").empty() && gi >= 0) prep(gi);
        if (flag(L"--tech")) A.show_tech = true;
        return shot(arg(L"--shot"), gi, _wtoi(arg(L"--tab", L"0").c_str()), w, h, (float)_wtof(arg(L"--scale", L"1").c_str()), flag(L"--settings"), arg(L"--dialog"), (float)_wtof(arg(L"--scroll", L"0").c_str()));
    }
    out(L"Surreal " SURREAL_VERSION L": unknown command line. See README.txt.");
    return 2;
}

// ---------------------------------------------------------------- entry
int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_STANDARD_CLASSES }; InitCommonControlsEx(&icc);
    int argc = 0; wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    g_app_dir = with_slash(exe_dir());
    g_data_dir = g_app_dir + L"Data\\";
    for (int i = 1; i + 1 < argc; ++i) if (!wcscmp(argv[i], L"--data")) g_data_dir = with_slash(full_path(argv[i + 1]));
    bool cli_mode = false, uninstall = false;
    for (int i = 1; i < argc; ++i) { if (!wcscmp(argv[i], L"--uninstall")) uninstall = true; else if (!wcsncmp(argv[i], L"--", 2) && wcscmp(argv[i], L"--data")) cli_mode = true; }
    if (!gfx_init()) { td_message_box(nullptr, L"Surreal needs Direct2D, which is part of Windows 10 and 11.", L"Surreal", MB_ICONERROR); return 1; }
    fonts_create(1);
    bool first_run = !is_dir(g_data_dir);
    if (first_run && !uninstall) {
        if (!dir_writable(g_app_dir) || !mkdirs(g_data_dir)) {
            td_message_box(nullptr, (L"Surreal is portable and keeps its settings next to Surreal.exe, but it can't write to\n" + g_app_dir +
                L"\n\nMove the Surreal folder somewhere you own, such as Documents or a games drive, and start it again.").c_str(), L"Surreal", MB_ICONWARNING);
            return 1;
        }
    }
    mkdirs(g_data_dir);
    log_line(L"Surreal " SURREAL_VERSION L" started");
    // Started by the previous version after an update: it is still open until this window shows, so skip the
    // one-window check and clean up once it has closed. Otherwise finish (or undo) any update left from before.
    DWORD upd_from = update_started_by(argc, argv);
    if (!uninstall && !upd_from) update_finish();
    update_forget_token();
    A.theme_pref = ini_read(app_ini(), L"App", L"Theme", L"dark");
    A.text_size = clamp_text_size(_wtoi(ini_read(app_ini(), L"App", L"TextSize", L"100").c_str()));
    A.check_at_startup = saved_check_at_startup();
    A.update_known = update_known();
    apply_theme_pref();
    if (uninstall) return run_uninstall(nullptr, 0, -1) ? 0 : 1;
    if (cli_mode) { int r = cli(argc, argv); if (g_out) fclose(g_out); return r; }
    // One window: bring an open one forward.
    if (HWND other = upd_from ? nullptr : FindWindowW(CLASS, nullptr)) { if (IsIconic(other)) ShowWindow(other, SW_RESTORE); SetForegroundWindow(other); return 0; }
    WNDCLASSEXW wc = { sizeof(wc) };
    wc.style = CS_DBLCLKS; wc.lpfnWndProc = wnd; wc.hInstance = inst; wc.lpszClassName = CLASS;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1)); wc.hIconSm = (HICON)LoadImageW(inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    wc.hbrBackground = CreateSolidBrush(RGB(13, 15, 19));
    RegisterClassExW(&wc);
    // Opens maximized, on the screen it was last on. Restored, it has the default size for the text size at its last place.
    POINT at = { 0, 0 }; bool placed = false;
    auto wp = split(ini_read(app_ini(), L"App", L"Window"), L' ');
    if (wp.size() >= 2) { at = POINT{ _wtoi(wp[0].c_str()), _wtoi(wp[1].c_str()) }; placed = MonitorFromPoint(at, MONITOR_DEFAULTTONULL) != nullptr; }
    if (!placed) at = POINT{ 0, 0 };
    // WS_CLIPCHILDREN: Direct2D draws the frame around the text boxes, never over them (it used to hide their text
    // and placeholders until they repainted).
    HWND h = CreateWindowExW(0, CLASS, L"Surreal " SURREAL_VERSION, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, at.x, at.y, 400, 300, nullptr, nullptr, inst, nullptr);
    if (!h) return 1;
    A.dpi = GetDpiForWindow(h) / 96.f;
    size_to_default(h, placed);
    ShowWindow(h, SW_SHOWMAXIMIZED);
    UpdateWindow(h);
    start_scan();
    SetTimer(h, TM_UPDATE, 10000, nullptr);
    if (first_run) post_ui([] { first_run_flow(); });
    if (upd_from) {
        update_signal_started(upd_from);
        std::thread([upd_from] {
            update_wait_for(upd_from);
            post_ui([] {
                wstr v = update_finish();
                if (v.empty() || compare_versions(v, SURREAL_VERSION) == 0) show_toast(L"Updated to Surreal " SURREAL_VERSION L". Your settings were backed up first.");
                else show_toast(L"The update to " + v + L" didn't finish. Surreal " SURREAL_VERSION L" is running; check for updates to try again.", 3);
            });
        }).detach();
    }
    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    log_line(L"Surreal closed");
    gfx_shutdown();
    CoUninitialize();
    return 0;
}
