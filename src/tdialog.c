/* Themed message and question dialogs (see tdialog.h). */
#include <windows.h>
#include <commctrl.h>
#include "tdialog.h"

#include <string.h>
#include <wchar.h>

#define TD_MAX 12

typedef struct TdPalette {
    COLORREF page, surface, hover, text, muted, border, accent, accent_fill, on_accent, bad;
} TdPalette;

static const TdPalette kDark = {RGB(28, 28, 28), RGB(43, 43, 43), RGB(56, 56, 56), RGB(240, 240, 240),
                                RGB(184, 184, 184), RGB(88, 88, 88), RGB(96, 165, 250), RGB(0, 95, 184),
                                RGB(255, 255, 255), RGB(255, 122, 122)};
static const TdPalette kLight = {RGB(240, 240, 240), RGB(255, 255, 255), RGB(234, 234, 234), RGB(26, 26, 26),
                                 RGB(88, 88, 88), RGB(196, 196, 196), RGB(0, 95, 184), RGB(0, 95, 184),
                                 RGB(255, 255, 255), RGB(196, 43, 28)};

static int g_dark = 1;
static float g_text_scale = 14.0f / 12.0f;

void td_set_style(int dark, float text_scale)
{
    g_dark = dark ? 1 : 0;
    /* 100% = 14 px body (9 pt x 14/12), like the app's own text. */
    g_text_scale = (text_scale < 0.5f ? 1.0f : text_scale) * (14.0f / 12.0f);
}


typedef struct TdItem {
    RECT rc;
    int id, style, choice;
    const wchar_t *label, *detail;
    RECT r_title, r_detail;
} TdItem;

typedef struct TdDlg {
    HWND hwnd, owner;
    const wchar_t *title, *heading, *text, *check_text;
    int checked, has_check;
    TdItem it[TD_MAX];
    int n;
    int focus, hot, down; /* item index, n = check box, -1 = none */
    int result, done, cancel_id;
    UINT dpi;
    float g;
    HFONT f_text, f_head, f_bold;
    RECT r_head, r_text, r_check;
    int w, h, footer;
    TdPalette p;
} TdDlg;

typedef UINT(WINAPI *DpiForWindowFn)(HWND);
typedef BOOL(WINAPI *AdjustForDpiFn)(LPRECT, DWORD, BOOL, DWORD, UINT);

static UINT dpi_of(HWND h)
{
    static DpiForWindowFn fn = (DpiForWindowFn)-1;
    if (fn == (DpiForWindowFn)-1) fn = (DpiForWindowFn)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetDpiForWindow");
    if (h && fn) return fn(h);
    HDC dc = GetDC(NULL);
    UINT d = (UINT)GetDeviceCaps(dc, LOGPIXELSX);
    ReleaseDC(NULL, dc);
    return d ? d : 96;
}

static void adjust(RECT *r, DWORD style, DWORD ex, UINT dpi)
{
    static AdjustForDpiFn fn = (AdjustForDpiFn)-1;
    if (fn == (AdjustForDpiFn)-1) fn = (AdjustForDpiFn)(void *)GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi");
    if (fn) fn(r, style, FALSE, ex, dpi);
    else AdjustWindowRectEx(r, style, FALSE, ex);
}

static int px(const TdDlg *d, float dip) { return (int)(dip * d->g + 0.5f); }

