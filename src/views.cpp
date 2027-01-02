// Surreal: every screen, drawn each frame with the toolkit in ui.cpp.
#include "app.h"
#include <algorithm>

static const float SW = 280;          // sidebar width
static const float HERO = 168;
static const float PAD = 32;          // main content side padding

// ---------------------------------------------------------------- widgets
static const float BTN_H = 32;          // buttons, rows of choices and one-line boxes are all this tall
static float btn_w(const wstr& label, bool icon) { return ui.text_w(label, F_BODY_B) + (icon ? 54 : 32); }
static bool button(int id, R r, const wstr& label, int kind, int ic = -1, bool enabled = true) {
    bool hot = enabled && ui.hit(id, r);
    bool down = hot && ui.is_down(id);
    ui.mark("button", r, label);
    Col bg, fg, bd = alpha(T.border, 0);
    switch (kind) {
    case K_PRIMARY: bg = down ? T.acc_pressed : hot ? T.acc_hover : T.acc; fg = T.on_acc; break;
    case K_DANGER: bg = down ? mix(T.bad_bg, T.bad, 0.25f) : hot ? mix(T.bad_bg, T.bad, 0.15f) : T.bad_bg; fg = T.bad; bd = alpha(T.bad, 0.35f); break;
    case K_GHOST: bg = down ? T.pressed : hot ? T.hover : alpha(T.hover, 0); fg = T.text; break;
    default: bg = down ? T.pressed : hot ? T.hover : T.surf2; fg = T.text; bd = T.border2; break;
    }
    if (!enabled) { bg = kind == K_GHOST ? alpha(bg, 0) : T.surf2; fg = T.text3; bd = T.border; }
    ui.fill(r, bg, 6);
    if (bd.a > 0) ui.stroke(r, bd, 6);
    float tw = ui.text_w(label, F_BODY_B);
    float total = tw + (ic >= 0 ? 22 : 0);
    float x = r.cx() - total / 2;
    if (ic >= 0) { ui.icon((Icon)ic, x + 8, r.cy(), 15, fg); x += 22; }
    ui.text(R(x, r.y, tw + 2, r.h), label, F_BODY_B, fg);
    return enabled && ui.take_click(id);
}
static bool icon_button(int id, R r, int ic, bool enabled = true) {
    bool hot = enabled && ui.hit(id, r);
    ui.mark("button", r);
    ui.fill(r, ui.is_down(id) ? T.pressed : hot ? T.hover : T.surf2, 6);
    ui.stroke(r, T.border2, 6);
    ui.icon((Icon)ic, r.cx(), r.cy(), 16, enabled ? T.text : T.text3);
    return enabled && ui.take_click(id);
}
static bool link(int id, float x, float y, const wstr& label, FontId f = F_BODY_B) {
    float w = ui.text_w(label, f);
    R r(x, y, w + 18, 22);
    bool hot = ui.hit(id, r);
    Col c = hot ? T.acc_hover : T.acc;
    ui.text(R(x, y, w + 2, 22), label, f, c);
    ui.icon(I_CHEVRON_R, x + w + 9, y + 11, 11, c);
    return ui.take_click(id);
}
// A description, and after it a link to the part of the guide that says more: on the same line, or under it when it doesn't fit.
// part: the heading in docs/GUIDE.md as its address has it, or nullptr for no link.
static const wchar_t* const LEARN = L"Learn more";
static bool learn_beside(float w, const wstr& text, FontId f) { return text.find(L'\n') == wstr::npos && ui.text_w(text, f) + 10 + ui.text_w(LEARN, F_SMALL) + 18 <= w; }
static float learn_h(float w, const wstr& text, const wchar_t* part, FontId f = F_SMALL) { return ui.text_h(text, f, w) + (part && !learn_beside(w, text, f) ? 20 : 0); }
static float learn_text(float x, float y, float w, const wstr& text, const wchar_t* part, Col c = T.text2, FontId f = F_SMALL) {
    float h = ui.text(R(x, y, w, 400), text, f, c, A_LEFT, true);
    if (!part) return h;
    bool beside = learn_beside(w, text, f);
    float lx = beside ? x + ui.text_w(text, f) + 10 : x, ly = beside ? y + h / 2 - 11 : y + h;
    ui.mark("link", R(lx, ly, ui.text_w(LEARN, F_SMALL) + 18, 22), part);
    if (link(uid("learn", part[0]), lx, ly, LEARN, F_SMALL)) ui.defer([part] { open_guide(part); });   // each part starts with another letter
    return beside ? h : h + 20;
}
static void row_name(float x, float y, const wstr& name, bool enabled = true, FontId f = F_BODY_B) {   // the name at the left of a control
    float nw = ui.text_w(name, f) + 2;
    ui.mark("name", R(x, y + 6, nw - 2, 20), name);
    ui.text(R(x, y, nw, BTN_H), name, f, enabled ? T.text : T.text3);
}
// A name, its switch 14 or more after it, and its state right after that. A click on any of the three flips it; true when it did.
// cx: where the switch starts, the same for every row around it.
static bool switch_row(int id, float x, float y, float cx, const wstr& name, bool on, bool enabled, const wchar_t* off = L"Off") {
    row_name(x, y, name, enabled);
    wstr state = on ? L"On" : off;
    R r(cx, y + 6, 40, 20);
    ui.mark("switch", r);
    if (A.shot) A.spots.push_back({ L"switch name " + name, R(x, y, ui.text_w(name, F_BODY_B), BTN_H) });
    bool hot = enabled && ui.hit(id, R(x, y, cx + 50 + ui.text_w(state, F_SMALL) - x, BTN_H));
    Col track = on ? (hot ? T.acc_hover : T.acc) : (hot ? T.hover : T.surf2);
    if (!enabled) track = on ? alpha(T.acc, 0.35f) : T.surf2;
    ui.fill(r, track, r.h / 2);
    if (!on) ui.stroke(r, enabled ? rgb(T.dark ? 0x4A5260 : 0x9AA3AF) : T.border, r.h / 2);
    ui.circle(on ? r.r() - 10 : r.x + 10, r.cy(), 6, on ? T.on_acc : (enabled ? rgb(T.dark ? 0xA3ACB9 : 0x4A5260) : T.text3));
    ui.text(R(r.r() + 10, y, 100, BTN_H), state, F_SMALL, enabled ? T.text2 : T.text3);
    return enabled && ui.take_click(id);
}
static float names_w(const std::vector<wstr>& names, FontId f = F_BODY_B) { float w = 0; for (auto& n : names) w = std::max(w, ui.text_w(n, f)); return w; }
// Button i of n in a row from x, w wide: all equally wide, filling it. One on its own fits its text.
static R row_btn(float x, float y, float w, int i, int n, const wstr& label = L"", bool icon = false) {
    if (n == 1) return R(x, y, btn_w(label, icon), BTN_H);
    float bw = (w - 8 * (n - 1)) / n;
    return R(x + i * (bw + 8), y, bw, BTN_H);
}
// Segmented controls share one size everywhere: 32 DIPs tall, 13 DIP semibold labels, 10 DIP padding.
static const float SEG_H = BTN_H, SEG_PAD = 10;
static float seg_item_w(const wstr& label) { return ui.text_w(label, F_LABEL) + SEG_PAD * 2; }
static float seg_w(const std::vector<wstr>& labels) { float w = 4; for (auto& l : labels) w += seg_item_w(l); return w; }
static Col SEL_BG() { return rgb(T.dark ? 0x2A2F52 : 0xE8E9FD); }
static Col SEL_FG() { return rgb(T.dark ? 0xFFFFFF : 0x3D43C9); }
static void seg_frame(const R& r) { ui.mark("frame", r); ui.fill(r, T.surf2, 6); ui.stroke(r, T.border2, 6); }
static void seg_item(int id, const R& s, const wstr& label, bool on, bool enabled) {
    bool hot = enabled && ui.hit(id, s);
    if (on) { ui.fill(s, enabled ? SEL_BG() : T.hover, 6); ui.stroke(s, enabled ? rgb(T.dark ? 0x5A60B8 : 0xA9ADF5) : T.border2, 6); }
    else if (hot) ui.fill(s, alpha(T.hover, 0.7f), 6);
    ui.text(s, label, F_LABEL, !enabled ? T.text3 : on ? SEL_FG() : T.text2, A_CENTER);
}
// Returns the clicked index or -1.
static int segmented(int id, R r, const std::vector<wstr>& labels, int sel, bool enabled = true) {
    seg_frame(r);
    ui.mark("choices", r, L"", (int)labels.size());
    float x = r.x + 2;
    int out = -1;
    for (size_t i = 0; i < labels.size(); ++i) {
        R s(x, r.y + 2, seg_item_w(labels[i]), r.h - 4);
        int sid = id + (int)i * 7919;
        seg_item(sid, s, labels[i], (int)i == sel, enabled);
        if (enabled && ui.take_click(sid)) out = (int)i;
        x += s.w;
    }
    return out;
}
// Slider with one stop per label, 32 DIPs tall: click or drag, choose on release (the thumb follows the pointer
// meanwhile). The chosen label is shown after the track. Returns the stop chosen or -1.
static const float SLIDER_VALUE_W = 56;
static int slider_stop(const R& r, int n, float mx) {
    float x0 = r.x, x1 = r.x + r.w - SLIDER_VALUE_W - 10, step = (x1 - x0) / (n - 1);
    int best = 0;
    for (int i = 1; i < n; ++i) if (std::fabs(x0 + step * i - mx) < std::fabs(x0 + step * best - mx)) best = i;
    return best;
}
static int slider(int id, R r, const std::vector<wstr>& labels, int sel) {
    int n = (int)labels.size();
    R track(r.x, r.y, r.w - SLIDER_VALUE_W, r.h);
    ui.mark("slider", track);
    ui.hit(id, R(r.x - 10, r.y, track.w + 10, r.h));
    bool drag = ui.pressed == id && ui.mouse_down;
    int shown = drag ? slider_stop(r, n, ui.mx) : sel;
    float x0 = r.x, x1 = r.x + r.w - SLIDER_VALUE_W - 10, step = (x1 - x0) / (n - 1), cy = r.cy(), tx = x0 + step * shown;
    // 4 px track (accent up to the thumb, muted gray after it), then a 20 px thumb:
    // control fill with a thin border around a 12 px accent center.
    ui.fill(R(x0, cy - 2, x1 - x0, 4), T.text3, 2);
    ui.fill(R(x0, cy - 2, tx - x0, 4), T.acc, 2);
    bool hot = drag || ui.hot == id;
    ui.circle(tx, cy, 10, T.border2);
    ui.circle(tx, cy, 9.5f, T.surf2);
    ui.circle(tx, cy, 6, hot ? T.acc_hover : T.acc);
    A.r_slider = R(x0, cy, x1 - x0, 0); A.r_slider.y += A.body_scroll;
    ui.text(R(r.x + r.w - SLIDER_VALUE_W + 4, r.y, SLIDER_VALUE_W - 4, r.h), labels[shown], F_LABEL, T.text, A_LEFT);
    return ui.take_click(id) ? slider_stop(r, n, ui.mx) : -1;
}
static float pill(float x, float y, const wstr& t, Col fg, Col bg) {
    const float h = 20;
    float w = ui.text_w(t, F_CAPS) + 14;
    ui.mark("frame", R(x, y, w, h));
    ui.fill(R(x, y, w, h), bg, 4);
    ui.text(R(x, y, w, h), t, F_CAPS, fg, A_CENTER);
    return w;
}
static void tip(R r, const wstr& text) {
    if (ui.overlay_layer || !ui.to_view(r)) return;
    ui.tips.push_back(r);
    if (r.has(ui.mx, ui.my)) { A.tip = text; A.tip_x = r.cx(); A.tip_y = r.b() + 6; }
}
static void card(const R& r, bool hot = false) {
    ui.mark("card", r);
    ui.fill(r, hot ? T.surf2 : T.surf, 12);
    ui.stroke(r, hot ? T.border2 : T.border, 12);
}
// A tool card's top line: round icon, title and an optional state.
static void card_head(float x, float y, Icon ic, const wstr& title, const wstr& state = L"", int kind = 0) {
    ui.circle(x + 34, y + 32, 14, alpha(T.acc, 0.14f));
    ui.icon(ic, x + 34, y + 32, 14, T.acc);
    float tw = ui.text_w(title, F_H3);
    ui.text(R(x + 60, y + 16, tw + 4, 24), title, F_H3, T.text);
    if (!state.empty()) pill(x + 60 + tw + 10, y + 18, state, kind == 1 ? T.ok : kind == 2 ? T.warn : T.text2, kind == 1 ? T.ok_bg : kind == 2 ? T.warn_bg : T.surf2);
}
static wstr caps(wstr t) { for (wchar_t& c : t) c = (wchar_t)towupper(c); return t; }
static void caps_label(float x, float y, const wstr& t) {
    ui.text(R(x, y, 600, 16), caps(t), F_CAPS, T.text3);
}
struct StatusLook { Icon ic; Col fg; wstr word; };
static StatusLook status_look(int st) {
    switch (st) {
    case V_CONFIRMED: return { I_CHECK, T.ok, L"Confirmed" };
    case V_SET_NO_READBACK: return { I_CHECK, T.ok, L"Read by game" };
    case V_OVERRIDDEN: return { I_WARN, T.warn, L"Overridden" };
    case V_STARTUP_MISMATCH: return { I_WARN, T.warn, L"Different at start" };
    case V_ABSENT: return { I_DASH, T.text3, L"Not in this game" };
    default: return { I_QUESTION, T.text3, L"Not checked" };
    }
}
// A tinted banner: kind 0 neutral, 1 ok, 2 warn, 3 bad. Returns its height.
static float banner(float x, float y, float w, int kind, const wstr& title, const wstr& body, const wstr& action = L"", int action_id = 0, bool* clicked = nullptr) {
    Col bg = kind == 1 ? T.ok_bg : kind == 2 ? T.warn_bg : kind == 3 ? T.bad_bg : T.info_bg;
    Col fg = kind == 1 ? T.ok : kind == 2 ? T.warn : kind == 3 ? T.bad : T.acc;
    Icon ic = kind == 1 ? I_CHECK : kind == 2 ? I_WARN : kind == 3 ? I_WARN : I_INFO;
    float aw = action.empty() ? 0 : btn_w(action, false) + 20;
    float tw = w - 80 - aw;
    float th = ui.text_h(body, F_SMALL, tw);
    float h = std::max(64.f, 16 + 20 + 4 + th + 16);
    R r(x, y, w, h);
    ui.mark("card", r);
    ui.fill(r, bg, 12);
    ui.stroke(r, alpha(fg, 0.28f), 12);
    ui.circle(x + 34, y + 30, 14, alpha(fg, 0.16f));
    ui.icon(ic, x + 34, y + 30, 15, fg, 1.8f);
    ui.text(R(x + 60, y + 14, tw, 22), title, F_BODY_B, kind ? fg : T.text);
    ui.text(R(x + 60, y + 38, tw, th + 4), body, F_SMALL, T.text2, A_LEFT, true);
    if (!action.empty()) {
        bool c = button(action_id, R(r.r() - aw, y + (h - BTN_H) / 2, aw - 20, BTN_H), action, K_SECONDARY);
        if (clicked) *clicked = c;
    }
    return h;
}

// ---------------------------------------------------------------- sidebar
static unsigned name_hash(const wstr& s) { unsigned h = 2166136261u; for (wchar_t c : s) { h ^= (unsigned)c; h *= 16777619u; } return h; }
static Col hue(float h, float s, float l) {
    auto f = [&](float n) { float k = fmodf(n + h / 30.f, 12.f); float a = s * std::min(l, 1 - l); return l - a * std::max(-1.f, std::min({ k - 3, 9 - k, 1.f })); };
    return D2D1::ColorF(f(0), f(8), f(4), 1);
}
static void art_tile(const Game& g, const R& r, float rad, bool hero) {
    const wstr& p = hero ? (g.art_hero.empty() ? g.art_capsule : g.art_hero) : (g.art_capsule.empty() ? g.art_hero : g.art_capsule);
    if (!A.shot || !p.empty()) if (ui.has_bitmap(p)) { ui.bitmap_cover(p, r, rad, hero ? 0.3f : 0.5f); return; }
    unsigned h = name_hash(g.name);
    float h1 = (float)(h % 360), h2 = fmodf(h1 + 40 + (h >> 9) % 60, 360.f);
    ui.gradient_h(r, hue(h1, 0.55f, T.dark ? 0.32f : 0.42f), hue(h2, 0.6f, T.dark ? 0.22f : 0.36f), rad);
    if (!hero) {
        wstr ini; ini += g.name.empty() ? L'?' : (wchar_t)towupper(g.name[0]);
        ui.text(r, ini, F_SMALL_B, rgb(0xFFFFFF, 0.95f), A_CENTER);
    }
}
// A text box that isn't on screen (a dialog is open, or it's partly scrolled out): its text is drawn in its place.
static bool box_hidden(HWND e) { return A.shot || !e || !IsWindowVisible(e); }
static Col sel_row() { return T.dark ? T.surf2 : rgb(0xE1E4EA); }
static void draw_sidebar() {
    R side(0, 0, SW, ui.H);
    ui.fill(side, T.side);
    ui.line(SW - 0.5f, 0, SW - 0.5f, ui.H, T.border);
    // brand
    R logo(20, 18, 26, 26);
    ui.gradient_v(logo, T.acc_hover, rgb(0x5EE1D3), 8);
    ui.icon(I_SPARK, logo.cx(), logo.cy(), 15, rgb(0x0D0F13, 0.85f), 1.4f);
    ui.text(R(56, 16, 140, 30), L"Surreal", F_BRAND, T.text);
    ui.text(R(SW - 90, 16, 70, 30), L"v" SURREAL_VERSION, F_SMALL, T.text3, A_RIGHT);
    // search box
    A.r_search = R(16, 60, SW - 32, BTN_H);
    ui.mark("field", A.r_search);
    ui.fill(A.r_search, T.surf2, 6);
    ui.stroke(A.r_search, GetFocus() == A.ed_search && A.ed_search ? T.focus : T.border2, 6);
    ui.icon(I_SEARCH, 34, 76, 14, T.text3);
    if (box_hidden(A.ed_search)) ui.text(R(52, 60, SW - 80, BTN_H), A.search.empty() ? L"Search games" : A.search, F_BODY, A.search.empty() ? T.text3 : T.text);
    // list
    R list(0, 108, SW, ui.H - 108 - 56 - 52);
    if (ui.wheel != 0 && list.has(ui.mx, ui.my)) { A.side_scroll -= ui.wheel; ui.wheel = 0; }
    A.side_scroll = std::max(0.f, std::min(A.side_scroll, A.side_max));
    ui.push_clip(list);
    float y = list.y - A.side_scroll;
    if (A.scanning && A.games.empty()) {
        ui.text(R(20, y + 12, SW - 40, 20), L"Looking for games", F_BODY_B, T.text2);
        ui.text(R(20, y + 34, SW - 40, 18), A.scan_text, F_SMALL, T.text3);
        y += 60;
    }
    int last_group = -1;
    static const wchar_t* group_names[] = { L"Unreal Engine 5", L"Unreal Engine 4", L"Unity", L"Frostbite", L"RE Engine", L"Other games" };
    for (int i = 0; i < (int)A.games.size(); ++i) {
        const Game& g = A.games[i];
        if (!A.search.empty() && !contains_i(g.name, A.search)) continue;
        int group = game_group(g);
        if (group != last_group) {
            y += last_group < 0 ? 4 : 14;
            caps_label(20, y, group_names[std::max(0, std::min(group, 5))]);
            y += 24;
            last_group = group;
        }
        R row(8, y, SW - 16, 52);
        int id = uid("game", i);
        bool hot = ui.hit(id, row);
        bool sel = i == A.sel && !A.settings_open;
        if (sel) ui.fill(row, sel_row(), 8); else if (hot) ui.fill(row, alpha(T.hover, 0.7f), 8);
        if (sel) ui.fill(R(8, y + 14, 3, 24), T.acc, 1.5f);
        art_tile(g, R(20, y + 13, 56, 26), 4, false);
        ui.text(R(88, y + 7, SW - 88 - 16, 20), g.name, F_BODY_B, sel ? T.text : mix(T.text, T.text2, 0.3f));
        wstr meta;
        if (g.unreal()) meta = L"UE " + g.ver_text();
        else {
            // Shown catalog rows per game: counted again every few seconds (Ishimura Patch may have been installed since).
            static std::map<wstr, std::pair<ULONGLONG, int>> fixes;
            ULONGLONG now = GetTickCount64();
            auto it = fixes.find(g.id);
            if (it == fixes.end() || now - it->second.first > 3000) {
                int c = 0; for (int k = 0; k < C_COUNT; ++k) c += tab_count_for(g, k);
                it = fixes.insert_or_assign(g.id, std::make_pair(now, c)).first;
            }
            int n = it->second.second;
            meta = n ? fmt(L"%d %s", n, n == 1 ? L"fix" : L"fixes") : wstr(L"Stutter check");
        }
        meta += L"  \x00B7  " + (g.store_text().empty() ? wstr(L"Added by you") : g.store_text());
        float mw = ui.text_w(meta, F_SMALL);
        ui.text(R(88, y + 27, SW - 88 - 40, 18), meta, F_SMALL, T.text3);
        // status glyph on the meta line, with a tooltip
        int st = i < (int)A.status.size() ? A.status[i] : 0;
        float gx = std::min(88 + mw + 12, SW - 30.f), gy = y + 36;
        R gr(gx - 9, gy - 9, 18, 18);
        if (!g.anticheat.empty()) { ui.icon(I_SHIELD, gx, gy, 12, T.text3); tip(gr, L"Anti-cheat: " + g.anticheat); }
        else if (st == GS_VERIFIED) { ui.icon(I_CHECK, gx, gy, 12, T.ok, 2); tip(gr, L"Verified in the game"); }
        else if (st == GS_WARN) { ui.icon(I_WARN, gx, gy, 12, T.warn); tip(gr, L"A setting was overridden"); }
        else if (st == GS_APPLIED) { ui.circle(gx, gy, 3.5f, T.acc); tip(gr, L"Applied, not checked yet"); }
        if (ui.take_click(id)) { int k = i; ui.defer([k] { A.settings_open = false; select_game(k); }); }
        y += 54;
    }
    if (!A.scanning && A.games.empty()) {
        ui.text(R(20, y + 8, SW - 40, 60), L"No games found yet. Click Add game and pick the game's program file.", F_SMALL, T.text3, A_LEFT, true);
        y += 40;
    }
    A.side_max = std::max(0.f, y + A.side_scroll - list.b() + 12);
    ui.pop_clip();
    // updates: the button is the whole notice, and the same size whatever it says
    bool checking = A.update_checking && !A.update_silent;
    A.update_label = checking ? L"Checking" : A.update_known.empty() ? L"Check for updates" : L"Update to " + A.update_known;
    A.r_update = R(16, ui.H - 56 - 42, SW - 32, BTN_H);
    if (button(uid("update"), A.r_update, A.update_label, checking || A.update_known.empty() ? K_SECONDARY : K_PRIMARY, -1, !checking && !A.busy)) ui.defer([] { check_updates_flow(); });
    // footer
    ui.line(0, ui.H - 56.5f, SW, ui.H - 56.5f, T.border);
    float half = (SW - 24) / 2;
    if (button(uid("add"), R(8, ui.H - 44, half, BTN_H), L"Add game", K_GHOST, I_PLUS)) ui.defer([] { add_game_dialog(); });
    R sr(16 + half, ui.H - 44, half, BTN_H);
    A.r_settings_btn = sr;
    if (A.settings_open) ui.fill(sr, sel_row(), 6);
    if (button(uid("settings"), sr, L"Settings", K_GHOST, I_GEAR)) ui.defer([] { A.settings_open = !A.settings_open; A.body_scroll = 0; });
}

