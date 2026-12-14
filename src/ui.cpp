// Surreal: Direct2D/DirectWrite drawing toolkit and theme.
#include "tdialog.h"
#include "ui.h"
#include <algorithm>

ID2D1Factory* g_d2d = nullptr;
IDWriteFactory* g_dw = nullptr;
IWICImagingFactory* g_wic = nullptr;
Ui ui;
Theme T;

Col rgb(unsigned h, float a) { return D2D1::ColorF(((h >> 16) & 255) / 255.f, ((h >> 8) & 255) / 255.f, (h & 255) / 255.f, a); }
Col mix(Col a, Col b, float t) { return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t); }
Col alpha(Col c, float a) { c.a = a; return c; }

void set_theme(bool dark) {
    td_set_style(dark, 1.0f);
    T.dark = dark;
    if (dark) {
        T.bg = rgb(0x0D0F13); T.side = rgb(0x111419); T.surf = rgb(0x161A20); T.surf2 = rgb(0x1C2129); T.hover = rgb(0x222833); T.pressed = rgb(0x1A1F27);
        T.border = rgb(0x262C36); T.border2 = rgb(0x343C48); T.text = rgb(0xECEFF4); T.text2 = rgb(0xA3ACB9); T.text3 = rgb(0x7C8594);
        T.acc = rgb(0x8B93FF); T.acc_hover = rgb(0x9EA5FF); T.acc_pressed = rgb(0x7880F0); T.focus = rgb(0xB7BCFF); T.on_acc = rgb(0x0D0F13);
        T.ok = rgb(0x43D08A); T.ok_bg = rgb(0x13261D); T.warn = rgb(0xF0B44C); T.warn_bg = rgb(0x2A2214); T.bad = rgb(0xF26D6D); T.bad_bg = rgb(0x2B1719);
        T.info_bg = rgb(0x1A1D33);
    } else {
        T.bg = rgb(0xF6F7F9); T.side = rgb(0xEEF0F4); T.surf = rgb(0xFFFFFF); T.surf2 = rgb(0xF1F3F6); T.hover = rgb(0xE8EBF0); T.pressed = rgb(0xDFE3EA);
        T.border = rgb(0xDDE1E7); T.border2 = rgb(0xC9CFD8); T.text = rgb(0x14171C); T.text2 = rgb(0x4A5260); T.text3 = rgb(0x5D6470);
        T.acc = rgb(0x4F58E8); T.acc_hover = rgb(0x5D66F0); T.acc_pressed = rgb(0x434BD6); T.focus = rgb(0x4F58E8); T.on_acc = rgb(0xFFFFFF);
        T.ok = rgb(0x16834F); T.ok_bg = rgb(0xE4F5EC); T.warn = rgb(0x9A6100); T.warn_bg = rgb(0xFCF1DC); T.bad = rgb(0xC23838); T.bad_bg = rgb(0xFBE6E6);
        T.info_bg = rgb(0xE9EBFD);
    }
}

int uid(const char* s, int sub) { unsigned h = 2166136261u; for (; *s; ++s) { h ^= (unsigned char)*s; h *= 16777619u; } h ^= (unsigned)sub * 2654435761u; return (int)(h & 0x7FFFFFFF) | 1; }
int uid(const wstr& s, int sub) { return uid(narrow(s).c_str(), sub); }

