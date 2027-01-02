// Surreal: a small immediate-mode UI toolkit on Direct2D and DirectWrite.
// Every frame lays out and draws everything; widgets register hit areas; input from the last frame decides hover/press.
#pragma once
#include "common.h"
#include <d2d1.h>
#include <dwrite.h>
#include <wincodec.h>

typedef D2D1_COLOR_F Col;
Col rgb(unsigned hex, float a = 1.f);
Col mix(Col a, Col b, float t);
Col alpha(Col c, float a);

struct Theme {
    bool dark = true;
    Col bg, side, surf, surf2, hover, pressed, border, border2, text, text2, text3, acc, acc_hover, acc_pressed, focus, on_acc;
    Col ok, ok_bg, warn, warn_bg, bad, bad_bg, info_bg;
};
extern Theme T;
void set_theme(bool dark);

struct R {
    float x = 0, y = 0, w = 0, h = 0;
    R() {}
    R(float x_, float y_, float w_, float h_) : x(x_), y(y_), w(w_), h(h_) {}
    float r() const { return x + w; }
    float b() const { return y + h; }
    float cx() const { return x + w / 2; }
    float cy() const { return y + h / 2; }
    bool has(float px, float py) const { return px >= x && px < x + w && py >= y && py < y + h; }
    R inset(float d) const { return R(x + d, y + d, w - 2 * d, h - 2 * d); }
    R inset(float dx, float dy) const { return R(x + dx, y + dy, w - 2 * dx, h - 2 * dy); }
    D2D1_RECT_F d2d() const { return D2D1::RectF(x, y, x + w, y + h); }
};

enum FontId { F_TITLE, F_H2, F_BIG, F_H3, F_BODY, F_BODY_B, F_SMALL, F_SMALL_B, F_CAPS, F_MONO, F_BRAND, F_LABEL, F_COUNT };
enum Align { A_LEFT, A_CENTER, A_RIGHT };
enum Icon { I_CHECK, I_X, I_DASH, I_QUESTION, I_WARN, I_INFO, I_PLUS, I_GEAR, I_PLAY, I_FOLDER, I_SEARCH, I_CHEVRON_R, I_CHEVRON_D,
            I_BOLT, I_EYE, I_SPARK, I_SUN, I_TARGET, I_SHIELD, I_REFRESH, I_COPY, I_TOOL, I_LOCK, I_RESTORE };

struct Ui {
    // set by the host
    ID2D1RenderTarget* rt = nullptr;
    float W = 0, H = 0;             // size in DIPs
    float mx = -1, my = -1;         // mouse in DIPs
    bool mouse_down = false;
    float press_x = 0, press_y = 0; // where the button went down
    int rclicked = 0;               // id under the mouse when the right button came up (consumed once)
    int pressed = 0;                // id under the mouse at button down
    int clicked = 0;                // id released over this frame (consumed once)
    float wheel = 0;                // wheel delta in DIPs this frame
    int overlay_layer = 0;          // hits registered at this layer or above get input when an overlay is open
    // per-frame
    int hot = 0;                    // id under the mouse (from the previous frame's hits)
    int cursor_hand = 0;
    struct Hit { R r; int id; int layer; bool hand; };
    std::vector<Hit> hits, last_hits;
    std::vector<R> tips, last_tips; // areas with a tooltip
    int layer = 0;
    std::vector<std::function<void()>> deferred;
    float tx = 0, ty = 0;
    std::vector<R> clips;
    // What was drawn where, for the layout test (--layout): kept only while marking.
    struct Mark { const char* kind; R r; wstr text; int layer; bool page; int lines; };
    std::vector<Mark> marks;
    bool marking = false;
    void mark(const char* kind, const R& r, const wstr& text = L"", int lines = 1) { if (marking) marks.push_back({ kind, R(r.x + tx, r.y + ty, r.w, r.h), text, layer, !clips.empty(), lines }); }

    void begin();
    void end();
    void defer(std::function<void()> f) { deferred.push_back(std::move(f)); }

    // drawing
    void fill(const R& r, Col c, float radius = 0);
    void stroke(const R& r, Col c, float radius = 0, float width = 1);
    void line(float x1, float y1, float x2, float y2, Col c, float width = 1);
    void circle(float cx, float cy, float rad, Col c);
    void ring(float cx, float cy, float rad, Col c, float width);
    void gradient_v(const R& r, Col top, Col bottom, float radius = 0);
    void gradient_h(const R& r, Col left, Col right, float radius = 0);
    // Returns the height used. wrap: multi-line within r.w. Ellipsis when it doesn't fit on one line.
    float text(const R& r, const wstr& s, FontId f, Col c, Align a = A_LEFT, bool wrap = false);
    float text_w(const wstr& s, FontId f);
    float text_h(const wstr& s, FontId f, float width);
    void icon(Icon i, float cx, float cy, float size, Col c, float stroke = 1.6f);
    void bitmap_cover(const wstr& path, const R& r, float radius, float focus_y);
    bool has_bitmap(const wstr& path);
    void push_clip(const R& r);
    void pop_clip();
    void translate(float dx, float dy);

    // interaction
    bool hit(int id, const R& r, bool hand = true);   // registers; true when hovered
    bool is_down(int id) const { return pressed == id && mouse_down && hot == id; }
    bool take_rclick(int id) { if (rclicked == id && id) { rclicked = 0; return true; } return false; }
    bool take_click(int id) { if (clicked == id && id) { clicked = 0; return true; } return false; }
    int top_hit(float x, float y) const;
    int tip_at(float x, float y) const;               // index of the tooltip area there, -1 if none
    bool to_view(R& r) const;                         // content to window coordinates, cut to what shows; false: nothing does
};
extern Ui ui;

int uid(const char* s, int sub = 0);
int uid(const wstr& s, int sub = 0);

bool gfx_init();
void gfx_shutdown();
extern ID2D1Factory* g_d2d;
extern IDWriteFactory* g_dw;
extern IWICImagingFactory* g_wic;
void fonts_create(float scale_hint);
void bitmaps_reset();               // render target recreated
bool save_png(IWICBitmap* bmp, const wstr& path);