// ---------------------------------------------------------------- header, profile bar, tabs
// " (NVIDIA GeForce RTX 4090 24 GB, 8 cores, 32 GB memory, 144 Hz)": what Least stutter goes by.
static wstr this_pc_text() {
    wstr o, gpu = gpu_name();
    auto add = [&](const wstr& s) { o += (o.empty() ? L"" : L", ") + s; };
    unsigned long long vram = gpu_vram_mb(nullptr), ram = ram_mb();
    if (!gpu.empty()) add(gpu + (vram ? fmt(L" %llu GB", (vram + 512) / 1024) : wstr()));
    if (cpu_cores()) add(fmt(L"%d cores", cpu_cores()));
    if (ram) add(fmt(L"%llu GB memory", (ram + 1023) / 1024));
    static const int hz = refresh_rate();
    add(fmt(L"%d Hz", hz));
    return L" (" + o + L")";
}
static float g_tabs_y = 0;   // where the tab strip sits in the scrolled content
static int cat_of_tab(int t) { return t == TAB_UPSCALER ? C_UPSCALER : t == TAB_IMPROVE ? C_IMPROVE : t >= TAB_STUTTER && t <= TAB_INPUT ? t - TAB_STUTTER : -1; }
static int tab_of_cat(int c) { return c == C_UPSCALER ? TAB_UPSCALER : c == C_IMPROVE ? TAB_IMPROVE : TAB_STUTTER + c; }
static void go_tab(int t) { ui.defer([t] { A.tab = t; A.body_scroll = 0; }); }
static int active_count(int cat) {
    Game* g = G(); if (!g) return 0;
    int n = 0;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (TWEAKS[i].cat == cat && row_shown(TWEAKS[i]) && effective_choice(TWEAKS[i], A.s, *g, A.caps) > 0) ++n;
    return n;
}
static bool cat_changed(int cat) {
    Game* g = G(); if (!g) return false;
    for (int i = 0; i < TWEAK_COUNT; ++i) if (TWEAKS[i].cat == cat && tweak_changed(TWEAKS[i])) return true;
    return false;
}
static void play_button(R pr) {
    bool pend = pending_count() > 0;
    bool ok_play = !A.running && !A.busy && !A.hdr_busy;
    if (button(uid("play"), pr, A.running ? L"Running" : pend ? L"Apply & Play" : L"Play", K_PRIMARY, I_PLAY, ok_play)) ui.defer([pend] { if (pend) do_apply(true); else do_play(); });
}
static float play_w() { return btn_w(pending_count() > 0 ? L"Apply & Play" : L"Play", true); }
static const wchar_t* TAB_NAMES[] = { L"Overview", L"Stutter", L"Clarity", L"Quality", L"Lighting", L"Input lag", L"Verify", L"Tools", L"Advanced", L"My setup", L"Upscaler", L"HDR", L"Improvements" };
// The strip shows groups; a group with several pages has a page switch under the strip.
struct TabGroup { const wchar_t* name; std::vector<int> pages; };
static const TabGroup GROUPS[] = {
    { L"Overview", { TAB_OVERVIEW } }, { L"Performance", { TAB_STUTTER, TAB_INPUT } }, { L"Graphics", { TAB_QUALITY, TAB_CLARITY, TAB_LIGHTING } },
    { L"Upscaler", { TAB_UPSCALER } }, { L"HDR", { TAB_HDR } }, { L"Improvements", { TAB_IMPROVE } }, { L"More", { TAB_VERIFY, TAB_MYSETUP, TAB_TOOLS, TAB_ADVANCED } },
};
static const int NGROUPS = (int)std::size(GROUPS);
// Both strips can be put in any order (dragging, or a right-click); Surreal.ini keeps it by name.
static const wchar_t* const ORDER_KEYS[] = { L"TabOrder", L"PageOrder" };
static std::vector<wstr> all_names(int strip) {
    std::vector<wstr> v;
    if (strip == STRIP_TABS) for (auto& gr : GROUPS) v.push_back(gr.name);
    else for (auto& gr : GROUPS) if (gr.pages.size() > 1) for (int t : gr.pages) v.push_back(TAB_NAMES[t]);
    return v;
}
static wstr key_name(int strip, int key) { return strip == STRIP_TABS ? GROUPS[key].name : TAB_NAMES[key]; }
static const std::vector<wstr>& order_of(int strip) { if (A.order[strip].empty()) A.order[strip] = tab_order(ORDER_KEYS[strip], all_names(strip)); return A.order[strip]; }
static void in_order(int strip, std::vector<int>& keys) {
    auto& o = order_of(strip);
    auto at = [&](int k) { return std::find(o.begin(), o.end(), key_name(strip, k)) - o.begin(); };
    std::stable_sort(keys.begin(), keys.end(), [&](int a, int b) { return at(a) < at(b); });
}
static std::vector<int> pages_shown(const TabGroup& gr) {
    std::vector<int> out;
    for (int t : gr.pages) if (tab_shown(t)) out.push_back(t);
    if (out.size() > 1) in_order(STRIP_PAGES, out);
    return out;
}
static std::vector<int> groups_shown() {
    std::vector<int> out;
    for (int i = 0; i < NGROUPS; ++i) if (!pages_shown(GROUPS[i]).empty()) out.push_back(i);
    in_order(STRIP_TABS, out);
    return out;
}
static int group_of(int tab) { for (int i = 0; i < NGROUPS; ++i) for (int t : GROUPS[i].pages) if (t == tab) return i; return 0; }
static std::vector<int> strip_keys(int strip) { return strip == STRIP_TABS ? groups_shown() : pages_shown(GROUPS[group_of(A.tab)]); }
static int g_last_page[NGROUPS];   // the page each group was left on
static void open_group(int i) {
    std::vector<int> pages = pages_shown(GROUPS[i]);
    if (pages.empty()) return;
    A.tab = std::find(pages.begin(), pages.end(), g_last_page[i]) != pages.end() ? g_last_page[i] : pages[0];
    A.body_scroll = std::max(0.f, std::min(A.body_scroll, g_tabs_y - 56));
}
// Moves a tab to a place among the ones shown. The ones this game doesn't have keep theirs.
static void move_tab(int strip, int key, int to) {
    std::vector<int> keys = strip_keys(strip);
    keys.erase(std::remove(keys.begin(), keys.end(), key), keys.end());
    if (keys.empty() || to < 0 || to > (int)keys.size()) return;
    auto o = order_of(strip);
    wstr name = key_name(strip, key);
    o.erase(std::remove(o.begin(), o.end(), name), o.end());
    auto next = std::find(o.begin(), o.end(), key_name(strip, keys[to ? to - 1 : 0]));
    o.insert(to ? next + 1 : next, name);
    A.order[strip] = o;
    save_tab_order(ORDER_KEYS[strip], o);
}
// Where each tab of a strip is drawn. One being dragged follows the mouse, and the others make room for it.
static std::vector<float> strip_layout(int strip, const std::vector<int>& keys, const std::vector<int>& ids, const std::vector<float>& ws, float x0, int& lifted) {
    static std::map<int, float> pos[2];
    static ULONGLONG at[2] = {}, moving_until[2] = {};
    static const bool animate = [] { BOOL on = TRUE; SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0); return on != FALSE; }();
    int n = (int)keys.size(), to = -1;
    lifted = -1;
    std::vector<float> x(n);
    float total = 0;
    for (int i = 0; i < n; ++i) { x[i] = x0 + total; total += ws[i]; }
    TabDrag& d = A.drag;
    if (!d.on && ui.mouse_down && std::fabs(ui.mx - ui.press_x) >= 6)
        for (int i = 0; i < n; ++i) if (ui.pressed == ids[i]) d = { strip, keys[i], true };
    ULONGLONG now = GetTickCount64();
    if (d.on && d.strip == strip) {
        lifted = (int)(std::find(keys.begin(), keys.end(), d.key) - keys.begin());
        if (lifted == n) { d = TabDrag(); lifted = -1; }
    }
    if (lifted >= 0) {
        float w = ws[lifted], lx = std::max(x0, std::min(x[lifted] + ui.mx - ui.press_x, x0 + total - w));
        to = lifted;
        // Its leading edge past the middle of a neighbor swaps them, so a wide tab reaches both ends too.
        while (to > 0 && lx < x[to - 1] + ws[to - 1] / 2) --to;
        if (to == lifted) while (to < n - 1 && lx + w > x[to + 1] + ws[to + 1] / 2) ++to;
        for (int i = 0; i < n; ++i) if (i != lifted) x[i] += i > lifted && i <= to ? -w : i < lifted && i >= to ? w : 0;
        x[lifted] = lx;
        moving_until[strip] = now + 400;
        if (!ui.mouse_down && d.key >= 0) {   // dropped
            ui.clicked = 0;
            int key = d.key;
            d.key = -1;   // once, though the strip can be drawn twice
            ui.defer([strip, key, to, lifted] {
                A.drag = TabDrag();
                if (to != lifted) move_tab(strip, key, to);
                if (strip == STRIP_TABS) open_group(key); else { A.tab = key; A.body_scroll = 0; }
            });
        }
    }
    if (animate && !A.shot && now < moving_until[strip]) {
        float k = 1 - std::exp(-(float)std::min<ULONGLONG>(now - at[strip], 50) / 40.f);
        for (int i = 0; i < n; ++i) {
            auto p = pos[strip].find(keys[i]);
            if (i != lifted && p != pos[strip].end() && std::fabs(x[i] - p->second) > 0.5f) x[i] = p->second + (x[i] - p->second) * k;
        }
        if (A.hwnd) SetTimer(A.hwnd, TM_ANIM, 15, nullptr);
    }
    at[strip] = now;
    pos[strip].clear();
    for (int i = 0; i < n; ++i) pos[strip][keys[i]] = x[i];
    return x;
}
static void strip_menu(int strip, int key, int id) {
    if (ui.take_rclick(id)) { float x = ui.mx, y = ui.my; ui.defer([=] { A.tab_menu = { strip, key, x, y }; }); }
}
static void draw_tabs(float x0, float w, float y) {
    const float pad = 12;
    ui.line(x0, y + 43.5f, x0 + w, y + 43.5f, T.border);
    std::vector<int> keys = groups_shown(), ids;
    std::vector<wstr> names;
    std::vector<float> ws;
    for (int k : keys) {
        std::vector<int> pages = pages_shown(GROUPS[k]);
        names.push_back(pages.size() == 1 ? TAB_NAMES[pages[0]] : GROUPS[k].name);
        ws.push_back(ui.text_w(names.back(), F_BODY_B) + pad * 2);
        ids.push_back(uid("tab", k));
    }
    int lifted;
    std::vector<float> xs = strip_layout(STRIP_TABS, keys, ids, ws, x0 + PAD - pad, lifted);   // the first name lines up with the content
    auto draw = [&](int n) {
        int k = keys[n];
        bool on = false, changed = false;
        for (int t : pages_shown(GROUPS[k])) { on = on || A.tab == t; changed = changed || (cat_of_tab(t) >= 0 && cat_changed(cat_of_tab(t))); }
        if (on) g_last_page[k] = A.tab;
        R tr(xs[n], y, ws[n], 44);
        bool hot = ui.hit(ids[n], tr);
        if (n == lifted) { ui.fill(R(tr.x, tr.y + 4, tr.w, 36), T.surf2, 6); ui.stroke(R(tr.x, tr.y + 4, tr.w, 36), T.border2, 6); hot = true; }
        ui.text(R(tr.x + pad, y, tr.w - pad * 2 + 2, 44), names[n], F_BODY_B, on ? T.text : hot ? mix(T.text, T.text2, 0.4f) : T.text2);
        if (changed) ui.circle(tr.r() - pad + 4, y + 14, 2.5f, T.acc);
        if (on) ui.fill(R(tr.x + pad - 2, y + 41, tr.w - pad * 2 + 4, 3), T.acc, 1.5f);
        strip_menu(STRIP_TABS, k, ids[n]);
        if (ui.take_click(ids[n])) ui.defer([k] { open_group(k); });
        if (A.shot) A.spots.push_back({ L"tab " + names[n], tr });
    };
    for (int n = 0; n < (int)keys.size(); ++n) if (n != lifted) draw(n);
    if (lifted >= 0) draw(lifted);
}
static float draw_pages(float x, float y) {   // the page switch of the group in use
    std::vector<int> pages = strip_keys(STRIP_PAGES), ids;
    if (pages.size() < 2) return y;
    std::vector<wstr> labels;
    std::vector<float> ws;
    for (int t : pages) { labels.push_back(TAB_NAMES[t]); ids.push_back(uid("page", t)); ws.push_back(seg_item_w(labels.back())); }
    int lifted;
    std::vector<float> xs = strip_layout(STRIP_PAGES, pages, ids, ws, x + 2, lifted);
    seg_frame(R(x, y, seg_w(labels), SEG_H));
    auto draw = [&](int n) {
        R s(xs[n], y + 2, ws[n], SEG_H - 4);
        if (n == lifted) { ui.fill(s, T.hover, 6); ui.stroke(s, T.border2, 6); }
        seg_item(ids[n], s, labels[n], pages[n] == A.tab, true);
        strip_menu(STRIP_PAGES, pages[n], ids[n]);
        if (ui.take_click(ids[n])) go_tab(pages[n]);
        if (A.shot) A.spots.push_back({ L"page " + labels[n], s });
    };
    for (int n = 0; n < (int)pages.size(); ++n) if (n != lifted) draw(n);
    if (lifted >= 0) draw(lifted);
    return y + SEG_H + 20;
}
// The order with this strip back to the usual one. The pages under the other tabs stay as they are.
static std::vector<wstr> usual_order(int strip) {
    std::vector<wstr> o = order_of(strip), names;
    if (strip == STRIP_TABS) return all_names(strip);
    for (int t : GROUPS[group_of(A.tab)].pages) names.push_back(TAB_NAMES[t]);
    size_t n = 0;
    for (auto& s : o) if (std::find(names.begin(), names.end(), s) != names.end()) s = names[n++];
    return o;
}
// Move left, Move right, Usual order: the same as dragging, without it.
static void draw_tab_menu() {
    TabMenu m = A.tab_menu;
    std::vector<int> keys = strip_keys(m.strip);
    int at = (int)(std::find(keys.begin(), keys.end(), m.key) - keys.begin()), n = (int)keys.size();
    ui.layer = 1;
    R all(0, 0, ui.W, ui.H);
    ui.hit(uid("tabmenubg"), all, false);
    if (ui.take_click(uid("tabmenubg")) || ui.take_rclick(uid("tabmenubg")) || at == n) ui.defer([] { A.tab_menu = TabMenu(); });
    static const wchar_t* ITEMS[] = { L"Move left", L"Move right", L"Usual order" };
    float w = 150;
    R r(std::min(m.x, ui.W - w - 8), std::min(m.y, ui.H - 116), w, 3 * 34 + 8);
    ui.fill(R(r.x, r.y + 3, r.w, r.h), rgb(0x000000, T.dark ? 0.35f : 0.12f), 8);
    ui.fill(r, T.surf2, 8); ui.stroke(r, T.border2, 8);
    ui.hit(uid("tabmenucard"), r, false);
    for (int i = 0; i < 3; ++i) {
        R row(r.x + 4, r.y + 4 + i * 34, r.w - 8, 34);
        bool en = i == 0 ? at > 0 : i == 1 ? at < n - 1 : order_of(m.strip) != usual_order(m.strip);
        int id = uid("tabmenu", i);
        if (en && ui.hit(id, row)) ui.fill(row, T.hover, 6);
        ui.text(R(row.x + 12, row.y, row.w - 16, row.h), ITEMS[i], F_BODY, en ? T.text : T.text3);
        if (en && ui.take_click(id)) ui.defer([=] {
            if (i < 2) move_tab(m.strip, m.key, at + (i ? 1 : -1));
            else {
                auto o = A.order[m.strip] = usual_order(m.strip);
                save_tab_order(ORDER_KEYS[m.strip], o == all_names(m.strip) ? std::vector<wstr>() : o);
            }
            A.tab_menu = TabMenu();
        });
    }
    ui.layer = 0;
}
// ---------------------------------------------------------------- presets
struct PresetCard { int profile; const wchar_t* text; const wchar_t* note; };
static std::vector<PresetCard> preset_cards(const Game& g) {
    static const PresetCard OFF = { P_GAME, L"Surreal changes nothing. The game runs as it shipped.", L"To start over" };
    if (g.unreal()) return { OFF,
        { P_FIXES, L"Less stutter, no motion blur or lens effects. Otherwise it looks the same.", L"Hardly any cost" },
        { P_STUTTER, L"The strongest stutter fixes, picked for your graphics card, memory and processor.", L"For games that hitch" },
        { P_RECOMMENDED, L"The fixes, plus better shadows, detail and lighting where they are worth it.", L"A good first choice" },
        { P_MAX, L"Everything at its highest, past the game's own menus.", L"Costs frame rate" } };
    if (engine_has_tweaks(g)) return { OFF, g.engine == E_UNITY
        ? PresetCard{ P_RECOMMENDED, L"Stutter and input-lag fixes. Looks the same. Experimental options stay off.", L"A good first choice" }
        : PresetCard{ P_RECOMMENDED, L"Smoother frame pacing and an even frame-rate cap. Turns motion blur off.", L"A good first choice" } };
    return {};
}
static const wchar_t* const OWN_MIX = L"Your own mix. Pick a preset to start again from it.";
// The cards in rows as wide as fit. Returns their height.
static float draw_preset_cards(float x, float y, float w, const char* id) {
    auto cards = preset_cards(*G());
    int prof = detect_profile(A.s, *G(), A.caps), n = (int)cards.size();
    const float gap = 10, pad = 12;
    int cols = std::max(1, std::min(n, (int)((w + gap) / (150 + gap))));
    float cw = std::min(300.f, (w - gap * (cols - 1)) / cols), th = 0;
    for (auto& c : cards) th = std::max(th, ui.text_h(c.text, F_SMALL, cw - pad * 2));
    float ch = pad + 24 + 6 + th + 14 + 18 + pad;
    for (int i = 0; i < n; ++i) {
        auto& c = cards[i];
        R r(x + (i % cols) * (cw + gap), y + (i / cols) * (ch + gap), cw, ch);
        int hid = uid(id, c.profile);
        bool on = c.profile == prof, hot = !A.busy && ui.hit(hid, r);
        card(r, hot);
        if (on) { ui.fill(r, SEL_BG(), 12); ui.stroke(r, T.acc, 12, 1.5f); }
        ui.text(R(r.x + pad, r.y + pad, cw - pad * 2, 24), PROFILE_NAMES[c.profile], F_H3, on ? SEL_FG() : T.text);
        ui.text(R(r.x + pad, r.y + pad + 30, cw - pad * 2, th + 2), c.text, F_SMALL, T.text2, A_LEFT, true);
        ui.text(R(r.x + pad, r.b() - pad - 18, cw - pad * 2, 18), on ? L"Selected" : c.note, F_SMALL, on ? SEL_FG() : T.text3);
        if (A.shot) A.spots.push_back({ wstr(L"preset ") + PROFILE_NAMES[c.profile], r });
        if (!A.busy && ui.take_click(hid)) ui.defer([p = c.profile, on] { A.presets_open = false; if (!on) set_profile(p); });
    }
    int rows = (n + cols - 1) / cols;
    return rows * ch + (rows - 1) * gap;
}
// What the cards can't say: this PC, a custom mix, lines of the user's own.
static wstr preset_note() {
    Game& g = *G();
    int prof = detect_profile(A.s, g, A.caps);
    if (prof == P_STUTTER) return L"Picked for this PC" + this_pc_text() + L".";
    if (prof == P_CUSTOM) return wstr(L"Custom. ") + OWN_MIX;
    if (prof == P_GAME && g.unreal() && A.my.have && !A.mys.surreal) return A.mys.mine_off ? L"Your saved lines are switched off: see My setup." : L"My setup is in the game. Pick a preset to use Surreal's instead.";
    if (prof == P_GAME && g.unreal() && A.my_now > 0) return L"Your own lines are in the game too. My setup can save them.";
    return wstr();
}
static float draw_presets(float x, float y, float w) {   // on Overview
    if (preset_cards(*G()).empty()) return y;
    ui.text(R(x, y, w, 24), L"Choose what Surreal does for this game", F_H3, T.text);
    y += 34;
    y += draw_preset_cards(x, y, w, "preset") + 10;
    wstr note = preset_note();
    if (!note.empty()) { float h = ui.text_h(note, F_SMALL, w); ui.text(R(x, y, w, h + 2), note, F_SMALL, T.text2, A_LEFT, true); y += h + 6; }
    return y + 10;
}
static float draw_preset_bar(float x, float y, float w) {   // on the other tabs
    auto cards = preset_cards(*G());
    if (cards.empty()) return y;
    int prof = detect_profile(A.s, *G(), A.caps);
    wstr text = prof == P_GAME ? preset_note() : wstr(OWN_MIX);   // My setup or lines of the user's own can be in the game with Off
    if (text.empty() || prof != P_GAME) for (auto& c : cards) if (c.profile == prof) text = c.text;
    float bw = btn_w(L"Change preset", false), tw = w - bw - 56;
    float th = ui.text_h(text, F_SMALL, tw), h = 14 + 24 + 4 + th + 14;
    R r(x, y, w, h);   // looks like the selected card on Overview
    ui.mark("card", r);
    ui.fill(r, SEL_BG(), 12); ui.stroke(r, T.acc, 12, 1.5f);
    ui.text(R(x + 20, y + 13, tw, 24), wstr(L"Preset: ") + PROFILE_NAMES[prof], F_H3, SEL_FG());
    ui.text(R(x + 20, y + 41, tw, th + 2), text, F_SMALL, T.text2, A_LEFT, true);
    R br(x + w - 20 - bw, y + (h - BTN_H) / 2, bw, BTN_H);
    if (A.shot) A.spots.push_back({ L"change preset", br });
    if (button(uid("changepreset"), br, L"Change preset", K_SECONDARY, -1, !A.busy)) ui.defer([] { A.presets_open = true; });
    return y + h + 20;
}
static void draw_presets_over() {   // opened from that bar
    ui.layer = 1;
    R all(0, 0, ui.W, ui.H);
    ui.fill(all, rgb(0x000000, T.dark ? 0.6f : 0.35f));
    ui.hit(uid("presetsbg"), all, false);
    if (ui.take_click(uid("presetsbg"))) ui.defer([] { A.presets_open = false; });
    static float h = 260;   // measured while drawing
    float w = std::min(ui.W - 64, 980.f);
    R r((ui.W - w) / 2, std::max(8.f, (ui.H - h) / 2), w, h);
    ui.fill(R(r.x, r.y + 8, r.w, r.h), rgb(0x000000, 0.3f), 14);
    ui.fill(r, T.surf, 14); ui.stroke(r, T.border2, 14);
    ui.hit(uid("presetscard"), r, false);
    ui.text(R(r.x + 24, r.y + 20, w - 48, 30), L"Choose what Surreal does for this game", F_H2, T.text);
    float y = r.y + 64;
    y += draw_preset_cards(r.x + 24, y, w - 48, "presetover") + 16;
    float bw = btn_w(L"Close", false);
    if (button(uid("presetsclose"), R(r.r() - 24 - bw, y, bw, BTN_H), L"Close", K_SECONDARY)) ui.defer([] { A.presets_open = false; });
    float need = y + BTN_H + 20 - r.y;
    if (std::fabs(need - h) > 0.5f) { h = need; ui.defer([] {}); }
    ui.layer = 0;
}
static float draw_header(float x0, float w) {
    Game& g = *G();
    R hero(x0, 0, w, HERO);
    art_tile(g, hero, 0, true);
    if (T.dark) {
        ui.gradient_v(hero, alpha(T.bg, 0.25f), alpha(T.bg, 1.f));
        ui.gradient_h(hero, alpha(T.bg, 0.8f), alpha(T.bg, 0.1f));
    } else {
        ui.gradient_v(hero, alpha(T.bg, 0.15f), alpha(T.bg, 1.f));
        ui.gradient_h(hero, alpha(T.bg, 0.92f), alpha(T.bg, 0.25f));
    }
    float tx = x0 + PAD;
    // actions, bottom-aligned with the meta line
    float pw = play_w();
    R pr(x0 + w - PAD - pw, HERO - 50, pw, BTN_H);
    play_button(pr);
    R fr(pr.x - 8 - BTN_H, pr.y, BTN_H, BTN_H);
    if (icon_button(uid("openfolder"), fr, I_FOLDER, !g.config_dir.empty())) ui.defer([] { Game* g = G(); if (g) { mkdirs(g->config_dir); open_shell(g->config_dir); } });
    float tw = fr.x - tx - 16;
    ui.text(R(tx, HERO - 82, tw, 38), g.name, F_TITLE, T.text);
    const wchar_t* dot = L"   \x00B7   ";
    wstr meta = g.unreal() ? L"Unreal Engine " + g.ver_text() + (g.ver_guessed ? L" (estimated)" : L"") : g.engine_name();
    if (!g.store_text().empty()) meta += dot + g.store_text();
    meta += g.anticheat.empty() ? dot + wstr(L"No anti-cheat") : dot + g.anticheat;
    if (g.unreal()) meta += g.config_confirmed ? wstr() : dot + wstr(L"Settings folder not confirmed");
    else if (g.engine == E_UNITY) meta += dot + wstr(is_file(g.data_dir + L"boot.config") ? L"Settings file found" : is_dir(g.data_dir) ? L"Data folder found" : L"Data folder not found");
    else if (ishimura_game(g)) meta += dot + wstr(A.ish.installed ? L"Ishimura Patch installed" : L"Ishimura Patch not installed");
    else if (!engine_has_tweaks(g)) meta += dot + wstr(L"Stutter check only");
    ui.text(R(tx, HERO - 40, tw, 20), meta, F_SMALL, T.text2);
    g_tabs_y = HERO + 8;
    draw_tabs(x0, w, g_tabs_y);
    float y = g_tabs_y + 44 + 24;
    if (A.tab != TAB_OVERVIEW) y = draw_preset_bar(tx, y, std::min(w - 2 * PAD, 1040.f));
    return draw_pages(tx, y);
}
// Shown once the hero scrolls away: a compact bar with the title and Play, and the tab strip under it.
static float draw_sticky(float x0, float w) {
    float bar = 56;
    if (A.body_scroll < HERO - bar) return 0;
    Game& g = *G();
    bool tabs = A.body_scroll > g_tabs_y - bar;
    float h = bar + (tabs ? 44 : 0);
    ui.hit(uid("stickybg"), R(x0, 0, w, h), false);   // keeps clicks and tooltips off the content underneath
    if (R(x0, 0, w, h).has(ui.mx, ui.my)) A.tip.clear();
    ui.fill(R(x0, 0, w, bar), T.side);
    ui.text(R(x0 + PAD, 0, w - 2 * PAD - 200, bar), g.name, F_H3, T.text);
    float pw = play_w();
    play_button(R(x0 + w - PAD - pw, 12, pw, BTN_H));
    if (tabs) { ui.fill(R(x0, bar, w, 44), T.bg); draw_tabs(x0, w, bar); }
    else ui.line(x0, bar - 0.5f, x0 + w, bar - 0.5f, T.border);
    return h;
}