// ---------------------------------------------------------------- factories and fonts
bool gfx_init() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2d))) return false;
    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)&g_dw))) return false;
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_wic));
    return true;
}
static IDWriteTextFormat* g_fonts[F_COUNT] = {};
static IDWriteInlineObject* g_ellipsis[F_COUNT] = {};
static bool family_exists(const wchar_t* name) {
    IDWriteFontCollection* c = nullptr;
    if (FAILED(g_dw->GetSystemFontCollection(&c, FALSE)) || !c) return false;
    UINT32 i; BOOL e = FALSE;
    c->FindFamilyName(name, &i, &e);
    c->Release();
    return e;
}
static wstr pick(std::initializer_list<const wchar_t*> names) {
    wstr o = env(L"SURREAL_FONT");
    if (!o.empty()) return o;
    for (auto n : names) if (family_exists(n)) return n;
    return L"Segoe UI";
}
// zoom: below about 0.9 the small fonts are raised so no text is under 10 px at 100% Windows scaling.
void fonts_create(float zoom) {
    float floor_dip = zoom > 0.f ? 10.f / zoom : 0.f;
    for (int i = 0; i < F_COUNT; ++i) { if (g_fonts[i]) g_fonts[i]->Release(); g_fonts[i] = nullptr; if (g_ellipsis[i]) g_ellipsis[i]->Release(); g_ellipsis[i] = nullptr; }
    wstr text = pick({ L"Segoe UI Variable Text", L"Segoe UI", L"Inter" });
    wstr disp = pick({ L"Segoe UI Variable Display", L"Segoe UI", L"Inter Display", L"Inter" });
    wstr small = pick({ L"Segoe UI Variable Small", L"Segoe UI", L"Inter" });
    wstr mono = pick({ L"Cascadia Mono", L"Consolas", L"JetBrains Mono", L"DejaVu Sans Mono" });
    if (!env(L"SURREAL_MONO").empty()) mono = env(L"SURREAL_MONO");
    struct D { FontId id; const wstr* fam; float size; DWRITE_FONT_WEIGHT w; };
    D ds[] = {
        { F_TITLE, &disp, 28, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_H2, &disp, 20, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_BIG, &disp, 32, DWRITE_FONT_WEIGHT_SEMI_BOLD },
        { F_H3, &text, 16, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_BODY, &text, 14, DWRITE_FONT_WEIGHT_NORMAL }, { F_BODY_B, &text, 14, DWRITE_FONT_WEIGHT_SEMI_BOLD },
        { F_SMALL, &small, 12, DWRITE_FONT_WEIGHT_NORMAL }, { F_SMALL_B, &small, 12, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_CAPS, &small, 11, DWRITE_FONT_WEIGHT_SEMI_BOLD },
        { F_MONO, &mono, 13, DWRITE_FONT_WEIGHT_NORMAL }, { F_BRAND, &disp, 17, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_LABEL, &text, 13, DWRITE_FONT_WEIGHT_SEMI_BOLD }, { F_LABEL_R, &text, 13, DWRITE_FONT_WEIGHT_NORMAL },
    };
    for (auto& d : ds) {
        if (d.size < floor_dip) d.size = floor_dip;
        g_dw->CreateTextFormat(d.fam->c_str(), nullptr, d.w, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, d.size, L"en-us", &g_fonts[d.id]);
        if (g_fonts[d.id]) { g_fonts[d.id]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP); g_dw->CreateEllipsisTrimmingSign(g_fonts[d.id], &g_ellipsis[d.id]); }
    }
}

// ---------------------------------------------------------------- frame
static ID2D1SolidColorBrush* g_brush = nullptr;
static ID2D1RenderTarget* g_brush_rt = nullptr;
static ID2D1SolidColorBrush* brush(Col c) {
    if (g_brush_rt != ui.rt) { if (g_brush) g_brush->Release(); g_brush = nullptr; g_brush_rt = ui.rt; }
    if (!g_brush) ui.rt->CreateSolidColorBrush(c, &g_brush);
    else g_brush->SetColor(c);
    return g_brush;
}
int Ui::top_hit(float x, float y) const {
    for (size_t i = last_hits.size(); i-- > 0;) if (last_hits[i].layer >= overlay_layer && last_hits[i].r.has(x, y)) return last_hits[i].id;
    return 0;
}
bool Ui::enabled_for(int) const { return true; }
void Ui::begin() {
    hot = top_hit(mx, my);
    cursor_hand = 0;
    for (auto& h : last_hits) if (h.id == hot && h.layer >= overlay_layer) { cursor_hand = h.hand; break; }
    hits.clear();
    tx = ty = 0;
    clips.clear();
    layer = 0;
    rt->SetTransform(D2D1::Matrix3x2F::Identity());
}
void Ui::end() {
    last_hits = hits;
    clicked = 0;
    wheel = 0;
}
bool Ui::hit(int id, const R& r0, bool hand) {
    R r(r0.x + tx, r0.y + ty, r0.w, r0.h);
    if (!clips.empty()) {
        const R& c = clips.back();
        float x1 = std::max(r.x, c.x), y1 = std::max(r.y, c.y), x2 = std::min(r.r(), c.r()), y2 = std::min(r.b(), c.b());
        if (x2 <= x1 || y2 <= y1) return false;
        r = R(x1, y1, x2 - x1, y2 - y1);
    }
    hits.push_back({ r, id, layer, hand });
    return hot == id;
}
void Ui::push_clip(const R& r0) {
    R r(r0.x + tx, r0.y + ty, r0.w, r0.h);
    if (!clips.empty()) {
        const R& c = clips.back();
        float x1 = std::max(r.x, c.x), y1 = std::max(r.y, c.y), x2 = std::max(x1, std::min(r.r(), c.r())), y2 = std::max(y1, std::min(r.b(), c.b()));
        r = R(x1, y1, x2 - x1, y2 - y1);
    }
    clips.push_back(r);
    rt->PushAxisAlignedClip(r0.d2d(), D2D1_ANTIALIAS_MODE_ALIASED);
}
void Ui::pop_clip() { if (!clips.empty()) { clips.pop_back(); rt->PopAxisAlignedClip(); } }
void Ui::translate(float dx, float dy) { tx += dx; ty += dy; rt->SetTransform(D2D1::Matrix3x2F::Translation(tx, ty)); }