static HFONT make_font(const TdDlg *d, float pt, int weight)
{
    int h = -(int)(pt * (float)d->dpi * g_text_scale / 72.0f + 0.5f);
    return CreateFontW(h, 0, 0, 0, weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

static void free_fonts(TdDlg *d)
{
    if (d->f_text) DeleteObject(d->f_text);
    if (d->f_head) DeleteObject(d->f_head);
    if (d->f_bold) DeleteObject(d->f_bold);
    d->f_text = d->f_head = d->f_bold = NULL;
}

static int text_h(HDC dc, HFONT f, const wchar_t *s, int width)
{
    RECT r = {0, 0, width, 0};
    HGDIOBJ old = SelectObject(dc, f);
    DrawTextW(dc, s, -1, &r, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS);
    SelectObject(dc, old);
    return r.bottom;
}

static int text_w(HDC dc, HFONT f, const wchar_t *s)
{
    RECT r = {0, 0, 0, 0};
    HGDIOBJ old = SelectObject(dc, f);
    DrawTextW(dc, s, -1, &r, DT_CALCRECT | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(dc, old);
    return r.right;
}

/* Lays everything out at d->dpi for a client width in DIPs. Returns the client height. */
static int layout_at(TdDlg *d, HDC dc, float width_dip)
{
    int i, y, x0 = px(d, 24), cw;
    d->w = px(d, width_dip);
    cw = d->w - 2 * x0;
    y = px(d, 24);
    SetRectEmpty(&d->r_head);
    SetRectEmpty(&d->r_text);
    if (d->heading && *d->heading) {
        int h = text_h(dc, d->f_head, d->heading, cw);
        SetRect(&d->r_head, x0, y, x0 + cw, y + h);
        y += h + px(d, 8);
    }
    if (d->text && *d->text) {
        int h = text_h(dc, d->f_text, d->text, cw);
        SetRect(&d->r_text, x0, y, x0 + cw, y + h);
        y += h + px(d, 8);
    }
    y += px(d, 12);
    for (i = 0; i < d->n; i++) {
        TdItem *t = &d->it[i];
        int th, dh, inner = cw - px(d, 48);
        if (!t->choice) continue;
        th = text_h(dc, d->f_bold, t->label, inner);
        dh = text_h(dc, d->f_text, t->detail, inner);
        SetRect(&t->rc, x0, y, x0 + cw, y + px(d, 12) + th + px(d, 2) + dh + px(d, 12));
        SetRect(&t->r_title, x0 + px(d, 16), y + px(d, 12), x0 + px(d, 16) + inner, y + px(d, 12) + th);
        SetRect(&t->r_detail, x0 + px(d, 16), t->r_title.bottom + px(d, 2), x0 + px(d, 16) + inner, t->r_title.bottom + px(d, 2) + dh);
        y = t->rc.bottom + px(d, 8);
    }
    SetRectEmpty(&d->r_check);
    if (d->has_check) {
        int h = text_h(dc, d->f_text, d->check_text, cw - px(d, 28));
        if (h < px(d, 20)) h = px(d, 20);
        SetRect(&d->r_check, x0, y, x0 + cw, y + h);
        y += h + px(d, 12);
    }
    d->footer = y + px(d, 4);
    {
        int bx = d->w - x0, by = d->footer + px(d, 16), bh = px(d, 32);
        for (i = d->n - 1; i >= 0; i--) {
            TdItem *t = &d->it[i];
            int bw;
            if (t->choice) continue;
            bw = text_w(dc, d->f_text, t->label) + px(d, 32);
            if (bw < px(d, 96)) bw = px(d, 96);
            SetRect(&t->rc, bx - bw, by, bx, by + bh);
            bx -= bw + px(d, 8);
        }
    }
    return d->footer + px(d, 64);
}

static void layout(TdDlg *d)
{
    HDC dc = GetDC(NULL);
    MONITORINFO mi;
    HMONITOR mon;
    POINT pt;
    float width = 440.0f;
    int h, room;
    free_fonts(d);
    d->g = (float)d->dpi / 96.0f * g_text_scale;
    d->f_text = make_font(d, 9.0f, FW_NORMAL);
    d->f_head = make_font(d, 12.0f, FW_SEMIBOLD);
    d->f_bold = make_font(d, 9.0f, FW_SEMIBOLD);
    if (d->hwnd) mon = MonitorFromWindow(d->hwnd, MONITOR_DEFAULTTONEAREST);
    else if (d->owner) mon = MonitorFromWindow(d->owner, MONITOR_DEFAULTTONEAREST);
    else { GetCursorPos(&pt); mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST); }
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    room = (mi.rcWork.bottom - mi.rcWork.top) * 85 / 100;
    /* Long text gets a wider dialog so it stays on the screen. */
    for (;;) {
        h = layout_at(d, dc, width);
        if (h <= room || width >= 900.0f || d->w * 100 / 85 >= mi.rcWork.right - mi.rcWork.left) break;
        width += 160.0f;
    }
    d->h = h;
    ReleaseDC(NULL, dc);
}

static void fill_round(HDC dc, const RECT *r, int radius, COLORREF fill, COLORREF line, int line_w)
{
    HBRUSH b = CreateSolidBrush(fill);
    HPEN p = CreatePen(PS_SOLID, line_w, line);
    HGDIOBJ ob = SelectObject(dc, b), op = SelectObject(dc, p);
    RoundRect(dc, r->left, r->top, r->right, r->bottom, radius, radius);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

static void draw_text(HDC dc, HFONT f, COLORREF c, const wchar_t *s, RECT r, UINT flags)
{
    HGDIOBJ old = SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, flags | DT_NOPREFIX);
    SelectObject(dc, old);
}

static void paint(TdDlg *d, HDC out)
{
    RECT cr = {0, 0, d->w, d->h}, fr;
    HDC dc = CreateCompatibleDC(out);
    HBITMAP bm = CreateCompatibleBitmap(out, d->w, d->h);
    HGDIOBJ obm = SelectObject(dc, bm);
    HBRUSH bg = CreateSolidBrush(d->p.surface), foot = CreateSolidBrush(d->p.page);
    const TdPalette *p = &d->p;
    int i;
    FillRect(dc, &cr, bg);
    SetRect(&fr, 0, d->footer, d->w, d->h);
    FillRect(dc, &fr, foot);
    DeleteObject(bg);
    DeleteObject(foot);
    SetBkMode(dc, TRANSPARENT);
    if (!IsRectEmpty(&d->r_head)) draw_text(dc, d->f_head, p->text, d->heading, d->r_head, DT_WORDBREAK);
    if (!IsRectEmpty(&d->r_text)) draw_text(dc, d->f_text, p->text, d->text, d->r_text, DT_WORDBREAK | DT_EXPANDTABS);
    for (i = 0; i < d->n; i++) {
        TdItem *t = &d->it[i];
        int hot = d->hot == i, down = d->down == i && hot, focus = d->focus == i;
        COLORREF fill, line, ink;
        if (t->choice) {
            fill = down ? p->page : hot ? p->hover : p->surface;
            line = t->style == TD_DANGER ? p->bad : hot ? p->text : p->border;
            fill_round(dc, &t->rc, px(d, 8), fill, line, px(d, 1) < 1 ? 1 : px(d, 1));
            draw_text(dc, d->f_bold, t->style == TD_DANGER ? p->bad : p->text, t->label, t->r_title, DT_WORDBREAK);
            draw_text(dc, d->f_text, p->muted, t->detail, t->r_detail, DT_WORDBREAK);
        } else {
            int primary = t->style == TD_PRIMARY;
            fill = primary ? p->accent_fill : hot ? p->hover : p->surface;
            if (primary && hot) fill = down ? RGB(0, 80, 156) : RGB(26, 112, 196);
            line = t->style == TD_DANGER ? p->bad : primary ? p->accent_fill : p->border;
            ink = primary ? p->on_accent : t->style == TD_DANGER ? p->bad : p->text;
            fill_round(dc, &t->rc, px(d, 6), fill, line, px(d, 1) < 1 ? 1 : px(d, 1));
            draw_text(dc, d->f_text, ink, t->label, t->rc, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
        }
        if (focus) {
            RECT f = t->rc;
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            HPEN pen = CreatePen(PS_SOLID, px(d, 2) < 2 ? 2 : px(d, 2), p->accent);
            HGDIOBJ op = SelectObject(dc, pen);
            InflateRect(&f, px(d, 3), px(d, 3));
            RoundRect(dc, f.left, f.top, f.right, f.bottom, px(d, 10), px(d, 10));
            SelectObject(dc, op);
            SelectObject(dc, ob);
            DeleteObject(pen);
        }
    }
    if (d->has_check) {
        int bs = px(d, 18), top = d->r_check.top + px(d, 1);
        RECT box = {d->r_check.left, top, d->r_check.left + bs, top + bs};
        RECT tr = d->r_check;
        tr.left += bs + px(d, 10);
        fill_round(dc, &box, px(d, 4), d->checked ? p->accent_fill : p->surface,
                   d->checked ? p->accent_fill : (d->hot == d->n ? p->text : p->muted), px(d, 1) < 1 ? 1 : px(d, 1));
        if (d->checked) {
            HPEN pen = CreatePen(PS_SOLID, px(d, 2) < 2 ? 2 : px(d, 2), p->on_accent);
            HGDIOBJ op = SelectObject(dc, pen);
            MoveToEx(dc, box.left + bs * 4 / 18, box.top + bs * 9 / 18, NULL);
            LineTo(dc, box.left + bs * 8 / 18, box.top + bs * 13 / 18);
            LineTo(dc, box.left + bs * 14 / 18, box.top + bs * 5 / 18);
            SelectObject(dc, op);
            DeleteObject(pen);
        }
        draw_text(dc, d->f_text, p->text, d->check_text, tr, DT_WORDBREAK);
        if (d->focus == d->n) {
            RECT f = box;
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            HPEN pen = CreatePen(PS_SOLID, px(d, 2) < 2 ? 2 : px(d, 2), p->accent);
            HGDIOBJ op = SelectObject(dc, pen);
            InflateRect(&f, px(d, 3), px(d, 3));
            RoundRect(dc, f.left, f.top, f.right, f.bottom, px(d, 8), px(d, 8));
            SelectObject(dc, op);
            SelectObject(dc, ob);
            DeleteObject(pen);
        }
    }
    BitBlt(out, 0, 0, d->w, d->h, dc, 0, 0, SRCCOPY);
    SelectObject(dc, obm);
    DeleteObject(bm);
    DeleteDC(dc);
}

static int hit(const TdDlg *d, POINT pt)
{
    int i;
    for (i = 0; i < d->n; i++)
        if (PtInRect(&d->it[i].rc, pt)) return i;
    if (d->has_check && PtInRect(&d->r_check, pt)) return d->n;
    return -1;
}

static void finish(TdDlg *d, int id)
{
    d->result = id;
    d->done = 1;
}

static void activate(TdDlg *d, int i)
{
    if (i == d->n && d->has_check) {
        d->checked = !d->checked;
        InvalidateRect(d->hwnd, NULL, FALSE);
    } else if (i >= 0 && i < d->n) {
        finish(d, d->it[i].id);
    }
}

static void copy_text(TdDlg *d)
{
    size_t cap = 64, len;
    int i;
    wchar_t *buf;
    HGLOBAL mem;
    if (d->title) cap += wcslen(d->title);
    if (d->heading) cap += wcslen(d->heading);
    if (d->text) cap += wcslen(d->text);
    for (i = 0; i < d->n; i++) cap += wcslen(d->it[i].label) + (d->it[i].detail ? wcslen(d->it[i].detail) : 0) + 8;
    mem = GlobalAlloc(GMEM_MOVEABLE, cap * sizeof(wchar_t));
    if (!mem) return;
    buf = (wchar_t *)GlobalLock(mem);
    buf[0] = 0;
    if (d->title) { wcscat(buf, d->title); wcscat(buf, L"\r\n\r\n"); }
    if (d->heading && *d->heading) { wcscat(buf, d->heading); wcscat(buf, L"\r\n\r\n"); }
    if (d->text && *d->text) { wcscat(buf, d->text); wcscat(buf, L"\r\n\r\n"); }
    for (i = 0; i < d->n; i++) {
        wcscat(buf, L"[");
        wcscat(buf, d->it[i].label);
        wcscat(buf, L"] ");
    }
    len = wcslen(buf);
    while (len && buf[len - 1] == L' ') buf[--len] = 0;
    GlobalUnlock(mem);
    if (OpenClipboard(d->hwnd)) {
        EmptyClipboard();
        if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
        CloseClipboard();
    } else {
        GlobalFree(mem);
    }
}

static void move_focus(TdDlg *d, int step)
{
    int count = d->n + (d->has_check ? 1 : 0);
    if (count <= 0) return;
    d->focus = ((d->focus < 0 ? 0 : d->focus) + step + count) % count;
    InvalidateRect(d->hwnd, NULL, FALSE);
}

static void set_dark_frame(HWND h, int dark)
{
    typedef HRESULT(WINAPI * DwmSetFn)(HWND, DWORD, LPCVOID, DWORD);
    static DwmSetFn fn = (DwmSetFn)-1;
    BOOL v = dark ? TRUE : FALSE;
    if (fn == (DwmSetFn)-1) {
        HMODULE m = LoadLibraryW(L"dwmapi.dll");
        fn = m ? (DwmSetFn)(void *)GetProcAddress(m, "DwmSetWindowAttribute") : NULL;
    }
    if (fn && FAILED(fn(h, 20, &v, sizeof(v)))) fn(h, 19, &v, sizeof(v)); /* DWMWA_USE_IMMERSIVE_DARK_MODE */
}

#define TD_STYLE (WS_POPUP | WS_CAPTION | WS_SYSMENU)
#define TD_EXSTYLE (WS_EX_DLGMODALFRAME | WS_EX_TOPMOST)

static LRESULT CALLBACK td_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    TdDlg *d = (TdDlg *)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_NCCREATE) {
        d = (TdDlg *)((CREATESTRUCTW *)l)->lpCreateParams;
        d->hwnd = h;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d);
    }
    if (!d) return DefWindowProcW(h, m, w, l);
    switch (m) {
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        paint(d, dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE: {
        POINT pt = {(short)LOWORD(l), (short)HIWORD(l)};
        int ht = hit(d, pt);
        TRACKMOUSEEVENT tme = {sizeof(tme), TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        if (ht != d->hot) { d->hot = ht; InvalidateRect(h, NULL, FALSE); }
        SetCursor(LoadCursorW(NULL, MAKEINTRESOURCEW(ht >= 0 ? 32649 : 32512)));
        return 0;
    }
    case WM_MOUSELEAVE:
        d->hot = -1;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_SETCURSOR:
        if (LOWORD(l) == HTCLIENT) return TRUE;
        break;
    case WM_LBUTTONDOWN: {
        POINT pt = {(short)LOWORD(l), (short)HIWORD(l)};
        d->down = hit(d, pt);
        if (d->down >= 0) { d->focus = d->down; SetCapture(h); }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_LBUTTONUP: {
        POINT pt = {(short)LOWORD(l), (short)HIWORD(l)};
        int was = d->down;
        d->down = -1;
        if (GetCapture() == h) ReleaseCapture();
        InvalidateRect(h, NULL, FALSE);
        if (was >= 0 && hit(d, pt) == was) activate(d, was);
        return 0;
    }
    case WM_KEYDOWN:
        if (w == VK_TAB) move_focus(d, GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
        else if (w == VK_LEFT || w == VK_UP) move_focus(d, -1);
        else if (w == VK_RIGHT || w == VK_DOWN) move_focus(d, 1);
        else if (w == VK_RETURN || w == VK_SPACE) activate(d, d->focus);
        else if (w == VK_ESCAPE) finish(d, d->cancel_id);
        else if (w == 'C' && GetKeyState(VK_CONTROL) < 0) copy_text(d);
        return 0;
    case WM_COPY:
        copy_text(d);
        return 0;
    case WM_COMMAND: {
        int id = LOWORD(w), i;
        for (i = 0; i < d->n; i++)
            if (d->it[i].id == id) { finish(d, id); return 0; }
        if (id == d->cancel_id || id == IDCANCEL) finish(d, d->cancel_id);
        return 0;
    }
    case WM_CLOSE:
        finish(d, d->cancel_id);
        return 0;
    case WM_DPICHANGED: {
        RECT *s = (RECT *)l, r;
        d->dpi = HIWORD(w);
        layout(d);
        SetRect(&r, 0, 0, d->w, d->h);
        adjust(&r, TD_STYLE, TD_EXSTYLE, d->dpi);
        SetWindowPos(h, NULL, s->left, s->top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    }
    return DefWindowProcW(h, m, w, l);
}

int td_show(HWND owner, const wchar_t *title, const wchar_t *heading, const wchar_t *text, const TdButton *buttons,
            int n, int default_id, int cancel_id, const wchar_t *check_text, int *check)
{
    static ATOM cls = 0;
    TdDlg d;
    RECT r, ref;
    MSG msg;
    int i, x, y, quit = 0;
    WPARAM quit_code = 0;
    HWND root = owner ? GetAncestor(owner, GA_ROOT) : NULL;
    memset(&d, 0, sizeof(d));
    if (!cls) {
        WNDCLASSEXW wc;
        memset(&wc, 0, sizeof(wc));
        wc.cbSize = sizeof(wc);
        wc.lpfnWndProc = td_proc;
        wc.hInstance = GetModuleHandleW(NULL);
        wc.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
        wc.lpszClassName = L"TDialog";
        cls = RegisterClassExW(&wc);
    }
    if (n > TD_MAX) n = TD_MAX;
    d.owner = root;
    d.title = title;
    d.heading = heading;
    d.text = text;
    d.check_text = check_text;
    d.has_check = check_text != NULL;
    d.checked = check ? *check : 0;
    d.cancel_id = cancel_id;
    d.p = g_dark ? kDark : kLight;
    d.hot = d.down = -1;
    d.focus = 0;
    /* Choice rows first, then the footer buttons, so Tab follows the reading order. */
    for (i = 0; i < n; i++)
        if (buttons[i].detail) {
            d.it[d.n].id = buttons[i].id; d.it[d.n].label = buttons[i].label; d.it[d.n].detail = buttons[i].detail;
            d.it[d.n].style = buttons[i].style; d.it[d.n].choice = 1; d.n++;
        }
    for (i = 0; i < n; i++)
        if (!buttons[i].detail) {
            d.it[d.n].id = buttons[i].id; d.it[d.n].label = buttons[i].label; d.it[d.n].detail = NULL;
            d.it[d.n].style = buttons[i].style; d.it[d.n].choice = 0; d.n++;
        }
    for (i = 0; i < d.n; i++)
        if (d.it[i].id == default_id) d.focus = i;
    d.dpi = dpi_of(root);
    layout(&d);
    SetRect(&r, 0, 0, d.w, d.h);
    adjust(&r, TD_STYLE, TD_EXSTYLE, d.dpi);
    if (root && IsWindowVisible(root) && !IsIconic(root)) {
        GetWindowRect(root, &ref);
    } else {
        MONITORINFO mi;
        POINT pt;
        GetCursorPos(&pt);
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST), &mi);
        ref = mi.rcWork;
    }
    x = (ref.left + ref.right - (r.right - r.left)) / 2;
    y = (ref.top + ref.bottom - (r.bottom - r.top)) / 2;
    {
        MONITORINFO mi;
        mi.cbSize = sizeof(mi);
        GetMonitorInfoW(MonitorFromRect(&ref, MONITOR_DEFAULTTONEAREST), &mi);
        if (x + (r.right - r.left) > mi.rcWork.right) x = mi.rcWork.right - (r.right - r.left);
        if (y + (r.bottom - r.top) > mi.rcWork.bottom) y = mi.rcWork.bottom - (r.bottom - r.top);
        if (x < mi.rcWork.left) x = mi.rcWork.left;
        if (y < mi.rcWork.top) y = mi.rcWork.top;
    }
    if (!CreateWindowExW(TD_EXSTYLE, L"TDialog", title ? title : L"", TD_STYLE, x, y, r.right - r.left, r.bottom - r.top,
                         root, NULL, GetModuleHandleW(NULL), &d)) {
        free_fonts(&d);
        return cancel_id;
    }
    set_dark_frame(d.hwnd, g_dark);
    if (root) EnableWindow(root, FALSE);
    ShowWindow(d.hwnd, SW_SHOW);
    SetForegroundWindow(d.hwnd);
    SetFocus(d.hwnd);
    while (!d.done) {
        int got = GetMessageW(&msg, NULL, 0, 0);
        if (got <= 0) {
            quit = got == 0;
            quit_code = msg.wParam;
            if (!d.done) finish(&d, cancel_id);
            break;
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    if (root) EnableWindow(root, TRUE);
    DestroyWindow(d.hwnd);
    if (root) SetActiveWindow(root);
    free_fonts(&d);
    if (quit) PostQuitMessage((int)quit_code);
    if (check) *check = d.checked;
    return d.result;
}

int td_buttons_for_type(UINT type, int ids[3], int *default_id, int *cancel_id)
{
    int n, def;
    switch (type & MB_TYPEMASK) {
    case MB_OKCANCEL: ids[0] = IDOK; ids[1] = IDCANCEL; n = 2; *cancel_id = IDCANCEL; break;
    case MB_YESNO: ids[0] = IDYES; ids[1] = IDNO; n = 2; *cancel_id = IDNO; break;
    case MB_YESNOCANCEL: ids[0] = IDYES; ids[1] = IDNO; ids[2] = IDCANCEL; n = 3; *cancel_id = IDCANCEL; break;
    case MB_RETRYCANCEL: ids[0] = IDRETRY; ids[1] = IDCANCEL; n = 2; *cancel_id = IDCANCEL; break;
    case MB_ABORTRETRYIGNORE: ids[0] = IDABORT; ids[1] = IDRETRY; ids[2] = IDIGNORE; n = 3; *cancel_id = IDABORT; break;
    default: ids[0] = IDOK; n = 1; *cancel_id = IDOK; break;
    }
    def = (type & MB_DEFMASK) == MB_DEFBUTTON2 ? 1 : (type & MB_DEFMASK) == MB_DEFBUTTON3 ? 2 : 0;
    *default_id = ids[def < n ? def : 0];
    return n;
}

static const wchar_t *label_for(int id)
{
    switch (id) {
    case IDOK: return L"OK";
    case IDCANCEL: return L"Cancel";
    case IDYES: return L"Yes";
    case IDNO: return L"No";
    case IDRETRY: return L"Try again";
    case IDABORT: return L"Stop";
    case IDIGNORE: return L"Ignore";
    }
    return L"OK";
}

int td_message_box(HWND owner, const wchar_t *text, const wchar_t *title, UINT type)
{
    int ids[3], def, cancel, n, i;
    TdButton b[3];
    n = td_buttons_for_type(type, ids, &def, &cancel);
    for (i = 0; i < n; i++) {
        b[i].id = ids[i];
        b[i].label = label_for(ids[i]);
        b[i].detail = NULL;
        b[i].style = ids[i] == def ? TD_PRIMARY : TD_NORMAL;
    }
    return td_show(owner, title, NULL, text, b, n, def, cancel, NULL, NULL);
}