// ---------------------------------------------------------------- tweak rows
static wstr flags_note(const Tweak& t) {
    wstr n;
    if (t.flags & F_COSTLY) n += L"Costs frame rate. ";
    if (t.flags & F_MENU) n += L"Replaces the game's own menu setting. ";
    if (t.flags & F_RISKY) n += L"Can change how the game plays. ";
    if (t.flags & F_LIVE) n += L"Needs the in-game check (Verify). ";
    if (t.flags & F_LAG) n += L"Adds a little input lag. ";
    if (t.flags & F_DLSS) n += L"Needs DLSS: with another upscaler, reflections and shadows get grainy. ";
    if (t.flags & F_ARGS) n += L"Only works when you start the game with Play here. ";
    return trim(n);
}
// The choices this game can use; the others aren't drawn.
static std::vector<int> choices_shown(const Tweak& t) { std::vector<int> v; for (int i = 0; i < t.count(); ++i) if (choice_usable(t, i, *G())) v.push_back(i); return v; }
static std::vector<wstr> choice_labels(const Tweak& t) { std::vector<wstr> l; for (int i : choices_shown(t)) l.push_back(t.ch[i].label); return l; }
static bool use_toggle(const Tweak& t) { return t.count() == 2 && ieq(t.ch[1].label, L"On"); }
static float name_x(const Tweak& t) { return needs_rt_lighting(t) ? 24.f : 0.f; }
// One row: the name, its control in the tab's column, tags under the name, and the text under the control.
// Room for a later mark (EeK): 17 left of the column, 14 after each choice, and a 16-tall word under the control.
static const float MARK_W = 17, MARK_H = 16;
struct RowText { wstr note; bool why = false, beside = false; float dh = 0, nh = 0, h = 0; };
static RowText row_text(const Tweak& t, float tw, const Availability& a) {
    RowText o;
    o.why = !a.why.empty();
    o.note = o.why ? a.why : flags_note(t);
    o.dh = ui.text_h(t.desc, F_SMALL, tw);
    float dw = ui.text_w(t.desc, F_SMALL);
    o.beside = !o.note.empty() && dw + 36 + ui.text_w(o.note, F_SMALL) + 2 <= tw;
    if (!o.note.empty() && !o.beside) o.nh = 4 + ui.text_h(o.note, F_SMALL, tw - 20);
    o.h = 14 + BTN_H + 2 + MARK_H + o.dh + o.nh + 14;
    return o;
}
static void draw_row(const Tweak& t, R r, float col, const Availability& a, const RowText& rt, bool last) {
    Game& g = *G();
    bool usable = a.usable && !A.busy, changed = tweak_changed(t);
    int ch = effective_choice(t, A.s, g, A.caps);
    if (changed) ui.fill(R(r.x + 4, r.y + 12, 3, r.h - 24), T.acc, 2);
    float x = r.x + 20 + name_x(t), y = r.y + 14, tw = r.r() - 20 - col;
    const Tweak* tp = &t;
    if (use_toggle(t)) {
        if (switch_row(uid(t.id), x, y, col, t.title, ch > 0, usable, t.ch[0].label)) { int v = ch > 0 ? 0 : 1; ui.defer([tp, v] { set_pick(*tp, v); }); }
    } else {
        row_name(x, y, t.title, usable);
        auto shown = choices_shown(t);
        auto labels = choice_labels(t);
        int at = usable ? (int)(std::find(shown.begin(), shown.end(), ch) - shown.begin()) : 0;
        int c = segmented(uid(t.id), R(col, y, seg_w(labels), SEG_H), labels, at, usable);
        if (c >= 0 && c != at) ui.defer([tp, ch = shown[c]] { set_pick(*tp, ch); });
    }
    ui.mark("rated", R(x, y, 0, 0));
    float px = x, py = y + BTN_H + 2;
    auto tag = [&](const wchar_t* label, Col fg, Col bg) {
        if (px > x && px + ui.text_w(label, F_CAPS) + 14 > col - 8) { px = x; py += 24; }
        px += pill(px, py, label, fg, bg) + 6;
    };
    if (t.flags & F_EXPERIMENTAL) tag(L"Experimental", T.warn, T.warn_bg);
    if (changed) tag(L"Changed", rgb(T.dark ? 0xB9BEFF : 0x3D43C9), rgb(T.dark ? 0x272B4A : 0xE8E9FD));
    y += BTN_H + 2 + MARK_H;
    ui.text(R(col, y, tw, 400), t.desc, F_SMALL, usable ? T.text2 : T.text3, A_LEFT, true);
    if (!rt.note.empty()) {
        float nx = rt.beside ? col + ui.text_w(t.desc, F_SMALL) + 16 : col, ny = rt.beside ? y : y + rt.dh + 4;
        ui.icon(rt.why ? (a.usable ? I_QUESTION : I_DASH) : I_INFO, nx + 6, ny + 8, 11, T.text3);
        ui.text(R(nx + 20, ny, rt.beside ? ui.text_w(rt.note, F_SMALL) + 2 : tw - 20, 400), rt.note, F_SMALL, T.text3, A_LEFT, true);
    }
    if (!last) ui.line(r.x + 20, r.b() - 0.5f, r.r() - 20, r.b() - 0.5f, T.border);
}
// Draws one category's rows grouped; returns the new y.
static float draw_cat(int cat, float x, float y, float w) {
    Game& g = *G();
    struct Row { const Tweak* t; Availability a; };
    std::vector<std::pair<const wchar_t*, std::vector<Row>>> groups;
    float names = 0;
    for (int i = 0; i < TWEAK_COUNT; ++i) {
        const Tweak& t = TWEAKS[i];
        if (t.cat != cat) continue;
        if (!row_shown(t)) continue;
        Availability a = tweak_available(t, g, A.caps);
        auto gr = std::find_if(groups.begin(), groups.end(), [&](auto& q) { return !wcscmp(q.first, t.group); });
        if (gr == groups.end()) { groups.push_back({ t.group, {} }); gr = groups.end() - 1; }
        gr->second.push_back({ &t, a });
        names = std::max(names, name_x(t) + ui.text_w(t.title, F_BODY_B));
    }
    float col = x + 20 + names + 14 + MARK_W;
    for (auto& gr : groups) {
        auto& rows = gr.second;
        int rt = 0; for (auto& q : rows) if (q.t->needs & (N_RT | N_HWRT_LUMEN)) ++rt;
        caps_label(x, y, gr.first);
        if (rt) {
            wstr need = rt == (int)rows.size() ? L"Needs a ray-tracing graphics card" : L"Ray-traced options need a ray-tracing graphics card";
            ui.text(R(x + w - 400, y - 1, 400, 18), need, F_SMALL, T.text3, A_RIGHT);
        }
        y += 24;
        float total = 0;
        std::vector<RowText> texts;
        for (auto& q : rows) { texts.push_back(row_text(*q.t, x + w - 20 - col, q.a)); total += texts.back().h; }
        card(R(x, y, w, total));
        float ry = y;
        for (size_t k = 0; k < rows.size(); ++k) { draw_row(*rows[k].t, R(x, ry, w, texts[k].h), col, rows[k].a, texts[k], k + 1 == rows.size()); ry += texts[k].h; }
        y += total + 24;
    }
    if (groups.empty()) { ui.text(R(x, y, w, 40), cat == C_LIGHTING ? L"This game has no ray tracing to change." : L"Nothing here applies to this game.", F_BODY, T.text3); y += 40; }
    return y;
}