// ---------------------------------------------------------------- shapes
void Ui::fill(const R& r, Col c, float rad) {
    if (rad > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r.d2d(), rad, rad), brush(c));
    else rt->FillRectangle(r.d2d(), brush(c));
}
void Ui::stroke(const R& r0, Col c, float rad, float w) {
    R r = r0.inset(w / 2);
    if (rad > 0) rt->DrawRoundedRectangle(D2D1::RoundedRect(r.d2d(), std::max(0.f, rad - w / 2), std::max(0.f, rad - w / 2)), brush(c), w);
    else rt->DrawRectangle(r.d2d(), brush(c), w);
}
void Ui::line(float x1, float y1, float x2, float y2, Col c, float w) { rt->DrawLine(D2D1::Point2F(x1, y1), D2D1::Point2F(x2, y2), brush(c), w); }
void Ui::circle(float cx, float cy, float r, Col c) { rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush(c)); }
void Ui::ring(float cx, float cy, float r, Col c, float w) { rt->DrawEllipse(D2D1::Ellipse(D2D1::Point2F(cx, cy), r, r), brush(c), w); }
static void grad(const R& r, Col a, Col b, float rad, bool vertical) {
    // Translucent overlays are drawn as thin solid bands: gradient brushes with alpha blend differently
    // across Direct2D implementations, while solid brushes with alpha are consistent.
    if ((a.a < 1.f || b.a < 1.f) && rad <= 0) {
        int n = std::max(8, std::min(96, (int)((vertical ? r.h : r.w) / 3)));
        for (int i = 0; i < n; ++i) {
            float t0 = (float)i / n, t1 = (float)(i + 1) / n;
            Col c = mix(a, b, (t0 + t1) / 2);
            float p0 = roundf((vertical ? r.y + r.h * t0 : r.x + r.w * t0)), p1 = roundf((vertical ? r.y + r.h * t1 : r.x + r.w * t1));
            if (p1 <= p0) continue;
            R s = vertical ? R(r.x, p0, r.w, p1 - p0) : R(p0, r.y, p1 - p0, r.h);
            ui.rt->FillRectangle(s.d2d(), brush(c));
        }
        return;
    }
    D2D1_GRADIENT_STOP st[2] = { { 0.f, a }, { 1.f, b } };
    ID2D1GradientStopCollection* sc = nullptr;
    ui.rt->CreateGradientStopCollection(st, 2, &sc);
    if (!sc) return;
    ID2D1LinearGradientBrush* lb = nullptr;
    D2D1_POINT_2F p0 = D2D1::Point2F(r.x, r.y), p1 = vertical ? D2D1::Point2F(r.x, r.b()) : D2D1::Point2F(r.r(), r.y);
    ui.rt->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(p0, p1), sc, &lb);
    if (lb) {
        if (rad > 0) ui.rt->FillRoundedRectangle(D2D1::RoundedRect(r.d2d(), rad, rad), lb); else ui.rt->FillRectangle(r.d2d(), lb);
        lb->Release();
    }
    sc->Release();
}
void Ui::gradient_v(const R& r, Col a, Col b, float rad) { grad(r, a, b, rad, true); }
void Ui::gradient_h(const R& r, Col a, Col b, float rad) { grad(r, a, b, rad, false); }