// ---------------------------------------------------------------- overview
static wstr report_counts(const Report& r) {
    wstr s = fmt(L"%d confirmed", r.confirmed);
    if (r.overridden) s += fmt(L"  \x00B7  %d overridden", r.overridden);
    if (r.absent) s += fmt(L"  \x00B7  %d not in this game's engine", r.absent);
    if (r.unchecked) s += fmt(L"  \x00B7  %d not checked", r.unchecked);
    return s;
}
// One banner per tab: the anti-cheat note joins whichever banner shows.
static void verify_banner(float x, float& y, float w) {
    Game& g = *G();
    int pend = pending_count();
    const Report& r = A.report;
    bool clicked = false;
    wstr ac = g.anticheat.empty() ? L"" : L"\n" + g.anticheat + L" is in this game, so Surreal only edits settings files, never the game itself."
              + wstr(!g.unreal() && g.store == ST_STEAM ? L" After Steam verifies the game's files, apply again." : L"");
    auto go_verify = [&] { if (clicked) ui.defer([] { A.tab = TAB_VERIFY; A.body_scroll = 0; }); };
    if (!g.unreal()) {
        if (!engine_has_tweaks(g)) return;
        wstr where = g.engine == E_UNITY ? L"the game's boot.config and its start-up options" : A.ish.installed ? L"the game's user.cfg and Ishimura Patch's settings" : L"the game's user.cfg";
        if (!A.applied_ever) { if (pend) y += banner(x, y, w, 0, L"Not applied yet", fmt(L"%d %s ready. Apply writes to ", pend, pend == 1 ? L"change" : L"changes") + where + L" and keeps a backup." + ac) + 12; return; }
        if (pend) {
            y += banner(x, y, w, 0, fmt(L"%d %s not applied yet", pend, pend == 1 ? L"change" : L"changes"),
                L"The game still has what you applied on " + time_text(A.applied_when) + L"." + ac) + 12;
            return;
        }
        if (!r.ini_intact) { y += banner(x, y, w, 3, L"A game update replaced Surreal's settings", L"Apply again to put them back." + ac) + 12; return; }
        bool verify_tab = A.tab == TAB_VERIFY;
        if (g.engine == E_UNITY) {
            if (!r.have) y += banner(x, y, w, 1, L"Applied " + time_text(A.applied_when), L"Start the game with Play here. Surreal checks the result when it closes." + ac) + 12;
            else if (r.overridden) {
                y += banner(x, y, w, 2, fmt(L"%d %s take effect", r.overridden, r.overridden == 1 ? L"setting didn't" : L"settings didn't"),
                    L"From " + r.source + L", " + time_text(r.when) + L". See the report for why." + ac, verify_tab ? L"" : L"See report", uid("goverify"), &clicked) + 12;
                go_verify();
            } else {
                y += banner(x, y, w, 1, L"Checked in the game's log", L"From " + r.source + L", " + time_text(r.when) + L": " + report_counts(r) + L"." + ac, verify_tab ? L"" : L"See report", uid("goverify"), &clicked) + 12;
                go_verify();
            }
            return;
        }
        const wstr& res = A.proof_result;
        if (res == L"yes") y += banner(x, y, w, 1, L"Applied " + time_text(A.applied_when), L"The proof test showed that the game reads Surreal's file." + ac) + 12;
        else if (res == L"no") y += banner(x, y, w, 3, L"This game ignores user.cfg", L"So these settings do nothing. The stutter check and tools still work." + wstr(A.ish.installed ? L" Ishimura Patch's settings still apply." : L"") + ac) + 12;
        else { y += banner(x, y, w, 2, L"Not confirmed yet", L"Newer Frostbite games can ignore this file. Run the proof test under Verify to check." + ac, verify_tab ? L"" : L"Open Verify", uid("goverify"), &clicked) + 12; go_verify(); }
        return;
    }
    if (!g.config_confirmed) {
        y += banner(x, y, w, 2, L"Start the game once so Surreal can find its settings",
            L"Get to the main menu, then close the game." + ac,
            L"Start and find it", uid("findcfg"), &clicked) + 12;
        if (clicked) ui.defer([] { find_config_by_launching(); });
        return;
    }
    if (!A.applied_ever) {
        if (pend) y += banner(x, y, w, 0, L"Not applied yet",
            fmt(L"%d %s ready. Apply keeps a backup.", pend, pend == 1 ? L"change" : L"changes") + ac) + 12;
        return;
    }
    if (pend) {
        y += banner(x, y, w, 0, fmt(L"%d %s not applied yet", pend, pend == 1 ? L"change" : L"changes"),
            L"The game still has what you applied on " + time_text(A.applied_when) + L"." + ac) + 12;
        return;
    }
    if (!r.ini_intact) {
        y += banner(x, y, w, 3, L"The game removed Surreal's settings",
            L"Turn on Lock settings file under Verify, then apply again." + ac,
            L"Open Verify", uid("goverify"), &clicked) + 12;
        go_verify();
        return;
    }
    if (!r.have) {
        y += banner(x, y, w, 1, L"Applied " + time_text(A.applied_when),
            L"Start the game once. Surreal checks what took effect when it closes." + ac,
            A.tab == TAB_VERIFY ? L"" : L"Open Verify", uid("goverify"), &clicked) + 12;
        go_verify();
        return;
    }
    wstr from = L"From " + r.source + L", " + time_text(r.when) + L": " + report_counts(r) + L".";
    if (r.overridden) {
        y += banner(x, y, w, 2, fmt(L"%d %s overridden by the game", r.overridden, r.overridden == 1 ? L"setting is" : L"settings are"),
            from + (A.s.live ? wstr(L" Start the game again to check once more.") : wstr(live_allowed(g) ? L" The in-game check can hold them." : L" Change them in the game's menu.")) + ac,
            A.tab == TAB_VERIFY ? L"" : L"See report", uid("goverify"), &clicked) + 12;
    } else {
        y += banner(x, y, w, 1, L"Verified in the running game", from + ac, A.tab == TAB_VERIFY ? L"" : L"See report", uid("goverify"), &clicked) + 12;
    }
    go_verify();
}
static float cap_item(float x, float y, float w, const wstr& label, int tri, const wstr& yes, const wstr& no) {
    Icon ic = tri == T_YES ? I_CHECK : tri == T_NO ? I_DASH : I_QUESTION;
    Col c = tri == T_YES ? T.ok : T.text3;
    ui.circle(x + 12, y + 14, 12, tri == T_YES ? T.ok_bg : T.surf2);
    ui.icon(ic, x + 12, y + 14, 11, c, 1.8f);
    ui.text(R(x + 40, y + 2, w - 40, 20), label, F_BODY_B, T.text);
    ui.text(R(x + 40, y + 21, w - 40, 18), tri == T_YES ? yes : tri == T_NO ? no : wstr(L"Not checked yet"), F_SMALL, T.text3);
    return 48;
}
// A row in a found/where card: round icon, title, one line of detail.
static float fact_row(float x, float y, float w, Icon ic, int state, const wstr& t, const wstr& d) {
    Col c = state == 1 ? T.ok : state == 2 ? T.warn : T.text3;
    ui.circle(x + 12, y + 14, 12, state == 1 ? T.ok_bg : state == 2 ? T.warn_bg : T.surf2);
    ui.icon(ic, x + 12, y + 14, 12, c);
    ui.text(R(x + 40, y + 2, w - 40, 20), t, F_BODY_B, T.text);
    float dh = ui.text(R(x + 40, y + 21, w - 40, 200), d, F_SMALL, T.text3, A_LEFT, true);
    return std::max(48.f, 21 + dh + 12);
}
static float fact_h(float w, const wstr& d) { return std::max(48.f, 21 + ui.text_h(d, F_SMALL, w - 40) + 12); }
// A category on Overview: how many of its settings are on. A click opens its tab.
static void cat_card(const R& r, int i, int cat, Icon ic, const wchar_t* unit, const wstr& blurb) {
    int id = uid("ovcard", i);
    card(r, ui.hit(id, r));
    int n = active_count(cat);
    float o = n ? 1.f : 0.6f;
    ui.circle(r.x + 34, r.y + 30, 14, alpha(T.acc, 0.14f * o));
    ui.icon(ic, r.x + 34, r.y + 30, 15, alpha(T.acc, o));
    if (cat_changed(cat)) ui.circle(r.r() - 18, r.y + 18, 3.5f, T.acc);
    ui.text(R(r.x + 60, r.y + 18, r.w - 68, 24), cat_name(cat), F_H3, T.text);
    if (n) {
        wstr ns = fmt(L"%d", n);
        float nw = ui.text_w(ns, F_BIG);
        ui.text(R(r.x + 20, r.y + 44, nw + 4, 40), ns, F_BIG, T.text);
        ui.text(R(r.x + 26 + nw, r.y + 56, r.w - nw - 38, 24), unit, F_SMALL, T.text2);
    } else ui.text(R(r.x + 20, r.y + 44, r.w - 40, 40), L"None yet", F_H3, alpha(T.text2, 0.6f));
    ui.text(R(r.x + 20, r.y + 86, r.w - 32, 34), blurb, F_SMALL, alpha(T.text3, o), A_LEFT, true);
    if (ui.take_click(id)) go_tab(tab_of_cat(cat));
}
static void draw_overview_other(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    verify_banner(x, y, w);
    y += 12;
    struct C { int cat; Icon ic; const wchar_t* unit; wstr blurb; };
    std::vector<C> cs;
    wstr missing;
    for (int k = 0; k < C_UPSCALER; ++k) {   // the Upscaler tab says itself what it found
        if (!tab_count_for(g, k)) { if (!missing.empty()) missing += L", "; missing += cat_name(k); continue; }
        Icon ic = k == C_STUTTER ? I_BOLT : k == C_CLARITY ? I_EYE : k == C_QUALITY ? I_SPARK : k == C_LIGHTING ? I_SUN : I_TARGET;
        wstr b;
        if (g.engine == E_UNITY) b = k == C_STUTTER ? L"Processor load and graphics mode." : L"Fullscreen mode and which screen the game opens on.";
        else b = k == C_STUTTER ? (A.ish.installed ? L"Frame pacing, frame-rate cap and Ishimura Patch." : L"Frame pacing and frame-rate cap.") : k == C_CLARITY ? L"Motion blur." : L"Triple buffering.";
        cs.push_back({ k, ic, k == C_STUTTER || k == C_INPUT || k == C_CLARITY ? L"on" : L"changed", b });
    }
    if (!cs.empty()) {
        int cols = (int)std::max<size_t>(cs.size(), 3);
        float gap = 12, cwid = (w - gap * (cols - 1)) / cols, ch = 130;
        for (size_t i = 0; i < cs.size(); ++i) {
            cat_card(R(x + i * (cwid + gap), y, cwid, ch), (int)i, cs[i].cat, cs[i].ic, cs[i].unit, cs[i].blurb);
        }
        y += ch + 10;
        wstr m = L"Surreal can't change this game's settings for " + missing + L".";
        y += ui.text(R(x, y, w, 60), m, F_SMALL, T.text3, A_LEFT, true) + 18;
    } else {
        // Nothing to change: lead with the measurement.
        wstr body = L"Play for one minute and Surreal counts the hitches.";
        float bh = ui.text_h(body, F_SMALL, w - 80);
        float h = 16 + 24 + bh + 14 + BTN_H + 18;
        card(R(x, y, w, h));
        card_head(x, y, I_BOLT, L"Measure stutter");
        ui.text(R(x + 60, y + 42, w - 80, bh + 2), body, F_SMALL, T.text2, A_LEFT, true);
        if (button(uid("ovmeasure"), R(x + 60, y + h - 50, btn_w(L"Measure one minute", true), BTN_H), L"Measure one minute", K_PRIMARY, I_PLAY)) ui.defer([] { A.tab = TAB_VERIFY; A.body_scroll = 0; measure_flow(); });
        y += h + 12;
    }
    // What Surreal found
    struct F { Icon ic; int st; wstr t, d; };
    std::vector<F> fs;
    if (g.engine == E_UNITY) {
        fs.push_back({ I_INFO, 1, g.engine_name(), g.eng_text.empty() ? L"Version not found in the game's files." : L"Version " + g.eng_text + L", read from the game's files." });
        if (A.ulog.have && !A.ulog.api.empty()) fs.push_back({ I_SPARK, 1, L"Last used " + A.ulog.api, L"From the game's log, " + time_text(A.ulog.when) + L"." });
        else fs.push_back({ I_SPARK, 0, L"Graphics mode not known yet", L"Start the game once; Surreal reads its log when it closes." });
    } else if (g.engine == E_FROSTBITE) {
        bool cfg = is_file(other_file_path(g, L"UserCfg"));
        fs.push_back({ I_INFO, cfg ? 1 : 0, cfg ? L"user.cfg is there" : L"No user.cfg yet", cfg ? L"Next to the game's program." : L"Surreal creates it when you apply." });
        if (ishimura_game(g)) {
            if (!A.ish.installed) fs.push_back({ I_TOOL, 0, L"Ishimura Patch: not installed", L"A free community fix for Dead Space stutter. See Tools." });
            else fs.push_back({ I_TOOL, A.ish.ran || A.ish.log.empty() ? 1 : 2, L"Ishimura Patch: installed",
                                A.ish.log.empty() ? L"It hasn't run yet." : A.ish.ran ? fmt(L"Loaded last time, %s. %d hitches logged.", time_text(A.ish.log_time).c_str(), A.ish.hitches) : wstr(L"It didn't load last time. See Tools.") });
        }
    } else if (g.engine == E_RE) {
        fs.push_back({ I_TOOL, A.reframework ? 1 : 0, A.reframework ? L"REFramework: found" : L"REFramework: not found", A.reframework ? L"The community mod framework is installed." : L"A free community tool some RE Engine fixes need. See Tools." });
        fs.push_back({ I_BOLT, A.shader_cache.empty() ? 0 : 1, A.shader_cache.empty() ? L"No shader cache yet" : L"Shader cache found", A.shader_cache.empty() ? L"The game makes one on its first start." : L"If stutter started after an update, rebuild it under Tools." });
    } else {
        fs.push_back({ I_INFO, 0, L"Not an engine Surreal has fixes for", L"The stutter check and the upscaler list work with any game." });
    }
    fs.push_back({ I_SPARK, A.upscalers.empty() ? 0 : 1, A.upscalers.empty() ? L"No DLSS, FSR or XeSS files" : fmt(L"%d upscaler files", (int)A.upscalers.size()), A.upscalers.empty() ? L"The game may use its own upscaler." : L"Versions are listed under Upscaler." });
    float iw = w - 40, fh = 16 + 26;
    for (auto& f : fs) fh += fact_h(iw, f.d);
    card(R(x, y, w, fh + 8));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"What Surreal found", F_H3, T.text);
    float fy = y + 52;
    for (auto& f : fs) fy += fact_row(x + 20, fy, iw, f.ic, f.st, f.t, f.d);
    y += fh + 8 + 12;
    // Where changes go
    std::vector<F> ws;
    if (g.engine == E_UNITY) {
        ws.push_back({ I_FOLDER, A.applied_ever ? 1 : 0, L"boot.config in the game's data folder", L"A game update can replace it: Surreal tells you." });
        ws.push_back({ I_PLAY, 0, L"Start-up options", L"Work when you start the game with Play here." });
    } else if (g.engine == E_FROSTBITE) {
        ws.push_back({ I_FOLDER, A.applied_ever ? 1 : 0, L"user.cfg next to the game", L"Newer games may ignore it: run the proof test under Verify." });
        if (A.ish.installed) ws.push_back({ I_TOOL, A.applied_ever ? 1 : 0, L"Ishimura Patch's settings file", L"Only the options you pick change. Restore puts them back." });
    } else {
        ws.push_back({ I_SHIELD, 0, L"Nothing in the game is changed", L"Surreal can measure its stutter." });
    }
    fh = 16 + 26;
    for (auto& f : ws) fh += fact_h(iw, f.d);
    card(R(x, y, w, fh + 8));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"Where changes go", F_H3, T.text);
    fy = y + 52;
    for (auto& f : ws) fy += fact_row(x + 20, fy, iw, f.ic, f.st, f.t, f.d);
    y += fh + 8 + 12;
}
static void draw_overview(float x, float y0, float w, float& y) {
    Game& g = *G();
    if (!g.unreal()) { draw_overview_other(x, y0, w, y); return; }
    y = y0;
    verify_banner(x, y, w);
    y += 12;
    // category cards: one pattern, a big number then "on" or "changed"
    struct C { int cat; Icon ic; const wchar_t* unit; const wchar_t* blurb; };
    C cs[] = {
        { C_STUTTER, I_BOLT, L"on", L"Shaders and memory" },
        { C_CLARITY, I_EYE, L"on", L"Lens effects, blur and sharpness" },
        { C_QUALITY, I_SPARK, L"changed", L"Shadows and detail" },
        { C_UPSCALER, I_TOOL, L"changed", L"DLSS, FSR, XeSS and their quality" },
        { C_LIGHTING, I_SUN, L"changed", L"Ray tracing and reflections" },
        { C_INPUT, I_TARGET, L"on", L"Mouse and frame-rate cap" },
    };
    int cols = w >= 960 ? 6 : 3;
    float gap = 12, cwid = (w - gap * (cols - 1)) / cols;
    float ch = cols == 6 ? 130 : 116;
    for (int i = 0; i < 6; ++i) {
        float cx = x + (i % cols) * (cwid + gap), cy = y + (i / cols) * (ch + gap);
        cat_card(R(cx, cy, cwid, ch), i, cs[i].cat, cs[i].ic, cs[i].unit, cs[i].blurb);
    }
    y += ((6 + cols - 1) / cols) * (ch + gap) + 12;
    // lighting capabilities, two columns
    float lh = g.ue5() ? 16 + 26 + 3 * 52 + 44 : 16 + 26 + 52 + 44;
    R lc(x, y, w, lh);
    card(lc);
    ui.text(R(x + 20, y + 16, w - 40, 24), L"Lighting this game can use", F_H3, T.text);
    float col = (w - 60) / 2, ly = y + 52;
    bool hw_on = hw_lumen_active(A.s, g, A.caps);
    cap_item(x + 20, ly, col, L"Ray tracing built in", A.caps.rt, L"Shipped with ray tracing: upgrades are possible", L"Shipped without it: can't be added from outside");
    if (g.ue5()) {
        cap_item(x + 40 + col, ly, col, L"Dynamic lighting (Lumen)", A.caps.lumen_gi, L"The game uses it", L"The game doesn't use it");
        ly += 52;
        int hwt = A.caps.hw_lumen == T_YES ? T_YES : (hw_on ? T_YES : A.caps.hw_lumen);
        cap_item(x + 20, ly, col, L"Ray-traced lighting", hwt, A.caps.hw_lumen == T_YES ? L"The game already uses it" : L"Turned on by Surreal", A.caps.rt == T_NO ? L"Needs ray tracing built in" : L"Available: turn it on under Lighting");
        cap_item(x + 40 + col, ly, col, L"Dynamic reflections (Lumen)", A.caps.lumen_refl, L"The game uses them", L"Uses older reflections");
        ly += 52;
        cap_item(x + 20, ly, col, L"High-detail geometry (Nanite)", A.caps.nanite, L"The game uses it", L"The game doesn't use it");
        cap_item(x + 40 + col, ly, col, L"High-detail shadows", A.caps.vsm, L"The game uses them", L"Uses classic shadows");
    } else {
        cap_item(x + 40 + col, ly, col, L"Lumen and Nanite", T_NO, L"", L"Unreal Engine 5 only");
    }
    ly += 52;
    wstr src = A.caps.source.empty() ? !live_allowed(g) ? L"Can't be checked in this game." : L"Not checked yet. Turn on the in-game check (Verify) and start the game once."
                                     : L"Checked by " + A.caps.source + L", " + time_text(A.caps.when) + L".";
    ui.text(R(x + 20, ly - 4, w - 40, 36), src, F_SMALL, T.text3, A_LEFT, true);
    y += lh + 12;
    // how settings reach the game
    const LiveState& ls = A.ls;
    float hh = 16 + 26 + 3 * 52 + 8;
    card(R(x, y, w, hh));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"How settings reach the game", F_H3, T.text);
    float hy = y + 52;
    auto layer = [&](Icon ic, const wstr& t, const wstr& d, int state) {
        Col c = state == 1 ? T.ok : state == 2 ? T.warn : T.text3;
        ui.circle(x + 32, hy + 14, 12, state == 1 ? T.ok_bg : state == 2 ? T.warn_bg : T.surf2);
        ui.icon(ic, x + 32, hy + 14, 12, c);
        ui.text(R(x + 60, hy + 2, w - 80, 20), t, F_BODY_B, T.text);
        ui.text(R(x + 60, hy + 21, w - 80, 18), d, F_SMALL, T.text3);
        hy += 52;
    };
    layer(I_LOCK, L"Settings file, " + wstr(A.s.lock_file ? L"locked after writing" : L"not locked"),
          L"The game's last settings layer. Beats its presets and menus.", A.applied_ever ? (A.report.ini_intact ? 1 : 2) : 0);
    layer(I_SHIELD, L"Second settings layer" + wstr(A.s.device_profile ? L"" : L" (off)"),
          L"For games that set the same values themselves.", A.s.device_profile && A.applied_ever ? 1 : 0);
    wstr live_d = !g.anticheat.empty() ? L"Not available with anti-cheat." : !live_allowed(g) ? L"Not available: its helper crashes this game." : ls.installed ? (A.live_err.empty() ? L"Sets every value inside the game and reads it back." : L"The helper reported a problem: " + A.live_err)
                                   : L"Off. Turn it on under Verify.";
    layer(I_TARGET, L"In-game check" + wstr(ls.installed ? L" (on)" : L""), live_d, ls.installed ? (A.live_err.empty() ? 1 : 2) : 0);
    y += hh + 12;
}

// ---------------------------------------------------------------- verify
// A switch inside a grouped card, like the tweak rows: the name, the switch in the card's column and the text under it.
static float option_h(float w, float names, const wstr& body, const wstr& note, const wchar_t* part = nullptr) {
    float tw = w - 40 - names - 14;
    return 14 + BTN_H + 4 + learn_h(tw, body, part) + (note.empty() ? 0 : 6 + ui.text_h(note, F_SMALL, tw)) + 14;
}
static bool option_row(R r, float names, const wstr& title, const wstr& body, bool on, int id, bool enabled, const wstr& note, bool last, const wchar_t* part = nullptr) {
    float col = r.x + 20 + names + 14, tw = r.r() - 20 - col, y = r.y + 14;
    bool clicked = switch_row(id, r.x + 20, y, col, title, on, enabled);
    y += BTN_H + 4;
    y += learn_text(col, y, tw, body, part, enabled ? T.text2 : T.text3);
    if (!note.empty()) ui.text(R(col, y + 6, tw, 400), note, F_SMALL, T.warn, A_LEFT, true);
    if (!last) ui.line(r.x + 20, r.b() - 0.5f, r.r() - 20, r.b() - 0.5f, T.border);
    return clicked;
}
static wstr on_off(const wstr& v) {
    if (A.show_tech) return v;
    if (v == L"1" || ieq(v, L"true")) return L"On";
    if (v == L"0" || ieq(v, L"false")) return L"Off";
    return v;
}
// Stutter check: PresentMon measurements, newest first, with a comparison against other settings.
static void draw_stutter_check(float x, float& y, float w) {
    Game& g = *G();
    const auto& runs = A.runs;
    bool mine = A.measuring && A.measuring_id == g.id;
    wstr body = L"Counts the stutters in one minute of play, with Intel's free PresentMon.";
    float tw = w - 40;
    float bh = ui.text_h(body, F_SMALL, tw);
    int better = 0;
    wstr cmp = run_compare(runs, &better);
    bool has_base = false;
    for (auto& r : runs) if (r.label == SURREAL_OFF) has_base = true;
    if (cmp.empty() && !runs.empty() && !has_base) cmp = L"Measure once with the preset Off too, to compare.";
    size_t shown = std::min<size_t>(runs.size(), 4);
    wstr defs = L"Stutter: a frame 2.5 times longer than its neighbors. Freeze: over 33 ms.";
    float cmp_h = cmp.empty() ? 0 : ui.text_h(cmp, F_BODY_B, tw - 20) + 12;
    float table_h = shown ? 36 + shown * 36.f + 8 + ui.text_h(defs, F_SMALL, tw - 20) + 12 : 0;
    float h = 16 + 24 + bh + 14 + cmp_h + table_h + BTN_H + 16;
    card(R(x, y, w, h));
    ui.text(R(x + 20, y + 16, tw, 20), L"Stutter check", F_BODY_B, T.text);
    ui.text(R(x + 20, y + 40, tw, bh + 2), body, F_SMALL, T.text2, A_LEFT, true);
    float cy = y + 40 + bh + 14;
    if (!cmp.empty()) {
        Col c = better > 0 ? T.ok : better < 0 ? T.warn : T.text2;
        ui.icon(better > 0 ? I_CHECK : better < 0 ? I_WARN : I_INFO, x + 26, cy + 10, 12, c, 1.8f);
        float ch = ui.text(R(x + 40, cy, tw - 20, 200), cmp, F_BODY_B, better ? c : T.text2, A_LEFT, true);
        cy += ch + 12;
    }
    if (shown) {
        bool tech = A.show_tech;
        // When | Settings | Average fps | Slowest 1% | (0.1% low) | Stutters a minute | Freezes
        std::vector<wstr> heads = { L"When", L"Settings", L"Average fps", tech ? L"1% low" : L"Slowest 1%" };
        if (tech) heads.push_back(L"0.1% low");
        heads.push_back(L"Stutters a minute"); heads.push_back(L"Freezes");
        std::vector<float> cw;
        float rest = tw - (tw * 0.18f) - (tw * 0.24f);
        cw.push_back(tw * 0.18f); cw.push_back(tw * 0.24f);
        float all = 0;   // the number columns share the rest by what they hold
        for (size_t i = 2; i < heads.size(); ++i) { cw.push_back(std::max(ui.text_w(caps(heads[i]), F_CAPS), ui.text_w(L"8888 fps", F_SMALL)) + 10); all += cw[i]; }
        for (size_t i = 2; i < heads.size(); ++i) cw[i] *= rest / all;
        float cx = x + 20;
        for (size_t i = 0; i < heads.size(); ++i) { caps_label(cx, cy + 10, heads[i]); cx += cw[i]; }
        ui.line(x + 20, cy + 35.5f, x + w - 20, cy + 35.5f, T.border);
        float ry = cy + 36;
        for (size_t k = 0; k < shown; ++k) {
            const Run& r = runs[runs.size() - 1 - k];
            double spm = r.seconds > 0 ? r.stutters * 60 / r.seconds : 0;
            std::vector<wstr> cells = { time_text(r.when), r.label, fmt(L"%.0f", r.avg_fps), fmt(L"%.0f fps", r.low1) };
            if (tech) cells.push_back(fmt(L"%.0f fps", r.low01));
            cells.push_back(fmt(L"%.0f", spm)); cells.push_back(fmt(L"%d", r.freezes));
            cx = x + 20;
            for (size_t i = 0; i < cells.size(); ++i) { ui.text(R(cx, ry, cw[i] - 10, 36), cells[i], F_SMALL, i == 1 ? T.text : T.text2); cx += cw[i]; }
            if (k + 1 < shown) ui.line(x + 20, ry + 35.5f, x + w - 20, ry + 35.5f, T.border);
            ry += 36;
        }
        ry += 8;
        ui.icon(I_INFO, x + 26, ry + 8, 11, T.text3);
        ry += ui.text(R(x + 40, ry, tw - 20, 200), defs, F_SMALL, T.text3, A_LEFT, true) + 12;
        cy = ry;
    }
    float bx = x + 20;
    if (mine) {
        ULONGLONG el = A.measure_t0 ? GetTickCount64() - A.measure_t0 : 0;
        long left_lead = (long)((MEASURE_LEAD * 1000LL - (long long)el) / 1000) + 1;
        long left = (long)(((long long)A.measure_ms - (long long)el) / 1000);
        if (left < 0) left = 0;
        wstr t = !A.measure_t0 ? wstr(L"Waiting for Windows permission.") : el < (ULONGLONG)MEASURE_LEAD * 1000 ? fmt(L"Switch to the game: starting in 0:%02ld.", left_lead) : fmt(L"Measuring. Keep playing: %ld:%02ld left.", left / 60, left % 60);
        float sw = btn_w(L"Stop", false);
        if (button(uid("measstop"), R(bx, cy, sw, BTN_H), L"Stop", K_SECONDARY)) ui.defer([] { measure_stop(); });
        R bar(bx + sw + 12, cy + 13, 160, 6);
        ui.fill(bar, T.surf2, 3);
        ui.fill(R(bar.x, bar.y, bar.w * (float)std::min(1.0, (double)el / std::max<ULONGLONG>(1, A.measure_ms)), bar.h), T.acc, 3);
        ui.text(R(bar.r() + 12, cy, x + w - 20 - bar.r() - 12, BTN_H), t, F_SMALL, T.text2);
    } else {
        int n = runs.empty() ? 1 : 2;
        if (button(uid("measure"), row_btn(bx, cy, tw, 0, n, L"Measure one minute", true), L"Measure one minute", K_SECONDARY, I_PLAY, !A.busy && !A.measuring)) ui.defer([] { measure_flow(); });
        if (!runs.empty() && button(uid("measclear"), row_btn(bx, cy, tw, 1, n), L"Clear results", K_SECONDARY, -1, !A.busy)) ui.defer([] { clear_runs_flow(); });
    }
    y += h + 24;
}
static void draw_verify(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    verify_banner(x, y, w);
    y += 12;
    if (g.unreal()) {
    const LiveState& ls = A.ls;
    wstr note;
    if (!g.anticheat.empty()) note = L"Not available: " + g.anticheat + L" is in this game, and loading anything into it could get you banned." + wstr(A.live_left ? L" It's still in the game from before: press Apply to take it out." : L"");
    else if (!live_allowed(g)) note = L"Not available: the helper (UE4SS) crashes this game." + wstr(A.live_left ? L" It's still in the game from before: press Apply to take it out." : L"");
    else if (ls.ue4ss && !ls.ours) note = L"This game already has the helper (UE4SS); Surreal only adds its own small mod.";
    if (live_allowed(g) && !A.live_err.empty()) note = L"The helper reported: " + A.live_err;
    caps_label(x, y, L"How Surreal makes sure");
    y += 24;
    wstr b1 = L"Holds every value in the running game. Downloads a free helper (UE4SS, 9 MB) once.";
    wstr b2 = L"For games that rewrite their settings when they close.";
    wstr b3 = L"For games that set the same values themselves.";
    static const wchar_t* ROWS[] = { L"In-game check", L"Lock settings file", L"Second settings layer" };
    float nw = names_w({ ROWS[0], ROWS[1], ROWS[2] });
    float h1 = option_h(w, nw, b1, note, L"verify"), h2 = option_h(w, nw, b2, L""), h3 = option_h(w, nw, b3, L"");
    card(R(x, y, w, h1 + h2 + h3));
    if (option_row(R(x, y, w, h1), nw, ROWS[0], b1, A.s.live, uid("live"), live_allowed(g) && !A.busy, note, false, L"verify")) { bool v = !A.s.live; ui.defer([v] { toggle_live(v); }); }
    if (option_row(R(x, y + h1, w, h2), nw, ROWS[1], b2, A.s.lock_file, uid("lock"), !A.busy, L"", false)) ui.defer([] { A.s.lock_file = !A.s.lock_file; save_sel(); });
    if (option_row(R(x, y + h1 + h2, w, h3), nw, ROWS[2], b3, A.s.device_profile, uid("dp"), !A.busy, L"", true)) ui.defer([] { A.s.device_profile = !A.s.device_profile; save_sel(); });
    y += h1 + h2 + h3 + 24;
    }
    // proof test (Unreal: 25% resolution; Frostbite: the engine's own frame-rate counter)
    bool on = A.proof_on;
    if (g.unreal() || g.engine == E_FROSTBITE) {
        bool fb = g.engine == E_FROSTBITE;
        wstr body = fb ? (on ? L"Start the game. Did a frame-rate counter appear in a corner?"
                             : L"Shows the game's frame-rate counter once, if it reads Surreal's file.")
                       : on ? L"Start the game. Does it look very blurry?"
                       : L"Starts the game blurry once, if it reads Surreal's file. Turn off upscalers first.";
        const wstr& res = A.proof_result;
        if (!on && !res.empty()) body += fb ? (res == L"yes" ? L"\nLast result: the game reads Surreal's file." : L"\nLast result: the game ignored the file.")
                                            : (res == L"yes" ? L"\nLast result: the game read the file." : L"\nLast result: the game didn't read the file from this folder.");
        float tw = w - 40;
        float bh = ui.text_h(body, F_SMALL, tw);
        float h = 16 + 24 + bh + 14 + BTN_H + 16;
        card(R(x, y, w, h));
        ui.text(R(x + 20, y + 16, tw, 20), L"Proof test", F_BODY_B, T.text);
        ui.text(R(x + 20, y + 40, tw, bh + 2), body, F_SMALL, T.text2, A_LEFT, true);
        float by = y + 40 + bh + 14, bx = x + 20;
        if (!on) { if (button(uid("proofon"), R(bx, by, btn_w(L"Start proof test", true), BTN_H), L"Start proof test", K_SECONDARY, I_PLAY, !A.busy && g.config_confirmed && !A.running)) ui.defer([] { proof_start(); }); }
        else {
            wstr yl = fb ? L"Yes, I saw it" : L"It looked blurry", nl = fb ? L"No counter" : L"It looked normal";
            if (button(uid("proofyes"), row_btn(bx, by, tw, 0, 3, yl), yl, K_PRIMARY)) ui.defer([] { proof_end(1); });
            if (button(uid("proofno"), row_btn(bx, by, tw, 1, 3, nl), nl, K_SECONDARY)) ui.defer([] { proof_end(2); });
            if (button(uid("proofoff"), row_btn(bx, by, tw, 2, 3, L"Turn off"), L"Turn off", K_SECONDARY)) ui.defer([] { proof_end(0); });
        }
        y += h + 24;
    }
    draw_stutter_check(x, y, w);
    if (!g.unreal() && !engine_has_tweaks(g)) return;
    // results table
    const Report& r = A.report;
    ui.text(R(x, y, w, 26), g.unreal() ? L"What the game is using" : L"What the game actually used", F_H2, T.text);
    y += 30;
    if (switch_row(uid("tech"), x, y, x + ui.text_w(L"Technical names", F_BODY_B) + 14, L"Technical names", A.show_tech, true)) ui.defer([] { A.show_tech = !A.show_tech; });
    y += BTN_H + 4;
    wstr src = r.have ? L"From " + r.source + L", " + time_text(r.when) + (r.engine.empty() ? L"" : L". Engine reported " + r.engine) + L"."
             : g.engine == E_UNITY ? L"Start the game with Play here, then close it."
             : g.engine == E_FROSTBITE ? L"Frostbite doesn't report settings back. Use the proof test above."
                      : live_allowed(g) ? L"Nothing checked yet. Turn on the in-game check, then start and close the game." : L"This game can't be checked from inside.";
    ui.text(R(x, y, w, 20), src, F_SMALL, T.text3);
    y += 30;
    float c4 = 160, c2 = w * 0.14f, c3 = w * 0.16f, c1 = w - 40 - c2 - c3 - c4;
    // One line per tweak (or per setting with technical names on); the worst status of its settings shows.
    struct Line { wstr name, wanted, got, note; int stat; };
    auto rank = [](int st) { return st == V_OVERRIDDEN ? 6 : st == V_STARTUP_MISMATCH ? 5 : st == V_NOT_CHECKED ? 3 : st == V_ABSENT ? 2 : 1; };
    std::vector<Line> rows;
    std::vector<str> order;
    std::map<str, std::vector<const VRow*>> by;
    for (auto& row : r.rows) {
        str key = A.show_tech || row.tweak == "custom" ? narrow(row.name) + "#" + row.tweak : row.tweak;
        if (!by.count(key)) order.push_back(key);
        by[key].push_back(&row);
    }
    for (auto& k : order) {
        auto& v = by[k];
        const VRow* worst = v[0];
        int match = 0;
        for (auto* x : v) { if (rank(x->stat) > rank(worst->stat)) worst = x; if (x->stat == V_CONFIRMED || x->stat == V_SET_NO_READBACK) ++match; }
        Line l;
        l.name = v[0]->name;
        if (!A.show_tech) { int ti = tweak_index(v[0]->tweak.c_str()); if (ti >= 0) l.name = TWEAKS[ti].title; else if (v[0]->tweak == "custom") l.name = L"Your line: " + v[0]->name; }
        if (v.size() == 1) { l.wanted = on_off(v[0]->wanted); l.got = v[0]->got.empty() ? L"\x2014" : on_off(v[0]->got); }
        else { l.wanted = fmt(L"%d settings", (int)v.size()); l.got = worst->stat == V_NOT_CHECKED ? L"\x2014" : fmt(L"%d of %d applied", match, (int)v.size()); }
        l.stat = worst->stat; l.note = worst->note;
        rows.push_back(l);
    }
    float th = 40 + rows.size() * 40.f;
    card(R(x, y, w, std::max(th, 80.f)));
    float sx = x + 20 + c1 + c2 + c3;
    caps_label(x + 20, y + 13, L"Setting"); caps_label(x + 20 + c1, y + 13, L"Wanted"); caps_label(x + 20 + c1 + c2, y + 13, L"In the game"); caps_label(sx, y + 13, L"Status");
    ui.line(x, y + 39.5f, x + w, y + 39.5f, T.border);
    float ry = y + 40;
    if (rows.empty()) ui.text(R(x + 20, ry, w - 40, 40), L"Apply something first.", F_SMALL, T.text3);
    for (size_t k = 0; k < rows.size(); ++k) {
        const Line& row = rows[k];
        ui.text(R(x + 20, ry, c1 - 12, 40), row.name, A.show_tech ? F_MONO : F_BODY, T.text);
        ui.text(R(x + 20 + c1, ry, c2 - 12, 40), row.wanted, A.show_tech ? F_MONO : F_SMALL, T.text2);
        ui.text(R(x + 20 + c1 + c2, ry, c3 - 12, 40), row.got, A.show_tech ? F_MONO : F_SMALL, T.text2);
        StatusLook sl = status_look(row.stat);
        ui.icon(sl.ic, sx + 8, ry + 20, 12, sl.fg, 1.8f);
        float ww = ui.text_w(sl.word, F_SMALL_B);
        ui.text(R(sx + 22, ry, ww + 2, 40), sl.word, F_SMALL_B, sl.fg);
        if (row.stat == V_OVERRIDDEN || row.stat == V_STARTUP_MISMATCH) {
            wstr why = row.note, name = row.name;
            bool ue = g.unreal();
            if (link(uid("why", (int)k), sx + 30 + ww, ry + 9, L"Why?", F_SMALL)) ui.defer([why, name, ue] {
                show_dialog(L"Why " + name + L" is different",
                    (why.empty() ? wstr() : why + L"\n\n") +
                    (ue ? L"The game set its own value after reading Surreal's, usually from its menu. " + wstr(live_allowed(*G()) ? L"The in-game check under Verify can hold yours." : L"Change it there.")
                        : L"Start-up options need Play here. If you used it, the game may not support this one."),
                    { L"OK" }, 0, nullptr);
            });
        }
        if (k + 1 < rows.size()) ui.line(x + 20, ry + 39.5f, x + w - 20, ry + 39.5f, T.border);
        ry += 40;
    }
    y += std::max(th, 80.f) + 24;
}

// ---------------------------------------------------------------- tools
static float tool_card(float x, float y, float w, Icon ic, const wstr& title, const wstr& state, int state_kind, const wstr& body, const wchar_t* part = nullptr) {
    float tw = w - 80;
    float bh = learn_h(tw, body, part);
    float h = 16 + 24 + bh + 14 + BTN_H + 18;
    card(R(x, y, w, h));
    card_head(x, y, ic, title, state, state_kind);
    learn_text(x + 60, y + 42, tw, body, part);
    return h;
}
// SCSKiller: on the Stutter page, or under Tools for games without one.
static float draw_scskiller(float x, float y, float w) {
    const wstr& scs = A.scs;
    float h = tool_card(x, y, w, I_BOLT, L"SCSKiller", scs.empty() ? L"NOT INSTALLED" : L"INSTALLED", scs.empty() ? 0 : 1,
        L"Compiles this game's shaders before you play. Run it after game and driver updates.", L"stutter");
    float bx = x + 60, by = y + h - 50, bw = w - 80;
    if (scs.empty()) {
        if (button(uid("scsget"), row_btn(bx, by, bw, 0, 2), L"Get SCSKiller", K_PRIMARY)) ui.defer([] {
            if (open_shell(L"https://github.com/BlueHeisenberg/SCSKiller/releases/latest")) show_toast(L"Opened SCSKiller's download page. Install it, then come back.");
            else show_toast(L"Couldn't open the browser.", 2);
        });
        if (button(uid("scspick"), row_btn(bx, by, bw, 1, 2), L"I have a portable copy", K_SECONDARY)) ui.defer([] { pick_scskiller(); });
    } else {
        if (button(uid("scsrun"), row_btn(bx, by, bw, 0, 2), L"Compile shaders now", K_PRIMARY, I_BOLT, !A.running)) ui.defer([] { wstr e; if (scs_compile(*G(), e)) show_toast(L"SCSKiller is compiling in its own window. Start the game when it says done."); else show_toast(e, 2); });
        if (button(uid("scscache"), row_btn(bx, by, bw, 1, 2), L"Raise its cache limit to 100 GB", K_SECONDARY)) ui.defer([] { wstr e; if (!scs_cache_size(e)) show_toast(e, 2); });
    }
    if (A.shot) A.spots.push_back({ L"scskiller", R(x, y, w, h) });
    return h;
}
static void draw_tools(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    float h = 0, bx = x + 60, by = 0, bw = w - 80;
    if (scs_supports(g) && !tab_shown(TAB_STUTTER)) y += draw_scskiller(x, y, w) + 12;
    // UUU
    if (g.unreal()) {
    const wstr& uuu = A.uuu;
    h = tool_card(x, y, w, I_TOOL, L"Universal Unreal Engine Unlocker", uuu.empty() ? L"NOT FOUND" : L"FOUND", uuu.empty() ? 0 : 1,
        wstr(L"For games that ignore settings files. Free for Unreal Engine 4.15 to 4.26.") + (A.uuu_dump ? L"" : L"\nTo use List hidden settings, first press Dump CVars in UUU."));
    by = y + h - 50;
    int n = uuu.empty() ? 3 : 4, k = 0;
    if (button(uid("uuucopy"), row_btn(bx, by, bw, k++, n), L"Copy commands", K_SECONDARY, I_COPY, !A.entries.empty())) ui.defer([] { copy_uuu_commands(); });
    if (!uuu.empty() && button(uid("uuuopen"), row_btn(bx, by, bw, k++, n), L"Open UUU", K_SECONDARY)) ui.defer([] { if (!run_elevated(A.uuu, L"", parent_of(A.uuu))) open_shell(A.uuu); });
    if (button(uid("uuuhidden"), row_btn(bx, by, bw, k++, n), L"List hidden settings", K_SECONDARY, -1, A.uuu_dump)) ui.defer([] { game_settings_flow(); });
    if (button(uid("uuupick"), row_btn(bx, by, bw, k++, n), uuu.empty() ? L"Locate UUU" : L"Change", K_SECONDARY)) ui.defer([] { pick_uuu_client(); });
    y += h + 12;
    }
    // engine-specific tools
    if (ishimura_game(g)) {
        const Ishimura& is = A.ish;
        wstr body = !is.installed ? L"A free fix for Dead Space stutter. Its options appear under Stutter once installed."
                  : wstr(L"Loaded through ") + (is.loader.empty() ? L"nothing (winmm.dll is missing)" : is.loader) + L". "
                    + (is.log.empty() ? wstr(L"It hasn't run yet: start the game once.") : is.ran ? fmt(L"Last session (%s): %d hitches logged.", time_text(is.log_time).c_str(), is.hitches) : wstr(L"It didn't load last time. EA app copies need the EA app version."))
                    + L"\nThe game can crash with NVIDIA Smooth Motion or AMD Fluid Motion Frames on.";
        h = tool_card(x, y, w, I_TOOL, L"Ishimura Patch", is.installed ? L"INSTALLED" : L"NOT INSTALLED", is.installed ? (is.ran || is.log.empty() ? 1 : 2) : 0, body);
        by = y + h - 50;
        if (button(uid("ishpage"), row_btn(bx, by, bw, 0, is.installed ? 3 : 1, L"Open its page"), L"Open its page", is.installed ? K_SECONDARY : K_PRIMARY)) ui.defer([] { open_shell(L"https://ishimurapatch.com"); });
        if (is.installed) {
            if (button(uid("ishlog"), row_btn(bx, by, bw, 1, 3), L"Open its log", K_SECONDARY, -1, !is.log.empty())) ui.defer([] { open_text(A.ish.log); });
            bool back = is.loader == L"dinput8.dll" && A.ish_switched;
            wstr lbl = back ? L"Switch back" : L"Switch to EA app version";
            if (button(uid("ishswitch"), row_btn(bx, by, bw, 2, 3), lbl, K_SECONDARY, -1, !A.running && (back || is.loader == L"winmm.dll"))) ui.defer([] { ishimura_switch_flow(); });
        }
        y += h + 12;
    }
    if (g.engine == E_FROSTBITE) {
        h = tool_card(x, y, w, I_SHIELD, L"Control Flow Guard", L"WINDOWS SETTING", 0,
            L"Turning off this Windows protection can reduce stutter, but makes this game less protected.");
        if (button(uid("cfgsteps"), R(x + 60, y + h - 50, btn_w(L"Show me how", false), BTN_H), L"Show me how", K_SECONDARY)) ui.defer([] { cfg_steps_dialog(); });
        y += h + 12;
    }
    if (g.engine == E_RE) {
        h = tool_card(x, y, w, I_TOOL, L"REFramework", A.reframework ? L"FOUND" : L"NOT FOUND", A.reframework ? 1 : 0,
            A.reframework ? L"Its menu opens with the Insert key in the game."
                          : L"A free tool that some RE Engine fixes need.");
        if (button(uid("refwpage"), R(x + 60, y + h - 50, btn_w(L"Open its page", false), BTN_H), L"Open its page", K_SECONDARY)) ui.defer([] { open_shell(L"https://github.com/praydog/REFramework/releases/latest"); });
        y += h + 12;
        wstr body = A.shader_cache.empty() ? L"The game makes one on its first start."
                  : L"If stutter started after an update, rebuild it. The next start can stutter at first.";
        h = tool_card(x, y, w, I_BOLT, L"Shader cache", A.shader_cache.empty() ? L"NONE YET" : L"FOUND", A.shader_cache.empty() ? 0 : 1, body);
        by = y + h - 50;
        int n = A.shader_saved ? 2 : 1;
        if (button(uid("rerebuild"), row_btn(bx, by, bw, 0, n, L"Rebuild shader cache"), L"Rebuild shader cache", K_SECONDARY, -1, !A.shader_cache.empty() && !A.running)) ui.defer([] { rebuild_cache_flow(); });
        if (A.shader_saved && button(uid("rerestore"), row_btn(bx, by, bw, 1, n), L"Put the old one back", K_SECONDARY, -1, !A.running)) ui.defer([] { restore_cache_flow(); });
        y += h + 12;
    }
    if (!g.unreal()) {
        if (engine_has_tweaks(g)) {
            wstr list;
            for (const wchar_t* f : { L"Boot", L"UserCfg", L"Ishimura" }) { wstr p = other_file_path(g, f); if (!p.empty()) list += p + L"\n"; }
            h = tool_card(x, y, w, I_FOLDER, L"Files Surreal changes", L"", 0, list + L"Surreal backs each one up first.");
            if (button(uid("fileopen"), R(x + 60, y + h - 50, btn_w(L"Open folder", false), BTN_H), L"Open folder", K_SECONDARY)) ui.defer([] { Game* g = G(); open_shell(g->config_dir); });
            y += h + 12;
        } else return;
    }
    // settings folder
    if (g.unreal()) {
    h = tool_card(x, y, w, I_FOLDER, L"Settings folder", g.config_confirmed ? L"FOUND" : L"NOT CONFIRMED", g.config_confirmed ? 1 : 2,
        g.config_dir + L"\nWrong folder? Find it by starting the game, or choose it.");
    by = y + h - 50;
    if (button(uid("cfgopen"), row_btn(bx, by, bw, 0, 3), L"Open", K_SECONDARY)) ui.defer([] { Game* g = G(); mkdirs(g->config_dir); open_shell(g->config_dir); });
    if (button(uid("cfgfind"), row_btn(bx, by, bw, 1, 3), L"Find by starting the game", K_SECONDARY, I_PLAY, !A.running)) ui.defer([] { find_config_by_launching(); });
    if (button(uid("cfgpick"), row_btn(bx, by, bw, 2, 3), L"Choose folder", K_SECONDARY)) ui.defer([] { choose_config_folder(); });
    y += h + 12;
    }
    // backups
    const auto& bks = A.backups;
    wstr bl = bks.empty() ? L"No backups yet. Surreal makes one before every change." : L"Surreal makes one before every change.";
    float rows = (float)std::min<size_t>(bks.size(), 5);
    float bh = ui.text_h(bl, F_SMALL, w - 80);
    h = 16 + 24 + bh + 10 + rows * 40 + 16;
    card(R(x, y, w, h));
    card_head(x, y, I_RESTORE, L"Backups");
    ui.text(R(x + 60, y + 42, w - 80, bh + 2), bl, F_SMALL, T.text2, A_LEFT, true);
    float ry = y + 42 + bh + 10, dates = 0;
    std::vector<wstr> nices;
    for (size_t i = 0; i < bks.size() && i < 5; ++i) {
        wstr s = bks[i];   // yyyymmdd-hhmmss
        wstr nice = s.size() >= 15 ? s.substr(6, 2) + L"/" + s.substr(4, 2) + L"/" + s.substr(0, 4) + L"  " + s.substr(9, 2) + L":" + s.substr(11, 2) + L":" + s.substr(13, 2) : s;
        nices.push_back(nice);
        dates = std::max(dates, ui.text_w(nice, F_BODY));
    }
    for (size_t i = 0; i < nices.size(); ++i) {
        row_name(x + 60, ry, nices[i], true, F_BODY);
        wstr st = bks[i];
        if (button(uid("bk", (int)i), R(x + 60 + dates + 14, ry, btn_w(L"Restore", false), BTN_H), L"Restore", K_SECONDARY, -1, !A.running)) ui.defer([st] {
            show_dialog(L"Restore this backup?", wstr(L"The game's settings files go back to that time. The current ones are backed up first.") + (A.applied_live ? L" The in-game check comes out until you apply again." : L""), { L"Cancel", L"Restore" }, 1, [st](int b) {
                if (b != 1) return;
                wstr e;
                if (!put_back_backup(st, e)) { show_toast(e, 2); return; }
                show_toast(L"Backup restored." + (e.empty() ? e : L" " + e), e.empty() ? 0 : 2);
            });
        });
        ry += 40;
    }
    y += h + 12;
    // undo everything
    h = tool_card(x, y, w, I_RESTORE, L"Restore the game's own settings", L"", 0,
        g.unreal() ? L"Takes out everything Surreal added to this game."
                   : L"Takes out everything Surreal added to this game.");
    if (button(uid("restoreall"), R(x + 60, y + h - 50, btn_w(L"Restore game's own settings", false), BTN_H), L"Restore game's own settings", K_DANGER, -1, !A.running && !A.busy)) ui.defer([] { restore_game_flow(); });
    y += h + 12;
}