// ---------------------------------------------------------------- text
static IDWriteTextLayout* layout(const wstr& s, FontId f, float w, float h, bool wrap) {
    IDWriteTextLayout* l = nullptr;
    if (!g_fonts[f]) return nullptr;
    g_dw->CreateTextLayout(s.c_str(), (UINT32)s.size(), g_fonts[f], std::max(1.f, w), std::max(1.f, h), &l);
    if (!l) return nullptr;
    if (wrap) l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
    else { DWRITE_TRIMMING t = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 }; l->SetTrimming(&t, g_ellipsis[f]); }
    return l;
}
float Ui::text(const R& r, const wstr& s, FontId f, Col c, Align a, bool wrap, bool vcenter) {
    if (s.empty()) return 0;
    IDWriteTextLayout* l = layout(s, f, r.w, wrap ? 10000.f : r.h, wrap);
    if (!l) return 0;
    l->SetTextAlignment(a == A_CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER : a == A_RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
    DWRITE_TEXT_METRICS m = {};
    l->GetMetrics(&m);
    float y = r.y;
    if (!wrap && vcenter) { l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER); }
    rt->DrawTextLayout(D2D1::Point2F(r.x, y), l, brush(c), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    l->Release();
    return m.height;
}
float Ui::text_w(const wstr& s, FontId f) {
    if (s.empty()) return 0;
    IDWriteTextLayout* l = layout(s, f, 10000, 100, false);
    if (!l) return 0;
    DWRITE_TEXT_METRICS m = {}; l->GetMetrics(&m); l->Release();
    return m.widthIncludingTrailingWhitespace;
}
float Ui::text_h(const wstr& s, FontId f, float w) {
    if (s.empty()) return 0;
    IDWriteTextLayout* l = layout(s, f, w, 10000, true);
    if (!l) return 0;
    DWRITE_TEXT_METRICS m = {}; l->GetMetrics(&m); l->Release();
    return m.height;
}

// ---------------------------------------------------------------- icons (drawn, so they look the same everywhere)
struct Path {
    ID2D1PathGeometry* g = nullptr; ID2D1GeometrySink* s = nullptr; bool open = false;
    Path() { g_d2d->CreatePathGeometry(&g); if (g) g->Open(&s); }
    void move(float x, float y, bool filled = false) { if (open) s->EndFigure(D2D1_FIGURE_END_OPEN); s->BeginFigure(D2D1::Point2F(x, y), filled ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW); open = true; cx_ = x; cy_ = y; }
    void to(float x, float y) { s_line(x, y); }
    float cx_ = 0, cy_ = 0;   // current point
    void arc(float x, float y, float r, bool cw = true, bool large = false) {
        // Circular arc from the current point, drawn as short lines (exact everywhere, including Wine).
        float x0 = cx_, y0 = cy_, dx = x - x0, dy = y - y0, d = sqrtf(dx * dx + dy * dy);
        if (d < 1e-4f) return;
        r = std::max(r, d / 2);
        float h = sqrtf(std::max(0.f, r * r - d * d / 4)), mx = (x0 + x) / 2, my = (y0 + y) / 2;
        float nx = -dy / d, ny = dx / d;
        float s = (cw != large) ? 1.f : -1.f;     // which side the center lies on
        float ccx = mx + nx * h * s, ccy = my + ny * h * s;
        float a0 = atan2f(y0 - ccy, x0 - ccx), a1 = atan2f(y - ccy, x - ccx);
        float da = a1 - a0;
        const float PI2 = 6.2831853f;
        if (!std::isfinite(da)) return;
        if (cw) { if (da <= 0) da += PI2; } else { if (da >= 0) da -= PI2; }
        int n = std::min(200, std::max(6, (int)(fabsf(da) * r / 1.5f)));
        for (int i = 1; i <= n; ++i) { float a = a0 + da * i / n; s_line(ccx + r * cosf(a), ccy + r * sinf(a)); }
    }
    void s_line(float x, float y) { s->AddLine(D2D1::Point2F(x, y)); cx_ = x; cy_ = y; }
    void close() { s->EndFigure(D2D1_FIGURE_END_CLOSED); open = false; }
    void draw(Col c, float w, bool fillit = false) {
        if (!g) return;
        if (open) s->EndFigure(D2D1_FIGURE_END_OPEN);
        s->Close(); s->Release(); s = nullptr;
        ID2D1StrokeStyle* st = nullptr;
        D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND);
        g_d2d->CreateStrokeStyle(p, nullptr, 0, &st);
        if (fillit) ui.rt->FillGeometry(g, brush(c));
        else ui.rt->DrawGeometry(g, brush(c), w, st);
        if (st) st->Release();
        g->Release(); g = nullptr;
    }
};
void Ui::icon(Icon i, float cx, float cy, float sz, Col c, float w) {
    float u = sz / 16.f;   // drawn on a 16-unit grid centered on (cx, cy)
    auto X = [&](float v) { return cx + (v - 8) * u; };
    auto Y = [&](float v) { return cy + (v - 8) * u; };
    w *= std::max(0.75f, u);
    Path p;
    switch (i) {
    case I_CHECK: p.move(X(3), Y(8.5f)); p.to(X(6.5f), Y(12)); p.to(X(13), Y(4.5f)); break;
    case I_X: p.move(X(4), Y(4)); p.to(X(12), Y(12)); p.move(X(12), Y(4)); p.to(X(4), Y(12)); break;
    case I_DASH: p.move(X(4), Y(8)); p.to(X(12), Y(8)); break;
    case I_PLUS: p.move(X(8), Y(3)); p.to(X(8), Y(13)); p.move(X(3), Y(8)); p.to(X(13), Y(8)); break;
    case I_QUESTION:
        p.move(X(5.5f), Y(6)); p.arc(X(10.5f), Y(6), 2.5f * u); p.arc(X(8), Y(9.2f), 2.6f * u); p.to(X(8), Y(10.2f));
        p.draw(c, w); circle(X(8), Y(13), 1.1f * u, c); return;
    case I_WARN:
        p.move(X(8), Y(2)); p.to(X(15), Y(14)); p.to(X(1), Y(14)); p.close(); p.move(X(8), Y(6.5f)); p.to(X(8), Y(9.5f));
        p.draw(c, w); circle(X(8), Y(11.8f), 0.95f * u, c); return;
    case I_INFO: ring(cx, cy, 6.5f * u, c, w); line(X(8), Y(7.5f), X(8), Y(11.5f), c, w); circle(X(8), Y(5), 0.95f * u, c); return;
    case I_GEAR: {
        ring(cx, cy, 2.4f * u, c, w);
        for (int k = 0; k < 8; ++k) {
            float a = k * 3.14159265f / 4, ca = cosf(a), sa = sinf(a);
            line(cx + ca * 4.6f * u, cy + sa * 4.6f * u, cx + ca * 6.6f * u, cy + sa * 6.6f * u, c, w * 1.5f);
        }
        ring(cx, cy, 4.8f * u, c, w); return;
    }
    case I_PLAY: p.move(X(5), Y(3.5f), true); p.to(X(13), Y(8)); p.to(X(5), Y(12.5f)); p.close(); p.draw(c, w, true); return;
    case I_FOLDER: p.move(X(2), Y(4)); p.to(X(6.5f), Y(4)); p.to(X(8), Y(5.5f)); p.to(X(14), Y(5.5f)); p.to(X(14), Y(12.5f)); p.to(X(2), Y(12.5f)); p.close(); break;
    case I_SEARCH: ring(X(7), Y(7), 4.2f * u, c, w); line(X(10.2f), Y(10.2f), X(13.5f), Y(13.5f), c, w); return;
    case I_CHEVRON_R: p.move(X(6), Y(3.5f)); p.to(X(10.5f), Y(8)); p.to(X(6), Y(12.5f)); break;
    case I_CHEVRON_D: p.move(X(3.5f), Y(6)); p.to(X(8), Y(10.5f)); p.to(X(12.5f), Y(6)); break;
    case I_ARROW_R: p.move(X(3), Y(8)); p.to(X(13), Y(8)); p.move(X(9), Y(4)); p.to(X(13), Y(8)); p.to(X(9), Y(12)); break;
    case I_BOLT: p.move(X(9.5f), Y(1.5f)); p.to(X(3.5f), Y(9)); p.to(X(8), Y(9)); p.to(X(6.5f), Y(14.5f)); p.to(X(12.5f), Y(7)); p.to(X(8), Y(7)); p.close(); break;
    case I_EYE:
        p.move(X(1.5f), Y(8)); p.arc(X(14.5f), Y(8), 9.5f * u); p.arc(X(1.5f), Y(8), 9.5f * u); p.draw(c, w);
        ring(cx, cy, 2.2f * u, c, w); return;
    case I_SPARK: p.move(X(8), Y(1.5f)); p.to(X(9.6f), Y(6.4f)); p.to(X(14.5f), Y(8)); p.to(X(9.6f), Y(9.6f)); p.to(X(8), Y(14.5f)); p.to(X(6.4f), Y(9.6f)); p.to(X(1.5f), Y(8)); p.to(X(6.4f), Y(6.4f)); p.close(); break;
    case I_SUN: {
        ring(cx, cy, 3 * u, c, w);
        for (int k = 0; k < 8; ++k) { float a = k * 3.14159265f / 4, ca = cosf(a), sa = sinf(a); line(cx + ca * 5.2f * u, cy + sa * 5.2f * u, cx + ca * 6.8f * u, cy + sa * 6.8f * u, c, w); }
        return;
    }
    case I_TARGET: ring(cx, cy, 6.3f * u, c, w); ring(cx, cy, 3.2f * u, c, w); circle(cx, cy, 1 * u, c); return;
    case I_SHIELD: p.move(X(8), Y(1.5f)); p.to(X(13.5f), Y(3.5f)); p.to(X(13.5f), Y(8)); p.to(X(8), Y(14.5f)); p.to(X(2.5f), Y(8)); p.to(X(2.5f), Y(3.5f)); p.close(); break;
    case I_REFRESH: p.move(X(13), Y(8)); p.arc(X(8), Y(3), 5 * u, false, true); p.move(X(8), Y(3)); p.to(X(10.5f), Y(1.2f)); p.move(X(8), Y(3)); p.to(X(10.5f), Y(4.8f)); break;
    case I_RESTORE: p.move(X(3), Y(8)); p.arc(X(8), Y(13), 5 * u, false, true); p.move(X(3), Y(8)); p.to(X(1.3f), Y(5.5f)); p.move(X(3), Y(8)); p.to(X(5.5f), Y(6.5f)); break;
    case I_COPY: stroke(R(X(5), Y(5), 9 * u, 9 * u), c, 2 * u, w); p.move(X(3), Y(10.5f)); p.to(X(2), Y(10.5f)); p.to(X(2), Y(2)); p.to(X(10.5f), Y(2)); p.to(X(10.5f), Y(3)); break;
    case I_TOOL: p.move(X(3), Y(13)); p.to(X(8.5f), Y(7.5f)); p.draw(c, w * 1.6f); ring(X(10.5f), Y(5.5f), 3 * u, c, w); return;
    case I_LOCK: stroke(R(X(3), Y(7), 10 * u, 7.5f * u), c, 2 * u, w); p.move(X(5.2f), Y(7)); p.to(X(5.2f), Y(5)); p.arc(X(10.8f), Y(5), 2.8f * u); p.to(X(10.8f), Y(7)); break;
    case I_CODE: p.move(X(5.5f), Y(4)); p.to(X(1.5f), Y(8)); p.to(X(5.5f), Y(12)); p.move(X(10.5f), Y(4)); p.to(X(14.5f), Y(8)); p.to(X(10.5f), Y(12)); break;
    case I_FLASK: p.move(X(6), Y(1.5f)); p.to(X(6), Y(6)); p.to(X(2), Y(13)); p.to(X(14), Y(13)); p.to(X(10), Y(6)); p.to(X(10), Y(1.5f)); p.move(X(4.6f), Y(1.5f)); p.to(X(11.4f), Y(1.5f)); break;
    case I_DOT: circle(cx, cy, 3.2f * u, c); return;
    }
    p.draw(c, w);
}