// ---------------------------------------------------------------- upscaler
static bool upscaling_picked() {
    for (int i = 0; i < TWEAK_COUNT; ++i) if ((TWEAKS[i].flags & F_KEEP) && effective_choice(TWEAKS[i], A.s, *G(), A.caps) > 0) return true;
    return false;
}
// A choice with its name inside a card, the choices starting at col. Returns the clicked index or -1.
static int choice_line(float x, float y, float col, const char* id, const wstr& title, const std::vector<wstr>& labels, int at, bool enabled) {
    row_name(x, y, title, enabled, F_BODY);
    int c = segmented(uid(id), R(col, y, seg_w(labels), SEG_H), labels, at, enabled);
    return c == at ? -1 : c;
}
static void draw_dlssx(float x, float& y, float w) {
    Game& g = *G();
    const DlssxGame& d = A.dlssx_now;
    bool found = !A.dlssx.empty(), ready = found && !A.dlssx_old, known = ready && d.id == g.id && !d.id.empty();
    wstr body = !found ? L"Updates DLSS files and picks DLSS models for games that can't do it themselves."
              : A.dlssx_old ? wstr(L"This copy is ") + A.dlssx_version + L". Surreal needs " + DLSSX_MIN + L" or newer: update it in DLSSX."
              : known && !d.error.empty() ? d.error
              : dlss_from_mod(g) ? wstr(L"A mod turns this game's upscaler into DLSS: pick the quality in its menu.")
              : wstr(L"NVIDIA driver settings for this game, which win over the choices above.");
    float ix = x + 60, iw = w - 80, bh = learn_h(iw, body, L"dlssx");
    bool rows = ready && !(known && !d.error.empty());
    bool safe = g.anticheat.empty() && !d.blocked;
    wstr why = !ready || !known ? L"" : !safe ? L"Update DLSS files isn't available: anti-cheat, or files in this game that DLSSX doesn't manage." : A.running ? L"Update DLSS files: close the game first." : L"";
    float yh = why.empty() ? 0 : ui.text_h(why, F_SMALL, iw) + 10;
    float h = 16 + 24 + bh + 14 + (rows ? 3 * 40 + 8 : 0) + yh + BTN_H + 18;
    card(R(x, y, w, h));
    card_head(x, y, I_TOOL, L"DLSSX", !found ? L"NOT SET UP" : A.dlssx_old ? L"TOO OLD" : L"READY", ready ? 1 : found ? 2 : 0);
    learn_text(ix, y + 42, iw, body, L"dlssx");
    float cy = y + 42 + bh + 12;
    if (rows) {
        bool mod = dlss_from_mod(g);
        bool en = known && !A.dlssx_busy;
        float col = ix + names_w({ L"DLSS model", L"DLSS quality", L"DLSS version" }, F_BODY) + 14;
        // The names DLSSX uses, and shorter ones for the screen.
        static const std::vector<wstr> PRESETS = { L"Default", L"Latest", L"K", L"L", L"M" };
        static const std::vector<wstr> SCALES = { L"Default", L"DLAA", L"Quality", L"Balanced", L"Performance", L"Ultra Performance" };
        static const std::vector<wstr> SCALE_LABELS = { L"Default", L"DLAA", L"Quality", L"Balanced", L"Performance", L"Ultra" };
        auto at = [&](const std::vector<wstr>& v, const wstr& now) { for (size_t i = 0; i < v.size(); ++i) if (known && ieq(v[i], now)) return (int)i; return -1; };
        int c = choice_line(ix, cy, col, "dxmodel", L"DLSS model", PRESETS, at(PRESETS, d.preset), en); cy += 40;
        if (c >= 0) ui.defer([c] { dlssx_set(L"--preset", PRESETS[c]); });
        int sc = at(SCALES, d.scale);
        // With a mod's DLSS the quality does nothing, so one that's already set can only be taken off.
        c = mod ? choice_line(ix, cy, col, "dxscale", L"DLSS quality", sc > 0 ? std::vector<wstr>{ SCALE_LABELS[0], SCALE_LABELS[sc] } : std::vector<wstr>{ SCALE_LABELS[0] }, sc > 0, en && sc > 0)
                : choice_line(ix, cy, col, "dxscale", L"DLSS quality", SCALE_LABELS, sc, en);
        cy += 40;
        if (c >= 0) ui.defer([c] { dlssx_set(L"--scale", SCALES[c]); });
        c = choice_line(ix, cy, col, "dxdll", L"DLSS version", { L"The game's", L"Newest in the driver" }, !known ? -1 : ieq(d.dll, L"game") ? 0 : ieq(d.dll, L"driver") ? 1 : -1, en);
        if (c >= 0) ui.defer([c] { dlssx_set(L"--dll", c ? L"driver" : L"game"); });
    }
    float by = y + h - 50;
    if (!why.empty()) ui.text(R(ix, by - yh, iw, yh), why, F_SMALL, T.text3, A_LEFT, true);
    if (!found) { if (button(uid("dxpick"), row_btn(ix, by, iw, 0, 1, L"Locate DLSSX"), L"Locate DLSSX", K_PRIMARY)) ui.defer([] { pick_dlssx(); }); }
    else {
        int n = 2 + ready + (ready && d.originals), k = 0;
        auto next = [&](const char* id, const wstr& label, bool en) { return button(uid(id), row_btn(ix, by, iw, k++, n, label), label, K_SECONDARY, -1, en); };
        if (ready && next("dxswap", L"Update DLSS files", known && safe && !A.running && !A.dlssx_busy)) ui.defer([] { dlssx_files_flow(true); });
        if (ready && d.originals && next("dxback", L"Put originals back", known && !A.running && !A.dlssx_busy)) ui.defer([] { dlssx_files_flow(false); });
        if (next("dxopen", L"Open DLSSX", true)) ui.defer([] { open_shell(A.dlssx); });
        if (next("dxpick", L"Change", true)) ui.defer([] { pick_dlssx(); });
    }
    y += h + 12;
}
static void draw_upscaler(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    if (tab_count_for(g, C_UPSCALER)) {
        if (upscaling_picked()) {
            bool clicked = false;
            if (!g.anticheat.empty()) y += banner(x, y, w, 2, L"The game's menu can overrule this", L"Pick the same there. The in-game check isn't available with anti-cheat.") + 24;
            else if (!A.s.live) y += banner(x, y, w, 2, L"The game's menu can overrule this", L"The in-game check holds your choice while you play.", L"Turn on", uid("hold"), &clicked) + 24;
            else y += banner(x, y, w, 1, L"Held in the game", L"The in-game check sets your choice each time you play, whatever the menu says.") + 24;
            if (clicked) ui.defer([] { toggle_live(true); });
        }
        y = draw_cat(C_UPSCALER, x, y, w);
    }
    bool dlss = false;
    for (auto& u : A.upscalers) dlss = dlss || starts_with_i(u.file, L"nvngx_");
    if (nvidia_gpu() && dlss) draw_dlssx(x, y, w);
    float h = 0;
    {
        const auto& ups = A.upscalers;
        wstr intro = ups.empty() ? (choice_usable(TWEAKS[tweak_index("upscalemode")], 3, g) ? L"No separate files. The game has its upscalers built in." : g.unreal() ? L"No DLSS, FSR or XeSS files. The game may use Unreal's own upscaler (TSR)." : L"No DLSS, FSR or XeSS files. The game may use its own upscaler.")
                                 : L"The files in the game folder and their versions.";
        float tw = w - 80;
        float ih = ui.text_h(intro, F_SMALL, tw);
        auto hint_of = [](const Upscaler& u) -> wstr {
            if (ieq(u.file, L"nvngx_dlss.dll") && !u.version.empty() && _wtoi(u.version.c_str()) < 310)
                return L"Older than DLSS 4. DLSSX or the NVIDIA app can use a newer one.";
            if (ieq(u.file, L"amd_fidelityfx_dx12.dll")) return L"On Radeon RX 9000 cards, AMD's driver can upgrade this to FSR 4.";
            return wstr();
        };
        float rows_h = 0;
        for (auto& u : ups) { wstr hn = hint_of(u); rows_h += 36 + (hn.empty() ? 0 : ui.text_h(hn, F_SMALL, tw - 20) + 8); }
        h = 16 + 24 + ih + 10 + rows_h + (ups.empty() ? 0 : 10) + BTN_H + 18;
        card(R(x, y, w, h));
        card_head(x, y, I_SPARK, L"Upscalers in this game", ups.empty() ? wstr(L"NONE FOUND") : fmt(L"%d FOUND", (int)ups.size()), ups.empty() ? 0 : 1);
        ui.text(R(x + 60, y + 42, tw, ih + 2), intro, F_SMALL, T.text2, A_LEFT, true);
        float ry = y + 42 + ih + 10;
        for (size_t k = 0; k < ups.size(); ++k) {
            const Upscaler& u = ups[k];
            ui.text(R(x + 60, ry, tw - 160, 36), u.what, F_BODY, T.text);
            ui.text(R(x + 60 + tw - 160, ry, 160, 36), A.show_tech ? u.file + L"  " + u.version : u.version, F_SMALL, T.text3, A_RIGHT);
            ry += 36;
            wstr hn = hint_of(u);
            if (!hn.empty()) {
                ui.icon(I_INFO, x + 66, ry + 8, 11, T.text3);
                ry += ui.text(R(x + 80, ry, tw - 20, 200), hn, F_SMALL, T.text3, A_LEFT, true) + 8;
            }
            if (k + 1 < ups.size()) ui.line(x + 60, ry - 0.5f, x + w - 20, ry - 0.5f, T.border);
        }
        if (button(uid("upsagain"), R(x + 60, y + h - 50, btn_w(L"Look again", true), BTN_H), L"Look again", K_SECONDARY, I_REFRESH)) ui.defer([] { rescan_upscalers(); });
        y += h + 12;
    }
}

// ---------------------------------------------------------------- HDR
static void draw_hdr(float x, float y0, float w, float& y) {
    y = y0;
    const HdrState& hd = A.hdr;
    float h = tool_card(x, y, w, I_SUN, L"Windows HDR", !hd.supported ? L"NOT AVAILABLE" : hd.on ? L"ON" : L"OFF", hd.supported && hd.on ? 1 : 0,
        hd.supported ? L"Turn it on before the game starts, or the game stays in SDR." : L"Windows reports no HDR on your main screen.");
    float by = y + h - 50;
    if (hd.supported) {
        wstr l = A.hdr_busy ? L"Switching" : hd.on ? L"Turn off" : L"Turn on";
        if (button(uid("hdrnow"), row_btn(x + 60, by, w - 80, 0, 2, l), l, hd.on ? K_SECONDARY : K_PRIMARY, -1, !A.hdr_busy && !A.busy)) ui.defer([on = !hd.on] { turn_hdr(on); });
    }
    if (button(uid("hdropen"), row_btn(x + 60, by, w - 80, hd.supported, 1 + hd.supported, L"Open display settings"), L"Open display settings", K_SECONDARY)) ui.defer([] { open_shell(L"ms-settings:display"); });
    y += h + 12;
    if (hd.colors && !hd.on) {
        bool clicked = false;
        y += banner(x, y, w, 0, L"Colors dull after HDR?", L"Windows can lose its color management after HDR. This turns it off and on again.", L"Fix colors", uid("colors"), &clicked) + 12;
        if (clicked) ui.defer([] { reset_colors(); });
    }
    if (hd.supported || A.hdr_play) {
        const wchar_t* sb = L"Turns Windows HDR on when you press Play here, and off after the game closes.";
        static const wchar_t* NAME = L"HDR while playing";
        float nw = ui.text_w(NAME, F_BODY_B);
        h = option_h(w, nw, sb, L"", L"hdr");
        card(R(x, y, w, h));
        if (option_row(R(x, y, w, h), nw, NAME, sb, A.hdr_play, uid("hdrplay"), !A.busy, L"", true, L"hdr")) ui.defer([] { toggle_hdr_switch(); });
        pill(x + 20, y + 14 + BTN_H + 2, L"Experimental", T.warn, T.warn_bg);
        y += h + 12;
    }
    // This game's own side of it
    struct F { int st; const wchar_t* t; const wchar_t* d; };
    F fs[] = { { A.game_hdr == T_YES, A.game_hdr == T_YES ? L"The game's own HDR is on" : A.game_hdr == T_NO ? L"The game's own HDR is off" : L"The game's own HDR isn't known",
                 A.game_hdr == T_UNKNOWN ? L"Look for HDR in the game's display menu." : L"Read from its settings file. Change it in the game's display menu." },
               { A.renodx, A.renodx ? L"RenoDX is installed" : L"RenoDX isn't installed",
                 A.renodx ? L"It needs Windows HDR. Its page says how to set the game's own HDR." : L"A free mod that adds or improves HDR in some games." } };
    float iw = w - 40;
    h = 16 + 26 + 8; for (auto& f : fs) h += fact_h(iw, f.d);
    card(R(x, y, w, h));
    ui.text(R(x + 20, y + 16, iw, 24), L"This game", F_H3, T.text);
    float fy = y + 52;
    for (auto& f : fs) fy += fact_row(x + 20, fy, iw, f.st ? I_CHECK : I_INFO, f.st, f.t, f.d);
    y += h + 12;
}

// ---------------------------------------------------------------- My setup
static wstr cut_text(const wstr& t, FontId f, float w) {   // one line, cut with an ellipsis
    if (ui.text_w(t, f) <= w) return t;
    wstr o = t;
    while (!o.empty() && ui.text_w(o + L"\x2026", f) > w) o.pop_back();
    return o + L"\x2026";
}
static void value_cell(R r, const wstr& v, const wstr& empty, bool dot) {
    float x = r.x;
    if (dot) { ui.circle(x + 3, r.cy(), 3, T.acc); x += 12; }
    if (v.empty()) { ui.text(R(x, r.y, r.r() - x, r.h), empty, F_SMALL, T.text3); return; }
    float w = r.r() - x - 6;
    wstr c = cut_text(v, F_MONO, w);
    ui.text(R(x, r.y, w + 4, r.h), c, F_MONO, T.text);
    if (c != v) tip(R(x, r.y, w, r.h), v);
    else if (dot) tip(R(r.x, r.y, 10, r.h), L"Different from Surreal's");
}
static void draw_mysetup(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    bool can = !A.running && !A.busy;
    if (!A.my.have) {
        wstr body = L"Surreal copies this game's settings files as they are now. Nothing in the game changes.";
        wstr found = A.my_now ? fmt(L"Found %d of your own lines in ", A.my_now) + A.my_now_files + L"." : wstr(L"No lines of your own found yet.");
        if (A.surreal_lines) found += L" Surreal's own lines are not included.";
        bool ready = !g.config_dir.empty() && g.config_confirmed;
        float bh = learn_h(w - 40, body, L"my-setup", F_BODY), fh = ui.text_h(found, F_SMALL, w - 40);
        float h = 24 + 28 + 8 + bh + 10 + fh + 20 + BTN_H + (ready ? 0 : 28) + 24;
        card(R(x, y, w, h));
        ui.text(R(x + 20, y + 24, w - 40, 28), L"Save your current setup", F_H2, T.text);
        float cy = y + 24 + 28 + 8;
        learn_text(x + 20, cy, w - 40, body, L"my-setup", T.text2, F_BODY); cy += bh + 10;
        ui.text(R(x + 20, cy, w - 40, fh + 2), found, F_SMALL, T.text3, A_LEFT, true); cy += fh + 20;
        if (button(uid("mysave"), R(x + 20, cy, btn_w(L"Save my setup", false), BTN_H), L"Save my setup", K_PRIMARY, -1, ready && !A.busy)) ui.defer([] { mysetup_save_flow(); });
        if (!ready) ui.text(R(x + 20, cy + 44, w - 40, 20), L"Start the game once so it creates its settings files.", F_SMALL, T.warn);
        y += h + 12;
        return;
    }
    // ---- what's in the game now
    int sel = -1; wstr pillt;
    if (A.mys.mine_off && !A.mys.surreal) sel = 0;
    else if (A.mys.mine_off && A.mys.surreal) sel = 2;
    else if (!A.mys.surreal && A.mys.matches) sel = 1;
    else if (A.mys.surreal) pillt = L"Surreal's settings plus your lines";
    else pillt = L"Changed since you saved it";
    wstr surreal_name = PROFILE_NAMES[A.cmp_profile];
    wstr desc = sel == 0 ? L"The game's own settings. Your lines and Surreal's are switched off."
              : sel == 1 ? L"Your saved files, exactly as they were. Surreal adds nothing."
              : sel == 2 ? L"The game's own settings plus Surreal's " + surreal_name + L" preset."
              : A.mys.surreal ? L"Surreal's lines and yours are both in the game. Pick one of the three."
              : L"The game's files changed since you saved. Save again to keep the changes.";
    wstr mods;
    for (auto& u : A.upscalers) mods += (mods.empty() ? L"" : L", ") + u.what + (u.version.empty() ? L"" : L" " + u.version) + L" (" + u.file + L")";
    mods = mods.empty() ? wstr(L"Your mods and game files are not touched. Switching only changes settings files.")
                        : L"Your mods are not touched: " + mods + L". Switching only changes settings files.";
    wstr meta = L"My setup saved " + time_text(A.my.when) + fmt(L"  \x00B7  %d lines", (int)A.my.lines.size());
    float dh = ui.text_h(desc, F_SMALL, w - 40), mh = ui.text_h(mods, F_SMALL, w - 68);
    float h = 20 + 16 + 10 + SEG_H + 10 + dh + 14 + mh + 18 + 1 + 14 + 22 + 16;
    card(R(x, y, w, h));
    float cy = y + 20;
    caps_label(x + 20, cy, L"In the game now");
    cy += 26;
    std::vector<wstr> labels = { L"Off", L"My setup", L"Surreal's settings" };
    float sw = seg_w(labels);
    int c = segmented(uid("myswitch"), R(x + 20, cy, sw, SEG_H), labels, sel, can);
    if (c >= 0 && c != sel) ui.defer([c] { mysetup_switch_flow(c); });
    float px = x + 20 + sw + 12;
    if (!pillt.empty()) {
        float pw = pill(px, cy + 6, pillt, T.warn, T.warn_bg);
        if (!A.mys.surreal && link(uid("mypillsave"), px + pw + 10, cy + 5, L"Save again", F_SMALL_B)) ui.defer([] { mysetup_save_flow(); });
    } else if (A.running) ui.text(R(px, cy, w - (px - x) - 20, SEG_H), L"Close the game to switch.", F_SMALL, T.text3);
    cy += SEG_H + 10;
    ui.text(R(x + 20, cy, w - 40, dh + 2), desc, F_SMALL, T.text2, A_LEFT, true);
    cy += dh + 14;
    ui.icon(I_SHIELD, x + 28, cy + 9, 14, T.ok);
    ui.text(R(x + 48, cy, w - 68, mh + 2), mods, F_SMALL, T.text2, A_LEFT, true);
    cy += mh + 18;
    ui.line(x + 20, cy + 0.5f, x + w - 20, cy + 0.5f, T.border);
    cy += 14;
    float mx2 = x + 20;
    ui.text(R(mx2, cy, ui.text_w(meta, F_SMALL) + 4, 22), meta, F_SMALL, T.text3);
    mx2 += ui.text_w(meta, F_SMALL) + 16;
    if (link(uid("mysaveagain"), mx2, cy, L"Save again", F_SMALL_B)) ui.defer([] { mysetup_save_flow(); });
    mx2 += ui.text_w(L"Save again", F_SMALL_B) + 30;
    if (!A.my_prev.empty()) {
        wstr pt = L"Previous copy: " + A.my_prev;
        ui.text(R(mx2, cy, ui.text_w(pt, F_SMALL) + 4, 22), pt, F_SMALL, T.text3);
        mx2 += ui.text_w(pt, F_SMALL) + 12;
        if (link(uid("myprev"), mx2, cy, L"Put back", F_SMALL_B)) ui.defer([] { mysetup_previous_flow(); });
    }
    y += h + 12;

    // ---- compare
    int n[4] = { 0, 0, 0, 0 };
    for (auto& r : A.cmp) ++n[r.kind];
    int filt = A.cmp_filter;
    if (filt < 0) filt = n[CMP_DIFF] ? CMP_DIFF : 4;
    std::vector<wstr> fl = { fmt(L"Different (%d)", n[CMP_DIFF]), fmt(L"Only in mine (%d)", n[CMP_MINE]), fmt(L"Only in Surreal's (%d)", n[CMP_REC]), fmt(L"Same (%d)", n[CMP_SAME]), L"All" };
    std::vector<const CmpRow*> rows;
    for (auto& r : A.cmp) if (filt == 4 || r.kind == filt) rows.push_back(&r);
    std::vector<CmpRow> addable;
    for (auto* r : rows) if ((r->kind == CMP_DIFF || r->kind == CMP_MINE) && !mysetup_added(*r)) addable.push_back(*r);
    const float RH = 52, HH = 34;
    wstr intro = L"Your saved lines next to Surreal's " + surreal_name + L" preset. \"Game decides\" means the line isn't set, so the game uses its own value.";
    if (!n[CMP_DIFF] && !n[CMP_MINE]) intro = L"Your setup matches Surreal's settings: nothing of yours is missing from them.";
    float ih = ui.text_h(intro, F_SMALL, w - 40);
    float fw = seg_w(fl);
    float tip_h = 22;
    h = 20 + 28 + 6 + ih + 14 + SEG_H + 14 + HH + std::max(1, (int)rows.size()) * RH + 16 + tip_h + 18;
    card(R(x, y, w, h));
    cy = y + 20;
    ui.text(R(x + 20, cy, 300, 28), L"Compare", F_H3, T.text);
    if (!addable.empty()) {
        wstr al = addable.size() == 1 ? wstr(L"Add 1 of mine to Surreal") : fmt(L"Add all %d of mine to Surreal", (int)addable.size());
        float aw = btn_w(al, false);
        if (button(uid("myaddall"), R(x + w - 20 - aw, cy - 2, aw, BTN_H), al, K_SECONDARY, -1, !A.busy)) {
            int k = (int)addable.size();
            ui.defer([addable, k] {
                if (k == 1) { mysetup_add(addable); return; }
                show_dialog(L"Add your lines to Surreal's settings?", fmt(L"%d of your lines go after Surreal's own, so yours win. The preset becomes Custom. You can undo each one here.", k),
                            { L"Cancel", L"Add them" }, 1, [addable](int b) { if (b == 1) mysetup_add(addable); });
            });
        }
    }
    cy += 28 + 6;
    ui.text(R(x + 20, cy, w - 40, ih + 2), intro, F_SMALL, T.text2, A_LEFT, true);
    cy += ih + 14;
    int f2 = segmented(uid("myfilter"), R(x + 20, cy, std::min(fw, w - 40), SEG_H), fl, filt);
    if (f2 >= 0 && f2 != filt) ui.defer([f2] { A.cmp_filter = f2; });
    cy += SEG_H + 14;
    // columns: setting 36%, three values 17% each, action 13%
    float tx0 = x + 20, tw = w - 40;
    float c1 = tx0, c2 = c1 + tw * 0.36f, c3 = c2 + tw * 0.17f, c4 = c3 + tw * 0.17f, c5 = c4 + tw * 0.17f;
    ui.fill(R(x + 1, cy, w - 2, HH), T.surf2);
    auto head = [&](float hx, const wstr& t) { ui.text(R(hx, cy, 200, HH), caps(t), F_CAPS, T.text3); };
    head(c1, L"Setting"); head(c2, L"Game's own"); head(c3, L"Mine"); head(c4, L"Surreal's");
    cy += HH;
    if (rows.empty()) {
        ui.text(R(c1, cy, tw, RH), L"Nothing in this list.", F_SMALL, T.text3);
        cy += RH;
    }
    for (size_t i = 0; i < rows.size(); ++i) {
        const CmpRow& r = *rows[i];
        if (i) ui.line(tx0, cy + 0.5f, tx0 + tw, cy + 0.5f, T.border);
        wstr where = (r.cvar ? wstr(L"Engine.ini") : r.file + L".ini") + L"  \x00B7  [" + (r.cvar && ieq(r.file, L"DeviceProfiles") ? L"SystemSettings" : r.section) + L"]";
        if (ieq(r.file, L"DeviceProfiles") && r.cvar) where = L"DeviceProfiles.ini  \x00B7  +CVars";
        float sw1 = c2 - c1 - 12;
        if (!r.title.empty()) {
            ui.text(R(c1, cy + 8, sw1, 20), cut_text(r.title, F_BODY_B, sw1), F_BODY_B, T.text);
            wstr sub = cut_text(r.key + L"  \x00B7  " + where, F_SMALL, sw1);
            ui.text(R(c1, cy + 28, sw1, 18), sub, F_SMALL, T.text3);
            tip(R(c1, cy, sw1, RH), r.key + L" (" + where + L")");
        } else {
            wstr k = cut_text(r.key, F_MONO, sw1);
            ui.text(R(c1, cy + 8, sw1, 20), k, F_MONO, T.text);
            ui.text(R(c1, cy + 28, sw1, 18), cut_text(where, F_SMALL, sw1), F_SMALL, T.text3);
            if (k != r.key) tip(R(c1, cy, sw1, RH), r.key);
        }
        value_cell(R(c2, cy, c3 - c2, RH), L"", L"Game decides", false);
        value_cell(R(c3, cy, c4 - c3, RH), r.mine, L"Game decides", r.kind == CMP_DIFF);
        value_cell(R(c4, cy, c5 - c4, RH), r.rec, L"Game decides", false);
        if (r.kind == CMP_DIFF || r.kind == CMP_MINE) {
            CmpRow copy = r;
            if (mysetup_added(r)) {
                float pw = pill(c5, cy + 16, L"Added", T.ok, T.ok_bg);
                int uidv = uid(L"myundo" + r.file + r.section + r.key + r.mine);
                float uw = ui.text_w(L"Undo", F_SMALL_B);
                R ur(c5 + pw + 8, cy + 15, uw + 4, 22);
                bool hot = ui.hit(uidv, ur);
                ui.text(ur, L"Undo", F_SMALL_B, hot ? T.acc_hover : T.acc);
                if (ui.take_click(uidv)) ui.defer([copy] { mysetup_remove(copy); });
            } else {
                int uidv = uid(L"myadd" + r.file + r.section + r.key + r.mine);
                wstr al = L"Add to Surreal";
                float aw = ui.text_w(al, F_SMALL_B);
                R ar(c5, cy + 15, std::min(aw + 4, x + w - 20 - c5), 22);
                bool hot = ui.hit(uidv, ar) && !A.busy;
                ui.text(ar, cut_text(al, F_SMALL_B, ar.w), F_SMALL_B, hot ? T.acc_hover : T.acc);
                if (!A.busy && ui.take_click(uidv)) ui.defer([copy] { mysetup_add({ copy }); });
            }
        }
        cy += RH;
    }
    cy += 16;
    ui.text(R(x + 20, cy, ui.text_w(L"To compare, switch to each one and run the stutter check.", F_SMALL) + 4, tip_h), L"To compare, switch to each one and run the stutter check.", F_SMALL, T.text3);
    if (link(uid("myverify"), x + 20 + ui.text_w(L"To compare, switch to each one and run the stutter check.", F_SMALL) + 12, cy, L"Open Verify", F_SMALL_B)) ui.defer([] { A.tab = TAB_VERIFY; A.body_scroll = 0; });
    y += h + 12;
}

// ---------------------------------------------------------------- advanced
static void draw_advanced(float x, float y0, float w, float& y) {
    Game& g = *G();
    y = y0;
    bool own = g.unreal() || g.engine == E_UNITY || g.engine == E_FROSTBITE;
    wstr help = g.engine == E_UNITY ? L"One key=value per line, added to boot.config. Start-up options start with [Args]."
              : g.engine == E_FROSTBITE ? L"One command per line, added to user.cfg." + wstr(A.ish.installed ? L" Ishimura Patch settings name their section: [Ishimura:Fix]Suballocate=0." : L"")
              : L"One setting per line, for example r.Name=1. Yours win over Surreal's.";
    float h = 0;
    if (own) {
    float hh = learn_h(w - 40, help, L"advanced");
    h = 16 + 24 + hh + 12 + 220 + 16 + (A.entry_errors.empty() ? 0 : ui.text_h(A.entry_errors, F_SMALL, w - 40) + 8);
    card(R(x, y, w, h));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"Your own lines", F_H3, T.text);
    learn_text(x + 20, y + 42, w - 40, help, L"advanced");
    R ed(x + 20, y + 42 + hh + 12, w - 40, 220);
    ui.mark("field", ed);
    ui.fill(ed, T.surf2, 6);
    ui.stroke(ed, GetFocus() == A.ed_custom && A.ed_custom ? T.focus : T.border2, 6);
    A.r_custom = ed.inset(10, 8);
    wstr example = g.engine == E_UNITY ? L"; for example\njob-worker-count=6" : g.engine == E_FROSTBITE ? L"; for example\nGameTime.MaxVariableFps 90" : L"; for example\nr.Tonemapper.Sharpen=0.8";
    if (box_hidden(A.ed_custom)) {
        ui.push_clip(A.r_custom);
        ui.text(A.r_custom, A.s.custom.empty() ? example : A.s.custom, F_MONO, A.s.custom.empty() ? T.text3 : T.text, A_LEFT, true);
        ui.pop_clip();
    }
    if (!A.entry_errors.empty()) ui.text(R(x + 20, ed.b() + 8, w - 40, 200), A.entry_errors, F_SMALL, T.warn, A_LEFT, true);
    y += h + 12;
    }
    // launch options
    wstr lhelp = g.unreal() ? L"Used when you press Play here, for example -dx12 for ray tracing."
                            : L"Used when you press Play here, after Surreal's own.";
    wstr all_args = launch_args_for(Selection(), A.entries);
    if (!g.unreal() && !all_args.empty() && g.store == ST_STEAM)
        lhelp += L"\nStarting from Steam instead? Copy these into the game's Launch Options there: "
                 + all_args + L"\nRestore can't remove those: delete them in Steam.";
    float lh = ui.text_h(lhelp, F_SMALL, w - 40);
    h = 16 + 24 + lh + 12 + BTN_H + 16;
    card(R(x, y, w, h));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"Launch options", F_H3, T.text);
    ui.text(R(x + 20, y + 42, w - 40, lh + 2), lhelp, F_SMALL, T.text2, A_LEFT, true);
    R ar(x + 20, y + 42 + lh + 12, w - 40, BTN_H);
    ui.mark("field", ar);
    ui.fill(ar, T.surf2, 6);
    ui.stroke(ar, GetFocus() == A.ed_args && A.ed_args ? T.focus : T.border2, 6);
    A.r_args = ar.inset(10, 8);
    if (box_hidden(A.ed_args)) ui.text(R(ar.x + 12, ar.y, ar.w - 24, ar.h), A.s.launch_args.empty() ? L"None" : A.s.launch_args, F_MONO, A.s.launch_args.empty() ? T.text3 : T.text);
    y += h + 12;
    // preview
    wstr pv;
    wstr cur_file, cur_sec;
    for (auto& e : A.entries) {
        if (!g.unreal()) {
            if (ieq(e.file, L"Args")) continue;
            if (e.file != cur_file) { if (!pv.empty()) pv += L"\n"; pv += L"; " + other_file_path(g, e.file) + L"\n"; cur_file = e.file; cur_sec.clear(); }
            if (!e.section.empty() && e.section != cur_sec) { pv += L"[" + e.section + L"]\n"; cur_sec = e.section; }
            pv += ieq(e.file, L"UserCfg") ? e.key + L" " + e.value + L"\n" : e.key + L"=" + e.value + L"\n";
            continue;
        }
        if (e.file != cur_file) { if (!pv.empty()) pv += L"\n"; pv += L"; " + config_file(g, e.file) + L"\n"; cur_file = e.file; cur_sec.clear(); }
        if (e.section != cur_sec) { pv += L"[" + e.section + L"]\n"; cur_sec = e.section; }
        pv += e.key + L"=" + e.value + L"\n";
    }
    if (!g.unreal() && !all_args.empty()) { if (!pv.empty()) pv += L"\n"; pv += L"; Start-up options, when the game starts with Play here\n" + all_args + L"\n"; }
    if (pv.empty()) pv = L"Nothing: the game's own settings.";
    float ph = ui.text_h(pv, F_MONO, w - 40);
    h = 16 + 24 + 8 + ph + 20;
    card(R(x, y, w, h));
    ui.text(R(x + 20, y + 16, w - 40, 24), L"What Apply writes", F_H3, T.text);
    ui.text(R(x + 20, y + 48, w - 40, ph + 4), pv, F_MONO, T.text2, A_LEFT, true);
    y += h + 12;
}