// ---------------------------------------------------------------- bitmaps
static std::map<wstr, ID2D1Bitmap*> g_bmps;
static ID2D1RenderTarget* g_bmps_rt = nullptr;
void bitmaps_reset() { for (auto& b : g_bmps) if (b.second) b.second->Release(); g_bmps.clear(); g_bmps_rt = nullptr; }
static ID2D1Bitmap* get_bitmap(const wstr& path) {
    if (g_bmps_rt != ui.rt) { bitmaps_reset(); g_bmps_rt = ui.rt; }
    auto it = g_bmps.find(path);
    if (it != g_bmps.end()) return it->second;
    ID2D1Bitmap* bmp = nullptr;
    IWICBitmapDecoder* dec = nullptr; IWICBitmapFrameDecode* fr = nullptr; IWICFormatConverter* cv = nullptr; IWICBitmapScaler* sc = nullptr;
    if (g_wic && SUCCEEDED(g_wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) && SUCCEEDED(dec->GetFrame(0, &fr))) {
        UINT w = 0, h = 0; fr->GetSize(&w, &h);
        IWICBitmapSource* src = fr;
        if (w > 2400 && SUCCEEDED(g_wic->CreateBitmapScaler(&sc))) { sc->Initialize(fr, 2400, (UINT)(h * 2400.0 / w), WICBitmapInterpolationModeFant); src = sc; }
        if (SUCCEEDED(g_wic->CreateFormatConverter(&cv)) && SUCCEEDED(cv->Initialize(src, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeMedianCut)))
            ui.rt->CreateBitmapFromWicBitmap(cv, nullptr, &bmp);
    }
    if (sc) sc->Release(); if (cv) cv->Release(); if (fr) fr->Release(); if (dec) dec->Release();
    g_bmps[path] = bmp;
    return bmp;
}
bool Ui::has_bitmap(const wstr& path) { return !path.empty() && get_bitmap(path) != nullptr; }
void Ui::bitmap_cover(const wstr& path, const R& r, float opacity, float rad, float focus_y) {
    ID2D1Bitmap* b = get_bitmap(path);
    if (!b) return;
    D2D1_SIZE_F s = b->GetSize();
    float k = std::max(r.w / s.width, r.h / s.height);
    float dw = s.width * k, dh = s.height * k;
    float ox = r.x + (r.w - dw) / 2, oy = r.y + (r.h - dh) * focus_y;
    ID2D1BitmapBrush* bb = nullptr;
    rt->CreateBitmapBrush(b, D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR), D2D1::BrushProperties(opacity), &bb);
    if (!bb) return;
    bb->SetTransform(D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(ox, oy));
    if (rad > 0) rt->FillRoundedRectangle(D2D1::RoundedRect(r.d2d(), rad, rad), bb); else rt->FillRectangle(r.d2d(), bb);
    bb->Release();
}
bool save_png(IWICBitmap* bmp, const wstr& path) {
    IWICStream* st = nullptr; IWICBitmapEncoder* enc = nullptr; IWICBitmapFrameEncode* fr = nullptr;
    bool ok = false;
    if (SUCCEEDED(g_wic->CreateStream(&st)) && SUCCEEDED(st->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
        SUCCEEDED(g_wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &enc)) && SUCCEEDED(enc->Initialize(st, WICBitmapEncoderNoCache)) &&
        SUCCEEDED(enc->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr))) {
        UINT w, h; bmp->GetSize(&w, &h);
        fr->SetSize(w, h);
        WICPixelFormatGUID f = GUID_WICPixelFormat32bppPBGRA;
        fr->SetPixelFormat(&f);
        ok = SUCCEEDED(fr->WriteSource(bmp, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(enc->Commit());
    }
    if (fr) fr->Release(); if (enc) enc->Release(); if (st) st->Release();
    return ok;
}
void gfx_shutdown() {
    bitmaps_reset();
    for (int i = 0; i < F_COUNT; ++i) { if (g_fonts[i]) g_fonts[i]->Release(); if (g_ellipsis[i]) g_ellipsis[i]->Release(); }
    if (g_brush) g_brush->Release();
    if (g_wic) g_wic->Release(); if (g_dw) g_dw->Release(); if (g_d2d) g_d2d->Release();
}