// ---------------------------------------------------------------- settings page
// A card with a name, one control (at col, y + 14) and a text under it. Returns its height.
static float settings_row(float x, float y, float w, float col, const wstr& title, const wstr& body) {
    float tw = x + w - 20 - col, bh = ui.text_h(body, F_SMALL, tw), h = 14 + BTN_H + 6 + bh + 14;
    card(R(x, y, w, h));
    row_name(x + 20, y + 14, title);
    ui.text(R(col, y + 14 + BTN_H + 6, tw, bh + 2), body, F_SMALL, T.text2, A_LEFT, true);
    return h;
}
static void draw_settings(float x0, float w0) {
    float x = x0 + PAD, w = std::min(w0 - 2 * PAD, 1040.f);
    R body(x0, 0, w0, ui.H);
    if (ui.wheel != 0 && body.has(ui.mx, ui.my)) { A.body_scroll -= ui.wheel; ui.wheel = 0; }
    A.body_scroll = std::max(0.f, std::min(A.body_scroll, A.body_max));
    ui.push_clip(body);
    float y = 36 - A.body_scroll;
    ui.text(R(x, y, w, 38), L"Settings", F_TITLE, T.text);
    y += 56;
    // Every control on this page starts in one column, and the buttons are equally wide.
    static const wchar_t *THEME = L"Theme", *TEXT = L"Text size", *WINDOW = L"Window size", *BACKUP = L"Settings backup", *GAMES = L"Games", *STARTUP = L"Check at startup", *REMOVE = L"Uninstall";
    float col = x + 20 + names_w({ THEME, TEXT, WINDOW, BACKUP, GAMES, STARTUP, REMOVE }) + 14, tw = x + w - 20 - col;
    float bw = std::max({ btn_w(L"Reset", false), btn_w(L"Change", false), btn_w(L"Look again", true), btn_w(L"Uninstall Surreal", false) });
    // appearance
    {
        std::vector<wstr> th = { L"Dark", L"Light", L"Match Windows" };
        std::vector<wstr> ts = { L"70%", L"85%", L"100%", L"125%", L"150%" };
        wstr hint = L"Dragging the window's width resizes everything until Surreal closes.";
        float hh = ui.text_h(hint, F_SMALL, tw), h = 14 + 3 * BTN_H + 2 * 12 + 6 + hh + 14, ry = y + 14;
        card(R(x, y, w, h));
        row_name(x + 20, ry, THEME);
        int cur = A.theme_pref == L"light" ? 1 : A.theme_pref == L"system" ? 2 : 0;
        int c = segmented(uid("theme"), R(col, ry, seg_w(th), SEG_H), th, cur);
        if (c >= 0 && c != cur) ui.defer([c] { A.theme_pref = c == 1 ? L"light" : c == 2 ? L"system" : L"dark"; ini_write(app_ini(), L"App", L"Theme", &A.theme_pref); apply_theme_pref(); settings_changed(); });
        ry += BTN_H + 12;
        row_name(x + 20, ry, TEXT);
        int tcur = 2;
        for (int i = 0; i < TEXT_STOP_COUNT; ++i) if (TEXT_STOPS[i] == A.text_size) tcur = i;
        int t = slider(uid("textsize"), R(col, ry, 330, SEG_H), ts, tcur);
        if (t >= 0 && t != tcur) ui.defer([t] { set_text_size(TEXT_STOPS[t]); });
        ry += BTN_H + 12;
        row_name(x + 20, ry, WINDOW);
        R rr(col, ry, bw, BTN_H);
        if (button(uid("winreset"), rr, L"Reset", K_SECONDARY)) ui.defer([] { reset_window(); });
        tip(rr, L"Resets the window to the size for this text size.");
        ui.text(R(col, ry + BTN_H + 6, tw, hh + 2), hint, F_SMALL, T.text2, A_LEFT, true);
        y += h + 12;
    }
    // backup
    wstr bk = ini_read(app_ini(), L"Backup", L"Folder");
    wstr bb = bk.empty() ? L"Off. Deleting the Surreal folder also deletes your settings."
                         : L"A copy of your choices is kept in " + bk + L".";
    float h = settings_row(x, y, w, col, BACKUP, bb);
    if (button(uid("bkchange"), R(col, y + 14, bw, BTN_H), L"Change", K_SECONDARY)) ui.defer([] { open_settings_backup_choice(false); });
    y += h + 12;
    // games
    h = settings_row(x, y, w, col, GAMES, fmt(L"%d %s found in your game stores and your own list.", (int)A.games.size(), A.games.size() == 1 ? L"game" : L"games"));
    if (button(uid("rescan"), R(col, y + 14, bw, BTN_H), L"Look again", K_SECONDARY, I_REFRESH, !A.scanning)) ui.defer([] { start_scan(); });
    y += h + 12;
    // about: the Check at startup switch, version, developer and license, the support and source links, and the closed Credits line
    {
        static const wchar_t* ASKS = L"Asks GitHub for a newer version, at most once a day.";
        wstr top = L"Surreal " SURREAL_VERSION L", portable: everything it keeps is in " + no_slash(g_data_dir) + L"."
            L"\nDeveloped by EeK9X. License: GPL-3.0 \x00B7 \x00A9 2026 EeK9X.";
        float th = ui.text_h(top, F_SMALL, w - 40), ah = ui.text_h(ASKS, F_SMALL, tw);
        const float LH = 24, SH = 16 + 22 + 6 + BTN_H + 4 + ah + 12;   // down to the line under the switch
        h = SH + 12 + th + 2 + LH * (A.credits_open ? 4 : 3) + 12;
        card(R(x, y, w, h));
        ui.text(R(x + 20, y + 16, w - 40, 22), L"About", F_H3, T.text);
        A.r_startup = R(col, y + 16 + 22 + 6 + 6, 40, 20);
        if (switch_row(uid("startup"), x + 20, A.r_startup.y - 6, col, STARTUP, A.check_at_startup, true)) ui.defer([] { set_check_at_startup(!A.check_at_startup); });
        ui.text(R(col, A.r_startup.y - 6 + BTN_H + 4, tw, ah + 2), ASKS, F_SMALL, T.text2, A_LEFT, true);
        ui.line(x + 20, y + SH - 0.5f, x + w - 20, y + SH - 0.5f, T.border);
        ui.text(R(x + 20, y + SH + 12, w - 40, th + 2), top, F_SMALL, T.text2, A_LEFT, true);
        // Links open the browser only when clicked. The Ko-fi line sits right under the license line.
        auto web_link = [&](const char* key, float ly, const wchar_t* text, const wchar_t* url) -> R {
            float lw = ui.text_w(text, F_SMALL);
            R kr(x + 20, ly, lw + 4, LH);
            int id = uid(key);
            bool hot = ui.hit(id, kr);
            ui.text(kr, text, F_SMALL, hot ? T.acc_hover : T.acc);
            if (hot) ui.line(kr.x, kr.cy() + 8, kr.x + lw, kr.cy() + 8, T.acc_hover);
            if (ui.take_click(id)) { wstr u = url; ui.defer([u] { open_shell(u); }); }
            return R(kr.x, kr.y, lw, kr.h);
        };
        float ly = y + SH + 12 + th + 2;
        R kr = web_link("kofi", ly, KOFI_TEXT, KOFI_URL);
        A.r_kofi = R(kr.x, kr.y + A.body_scroll, kr.w, kr.h);
        web_link("source", ly + LH, L"Source code: github.com/" SURREAL_REPO, L"https://github.com/" SURREAL_REPO);
        // What others made that is inside Surreal.exe, and the license texts.
        R cr(x + 20, ly + LH * 2, ui.text_w(L"Credits", F_SMALL) + 18, LH);
        int cid = uid("credits");
        ui.text(cr, L"Credits", F_SMALL, ui.hit(cid, cr) ? T.text : T.text2);
        ui.icon(A.credits_open ? I_CHEVRON_D : I_CHEVRON_R, cr.r() - 8, cr.cy(), 11, T.text2);
        if (ui.take_click(cid)) ui.defer([] { A.credits_open = !A.credits_open; });
        if (A.shot) A.spots.push_back({ L"credits", cr });
        if (A.credits_open) {
            static const wchar_t* PARTS = L"MinGW-w64.";
            float pw = ui.text_w(PARTS, F_SMALL) + 10, cy = ly + LH * 3;
            ui.text(R(x + 20, cy, pw, LH), PARTS, F_SMALL, T.text2);
            if (link(uid("licenses"), x + 20 + pw, cy + 1, L"License texts", F_SMALL)) ui.defer([] { open_licenses(); });
            if (A.shot) A.spots.push_back({ L"license texts", R(x + 20 + pw, cy, 60, LH) });
        }
    }
    y += h + 12;
    // uninstall
    h = settings_row(x, y, w, col, REMOVE, L"Takes Surreal out of your games and removes it. You can keep your choices.");
    if (button(uid("uninstall"), R(col, y + 14, bw, BTN_H), L"Uninstall Surreal", K_DANGER)) ui.defer([] { uninstall_flow(); });
    y += h + 12;
    A.body_max = std::max(0.f, y + A.body_scroll - ui.H + 24);
    if (A.body_scroll > A.body_max) ui.defer([] {});   // drawn again at once
    ui.pop_clip();
}

// ---------------------------------------------------------------- empty states
static void draw_empty(float x0, float w) {
    float cx = x0 + w / 2, cy = ui.H / 2 - 40;
    if (A.scanning) {
        float t = (float)(GetTickCount64() % 1200) / 1200.f;
        ui.ring(cx, cy - 30, 18, T.border2, 3);
        D2D1_POINT_2F p0 = D2D1::Point2F(cx + 18 * cosf(t * 6.283f), cy - 30 + 18 * sinf(t * 6.283f));
        ui.circle(p0.x, p0.y, 3.5f, T.acc);
        ui.text(R(x0, cy + 4, w, 28), L"Looking for games", F_H2, T.text, A_CENTER);
        ui.text(R(x0, cy + 36, w, 22), A.scan_text, F_BODY, T.text3, A_CENTER);
        return;
    }
    ui.circle(cx, cy - 30, 28, alpha(T.acc, 0.14f));
    ui.icon(I_SEARCH, cx, cy - 30, 24, T.acc);
    ui.text(R(x0, cy + 14, w, 28), A.games.empty() ? L"No games found yet" : L"Pick a game", F_H2, T.text, A_CENTER);
    ui.text(R(x0 + w / 2 - 260, cy + 46, 520, 60), A.games.empty() ? L"Click Add game and pick the game's program file."
                                                                   : L"Choose a game on the left to see what Surreal can fix and upgrade.", F_BODY, T.text2, A_CENTER, true);
    if (A.games.empty()) {
        float bw = std::max(btn_w(L"Add game", true), btn_w(L"Look again", true)), bx = cx - bw - 4;
        if (button(uid("emptyadd"), R(bx, cy + 110, bw, BTN_H), L"Add game", K_PRIMARY, I_PLUS)) ui.defer([] { add_game_dialog(); });
        if (button(uid("emptyscan"), R(bx + bw + 8, cy + 110, bw, BTN_H), L"Look again", K_SECONDARY, I_REFRESH)) ui.defer([] { start_scan(); });
    }
}

// ---------------------------------------------------------------- dialog and toast
static void draw_dialog() {
    Dialog& d = *A.dlg;
    ui.layer = 1;
    R all(0, 0, ui.W, ui.H);
    ui.fill(all, rgb(0x000000, T.dark ? 0.6f : 0.35f));
    ui.hit(uid("dlgbg"), all, false);
    // the link button sits under the body; the rest are buttons
    std::vector<int> btns;
    for (int i = 0; i < (int)d.buttons.size(); ++i) if (i != d.link) btns.push_back(i);
    int n = (int)btns.size();
    float widest = 0;
    for (int i : btns) widest = std::max(widest, btn_w(d.buttons[i], false));
    float total = n * widest + (n - 1) * 8;
    float w = std::min(ui.W - 64, std::max(520.f, total + 56));
    bool stack = !d.progress && total > w - 56;   // too many to sit in a row: one per line
    float bh = ui.text_h(d.body, F_BODY, w - 56);
    float lk = d.link >= 0 ? 30 : 0;
    float btn_area = d.progress ? (d.cancelable ? 40 + 16 + BTN_H : 40) : stack ? n * (BTN_H + 8) - 8 : BTN_H;
    float h = 28 + 30 + 10 + bh + lk + 28 + btn_area + 24;
    R r((ui.W - w) / 2, (ui.H - h) / 2, w, h);
    ui.fill(R(r.x, r.y + 8, r.w, r.h), rgb(0x000000, 0.3f), 14);
    ui.mark("card", r);
    ui.fill(r, T.surf, 14);
    ui.stroke(r, T.border2, 14);
    ui.text(R(r.x + 28, r.y + 28, w - 56, 30), d.title, F_H2, T.text);
    ui.text(R(r.x + 28, r.y + 68, w - 56, bh + 4), d.body, F_BODY, T.text2, A_LEFT, true);
    auto press = [](int k) { ui.defer([k] { auto cb = A.dlg ? A.dlg->done : nullptr; A.dlg.reset(); if (cb) cb(k); }); };
    if (d.link >= 0 && link(uid("dlglink"), r.x + 28, r.y + 68 + bh + 10, d.buttons[d.link], F_BODY_B)) press(d.link);
    float by = r.b() - 24 - btn_area;
    auto kind_of = [&](int i) { return i == d.danger ? K_DANGER : i == d.primary ? K_PRIMARY : K_SECONDARY; };
    if (d.progress) {
        R bar(r.x + 28, by + 6, w - 56, 6);
        ui.fill(bar, T.surf2, 3);
        if (d.frac >= 0) ui.fill(R(bar.x, bar.y, bar.w * (float)std::min(1.0, d.frac), bar.h), T.acc, 3);
        else { float t = (float)(GetTickCount64() % 1400) / 1400.f; ui.fill(R(bar.x + (bar.w - 120) * t, bar.y, 120, bar.h), T.acc, 3); }
        ui.text(R(r.x + 28, by + 16, w - 56, 20), d.detail, F_SMALL, T.text3);
        if (d.cancelable) {
            float cw = btn_w(L"Cancel", false);
            bool downloading = d.frac < 1 && !g_http_cancel;
            if (button(uid("dlgcancel"), R(r.r() - 28 - cw, by + 56, cw, BTN_H), g_http_cancel ? L"Canceling" : L"Cancel", K_SECONDARY, -1, downloading)) { g_http_cancel = true; invalidate(); }
        }
    } else if (stack) {
        // primary first, then the rest in their order
        std::vector<int> order;
        if (d.primary >= 0) order.push_back(d.primary);
        for (int i : btns) if (i != d.primary) order.push_back(i);
        for (int i : order) {
            if (button(uid("dlgbtn", i), R(r.x + 28, by, w - 56, BTN_H), d.buttons[i], kind_of(i))) press(i);
            by += BTN_H + 8;
        }
    } else {
        for (int k = 0; k < n; ++k) {
            int i = btns[k];
            R br = row_btn(r.x + 28, by, w - 56, k, n, d.buttons[i]);
            if (n == 1) br.x = r.r() - 28 - br.w;
            if (button(uid("dlgbtn", i), br, d.buttons[i], kind_of(i))) press(i);
        }
    }
    ui.layer = 0;
}
static void draw_toast() {
    if (A.toast.empty() || GetTickCount64() > A.toast_until) return;
    float maxw = std::min(520.f, ui.W - SW - 64);
    float w = std::min(ui.text_w(A.toast, F_BODY) + 96, maxw);
    float th = ui.text_h(A.toast, F_BODY, w - 96);
    float h = std::max(48.f, th + 26);
    bool bar = G() && !A.settings_open && pending_count();
    float x = ui.W - PAD - w, y = ui.H - (bar ? 72 : 32) - 16 - h;
    R r(x, y, w, h);
    ui.fill(R(x, y + 4, w, h), rgb(0x000000, 0.25f), 10);
    ui.fill(r, T.dark ? T.hover : rgb(0x1C2129), 10);
    ui.stroke(r, T.dark ? T.border2 : rgb(0x1C2129), 10);
    Col c = A.toast_kind == 2 ? T.warn : A.toast_kind == 3 ? T.bad : T.ok;
    ui.icon(A.toast_kind ? I_WARN : I_CHECK, x + 24, r.cy(), 14, c, 1.8f);
    Col fg = T.dark ? T.text : rgb(0xECEFF4);
    ui.text(R(x + 44, y + (h - th) / 2, w - 96, th + 2), A.toast, F_BODY, fg, A_LEFT, true);
    R xr(r.r() - 40, r.cy() - 14, 28, 28);
    int id = uid("toastx");
    bool hot = ui.hit(id, xr);
    if (hot) ui.fill(xr, alpha(fg, 0.12f), 6);
    ui.icon(I_X, xr.cx(), xr.cy(), 11, alpha(fg, 0.8f), 1.6f);
    if (ui.take_click(id)) ui.defer([] { A.toast.clear(); });
}
// Tooltips: after 500 ms on the same spot, under the control, inside the window, wrapped at 320; gone after 8 s.
static void draw_tip() {
    ULONGLONG now = GetTickCount64();
    if (A.tip.empty()) { A.tip_shown.clear(); return; }
    if (A.tip != A.tip_shown) {
        A.tip_shown = A.tip; A.tip_since = now;
        if (A.hwnd && !A.shot) { SetTimer(A.hwnd, TM_TIP, 520, nullptr); SetTimer(A.hwnd, TM_TIP_END, 8020, nullptr); }
    }
    if (!A.shot && (now - A.tip_since < 500 || now - A.tip_since > 8000)) return;
    const float maxw = 320, padx = 10, pady = 6;
    float w = std::min(maxw, ui.text_w(A.tip, F_SMALL) + 4);
    float th = ui.text_h(A.tip, F_SMALL, w);
    R r(0, A.tip_y, w + 2 * padx, th + 2 * pady);
    r.x = std::max(8.f, std::min(A.tip_x - r.w / 2, ui.W - r.w - 8));
    if (r.b() > ui.H - 8) r.y = std::max(8.f, ui.H - 8 - r.h);
    ui.fill(R(r.x, r.y + 2, r.w, r.h), rgb(0x000000, T.dark ? 0.35f : 0.12f), 6);
    ui.fill(r, T.dark ? T.surf2 : T.surf, 6);
    ui.stroke(r, T.border2, 6);
    ui.text(R(r.x + padx, r.y + pady, w + 2, th + 2), A.tip, F_SMALL, T.text, A_LEFT, true);
}
// The resize grip: six small dots in the bottom-right corner, in the muted color.
static void draw_grip() {
    if (A.shot && ui.W < 400) return;
    float x = ui.W - 5, y = ui.H - 5;
    for (int i = 0; i < 3; ++i) for (int j = 0; j <= i; ++j) ui.circle(x - (i - j) * 4.f, y - j * 4.f, 1.1f, T.text3);
}

// ---------------------------------------------------------------- the frame
void draw_app() {
    bool presets = A.presets_open && G() && !A.settings_open, menu = A.tab_menu.strip >= 0 && G() && !A.settings_open;
    ui.overlay_layer = A.dlg || presets || menu ? 1 : 0;
    A.spots.clear();
    ui.begin();
    A.tip.clear();
    ui.fill(R(0, 0, ui.W, ui.H), T.bg);
    A.r_search = A.r_custom = A.r_args = R();
    draw_sidebar();
    float x0 = SW, w = ui.W - SW;
    Game* g = G();
    if (A.settings_open) draw_settings(x0, w);
    else if (!g) draw_empty(x0, w);
    else {
        int pend = pending_count();
        float bottom = pend ? 72 : 32;
        // The header scrolls away with the content; a compact bar and the tabs stay on top.
        R view(x0, 0, w, ui.H - bottom);
        if (ui.wheel != 0 && view.has(ui.mx, ui.my)) { A.body_scroll -= ui.wheel; ui.wheel = 0; }
        A.body_scroll = std::max(0.f, std::min(A.body_scroll, A.body_max));
        ui.push_clip(view);
        ui.translate(0, -A.body_scroll);
        float y = draw_header(x0, w);
        float cw = std::min(w - 2 * PAD, 1040.f), cx = x0 + PAD;
        float end = y;
        switch (A.tab) {
        case TAB_OVERVIEW: draw_overview(cx, draw_presets(cx, y, cw), cw, end); break;
        case TAB_UPSCALER: draw_upscaler(cx, y, cw, end); break;
        case TAB_HDR: draw_hdr(cx, y, cw, end); break;
        case TAB_VERIFY: draw_verify(cx, y, cw, end); break;
        case TAB_TOOLS: draw_tools(cx, y, cw, end); break;
        case TAB_ADVANCED: draw_advanced(cx, y, cw, end); break;
        case TAB_MYSETUP: draw_mysetup(cx, y, cw, end); break;
        default: {
            int cat = cat_of_tab(A.tab);
            if (g->engine == E_FROSTBITE) {
                // The file may be ignored by newer Frostbite games: say so until the proof test settles it.
                const wstr& res = A.proof_result;
                bool clicked = false;
                if (res == L"no") end = y + banner(cx, y, cw, 3, L"This game ignores user.cfg", L"So the user.cfg settings below have no effect. The stutter check and tools still work." + wstr(A.ish.installed ? L" Ishimura Patch's options still apply." : L"")) + 24;
                else if (res != L"yes") { end = y + banner(cx, y, cw, 2, L"Not confirmed yet", L"Newer Frostbite games can ignore this file. Run the proof test under Verify to check.", L"Open Verify", uid("fbverify"), &clicked) + 24; if (clicked) ui.defer([] { A.tab = TAB_VERIFY; A.body_scroll = 0; }); }
                y = end;
            }
            if (cat == C_STUTTER && scs_supports(*g)) end = y = y + draw_scskiller(cx, y, cw) + 24;
            if (cat == C_LIGHTING && g->unreal() && g->ue_major == 4 && A.caps.rt == T_UNKNOWN) {
                end = y + banner(cx, y, cw, 0, L"Ray tracing depends on the game",
                    L"These do nothing in a game that was built without ray tracing.") + 24;
                y = end;
            }
            end = draw_cat(cat, cx, y, cw);
        }
        }
        A.body_max = std::max(0.f, end + 48 - view.h);
        if (A.body_scroll > A.body_max) ui.defer([] {});
        ui.translate(0, A.body_scroll);
        float sticky = draw_sticky(x0, w);
        // keep native boxes inside the visible area, below the sticky bar
        auto vis = [&](R& r) { if (r.w <= 0) return; R s(r.x, r.y - A.body_scroll, r.w, r.h); if (s.y < view.y + sticky || s.b() > view.b()) r = R(); else r = s; };
        vis(A.r_custom); vis(A.r_args);
        ui.pop_clip();
        // bottom bar
        if (pend) {
            R bar(x0, ui.H - 72, w, 72);
            ui.fill(bar, T.surf);
            ui.line(x0, bar.y + 0.5f, x0 + w, bar.y + 0.5f, T.border);
            ui.mark("frame", R(x0 + PAD, bar.y, 24, 72));
            ui.circle(x0 + PAD + 12, bar.cy(), 12, alpha(T.acc, 0.16f));
            ui.text(R(x0 + PAD, bar.y, 24, 72), fmt(L"%d", std::min(pend, 99)), F_SMALL_B, T.acc, A_CENTER);
            ui.text(R(x0 + PAD + 40, bar.y + 15, w - 400, 22), fmt(L"%d %s not applied yet", pend, pend == 1 ? L"change" : L"changes"), F_BODY_B, T.text);
            ui.text(R(x0 + PAD + 40, bar.y + 37, w - 400, 20), A.running ? L"Close the game to apply. Settings take effect at the next start." : L"Takes effect next time the game starts. A backup is made first.", F_SMALL, T.text3);
            float aw = std::max(btn_w(L"Apply", false) + 24, btn_w(L"Discard", false));
            if (button(uid("apply"), R(x0 + w - PAD - aw, bar.y + 20, aw, BTN_H), L"Apply", K_PRIMARY, -1, !A.running && !A.busy)) ui.defer([] { do_apply(false); });
            if (button(uid("discard"), R(x0 + w - PAD - 2 * aw - 8, bar.y + 20, aw, BTN_H), L"Discard", K_SECONDARY, -1, !A.busy)) ui.defer([] { discard_changes(); });
        } else {
            R bar(x0, ui.H - 32, w, 32);
            ui.fill(bar, T.bg);
            ui.line(x0, bar.y + 0.5f, x0 + w, bar.y + 0.5f, T.border);
            ui.text(R(x0 + PAD, bar.y, w - 2 * PAD, 32), L"Portable  \x00B7  Saved in " + no_slash(g_app_dir), F_SMALL, T.text3);
        }
    }
    if (!A.dlg) draw_toast();
    if (A.dlg) draw_dialog();
    else if (presets) draw_presets_over();
    else if (menu) draw_tab_menu();
    draw_tip();
    draw_grip();
    ui.end();
}
