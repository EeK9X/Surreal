/* UI test: drives the real Surreal window from outside (app rules: tests press real controls, never from inside the app).
   Checks: title "Surreal <version>"; text boxes not drawn over; opens maximized, and restored has the default size for the text size; bottom-right resize grip;
   a dragged size is not kept after a restart; text size 100% opens at 1320 x 860 design units.
   Build: x86_64-w64-mingw32-gcc -O2 -s -municode -o ui_window.exe tests/ui_window.c -luser32 -lgdi32
   Usage: ui_window.exe <folder with Surreal.exe> <version> */
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <stdlib.h>

static int fails = 0;
static void check(int ok, const char* what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); fflush(stdout); if (!ok) fails++; }

static PROCESS_INFORMATION start(const wchar_t* dir) {
    wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\Surreal.exe", dir);
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = { 0 };
    CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi);
    return pi;
}
static HWND wait_window(void) {
    for (int i = 0; i < 300; ++i) { HWND h = FindWindowW(L"SurrealMain", NULL); if (h && IsWindowVisible(h)) { Sleep(500); return h; } Sleep(100); }
    return NULL;
}
/* Surreal opens maximized; the size checks are about the window behind that. */
static HWND wait_restored(void) {
    HWND h = wait_window();
    if (h) { ShowWindow(h, SW_RESTORE); Sleep(400); }
    return h;
}
static void stop(HWND h, PROCESS_INFORMATION pi) {
    PostMessageW(h, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(pi.hProcess, 15000) != WAIT_OBJECT_0) TerminateProcess(pi.hProcess, 1);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
}
static void write_ini(const wchar_t* dir, const wchar_t* key, const wchar_t* value) {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\Data\\Surreal.ini", dir);
    WritePrivateProfileStringW(L"App", key, value, ini);
}
static void write_size(const wchar_t* dir, int pct) {
    wchar_t ini[MAX_PATH], v[16]; swprintf(ini, MAX_PATH, L"%ls\\Data\\Surreal.ini", dir); swprintf(v, 16, L"%d", pct);
    WritePrivateProfileStringW(L"App", L"TextSize", v, ini);
}
/* The expected client width: 1320 design units at the text size, smaller only when the screen is too narrow. */
static int expected_w(HWND h, int pct) {
    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    RECT wr, cr; GetWindowRect(h, &wr); GetClientRect(h, &cr);
    int frame = (wr.right - wr.left) - cr.right;
    float dpi = GetDpiForWindow(h) / 96.f;
    float zoom = fminf(pct / 100.f, (float)(wa.right - wa.left - frame) / (1320 * dpi));
    return (int)lroundf(1320 * dpi * zoom);
}

/* Real mouse messages to the window: move, press, release (a frame is drawn between them). The real pointer goes
   there too, or the system repeats its old place as a mouse move after the window resizes. */
static void click(HWND h, int x, int y) {
    LPARAM lp = MAKELPARAM(x, y);
    POINT pt = { x, y }; ClientToScreen(h, &pt); SetCursorPos(pt.x, pt.y); Sleep(200);
    PostMessageW(h, WM_MOUSEMOVE, 0, lp); Sleep(400); RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    PostMessageW(h, WM_LBUTTONDOWN, MK_LBUTTON, lp); Sleep(400); RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW);
    PostMessageW(h, WM_LBUTTONUP, 0, lp); Sleep(400); RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW); Sleep(800);
}
static int saved_size(const wchar_t* dir) {
    wchar_t ini[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\Data\\Surreal.ini", dir);
    return (int)GetPrivateProfileIntW(L"App", L"TextSize", -1, ini);
}

static int copied_size(const wchar_t* dir) {   /* the text size in the settings copy ([Backup] Folder) */
    wchar_t ini[MAX_PATH], to[MAX_PATH]; swprintf(ini, MAX_PATH, L"%ls\\Data\\Surreal.ini", dir);
    GetPrivateProfileStringW(L"Backup", L"Folder", L"", to, MAX_PATH - 16, ini); wcscat(to, L"\\Surreal.ini");
    return (int)GetPrivateProfileIntW(L"App", L"TextSize", -1, to);
}
/* The Advanced box of the selected game (the only text box with more than one line), and what is saved from it. */
static BOOL CALLBACK multiline(HWND e, LPARAM lp) {
    if (GetWindowLongW(e, GWL_STYLE) & ES_MULTILINE) { *(HWND*)lp = e; return FALSE; }
    return TRUE;
}
static void type(HWND e, const wchar_t* s) { for (; *s; ++s) SendMessageW(e, WM_CHAR, *s, 1); }
static const wchar_t* lines_file(const wchar_t* dir) {
    static wchar_t p[MAX_PATH];
    swprintf(p, MAX_PATH, L"%ls\\Data\\Games\\manual_8def512991de.custom.txt", dir);
    return p;
}
static int saved_lines(const wchar_t* dir, const char* want) {
    const wchar_t* p = lines_file(dir); char b[512] = { 0 };
    FILE* f = _wfopen(p, L"rb"); if (!f) return 0;
    fread(b, 1, sizeof(b) - 1, f); fclose(f);
    return strstr(b, want) != NULL;
}

/* The title bar's logo at a high scale, compared on screen with the one in Surreal.exe at the size Windows wants there.
   Runs in a Wine desktop (explorer /desktop), where Wine draws title bars. */
static int logo(const wchar_t* dir) {
    enum { N = 48, AREA = 100 };
    static COLORREF seen[AREA][AREA], want[N][N];
    wchar_t txt[MAX_PATH]; swprintf(txt, MAX_PATH, L"%ls\\logo.txt", dir);
    _wfreopen(txt, L"w", stdout);   /* explorer doesn't pass the output on */
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    check(GetSystemMetrics(SM_CXSMICON) == N, "the screen is at 300%");
    PROCESS_INFORMATION pi = start(dir);
    HWND h = wait_window();
    wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\Surreal.exe", dir);
    HICON ic = (HICON)LoadImageW(LoadLibraryExW(exe, NULL, LOAD_LIBRARY_AS_DATAFILE), MAKEINTRESOURCEW(1), IMAGE_ICON, N, N, 0);
    Sleep(1500);
    RECT wr = { 0 }; if (h) GetWindowRect(h, &wr);
    HDC screen = GetDC(NULL), mem = CreateCompatibleDC(screen);
    int x0 = wr.left > 0 ? wr.left : 0, y0 = wr.top > 0 ? wr.top : 0;
    for (int y = 0; y < AREA; ++y) for (int x = 0; x < AREA; ++x) seen[y][x] = GetPixel(screen, x0 + x, y0 + y);
    SelectObject(mem, CreateCompatibleBitmap(screen, N, N));
    RECT all = { 0, 0, N, N }; FillRect(mem, &all, CreateSolidBrush(GetPixel(screen, (wr.left + wr.right) / 2, y0 + 20)));
    DrawIconEx(mem, 0, 0, ic, N, N, 0, NULL, DI_NORMAL);
    for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) want[y][x] = GetPixel(mem, x, y);
    double best = 255;
    for (int oy = 0; oy <= AREA - N; ++oy) for (int ox = 0; ox <= AREA - N; ++ox) {
        long d = 0;
        for (int y = 0; y < N; ++y) for (int x = 0; x < N; ++x) {
            COLORREF a = seen[oy + y][ox + x], b = want[y][x];
            d += abs(GetRValue(a) - GetRValue(b)) + abs(GetGValue(a) - GetGValue(b)) + abs(GetBValue(a) - GetBValue(b));
        }
        best = fmin(best, d / (3.0 * N * N));
    }
    printf("  logo differs by %.2f of 255\n", best);
    check(h && ic && best < 1, "the title bar's logo is sharp at 300%");
    stop(h, pi);
    return fails != 0;
}

int wmain(int argc, wchar_t** argv) {
    if (argc == 3 && !wcscmp(argv[2], L"logo")) return logo(argv[1]);
    if (argc < 3) { printf("usage: ui_window <folder> <version> [settings-button-x slider-x0 slider-x1 slider-y, in design units]\n"); return 2; }
    const wchar_t* dir = argv[1];
    wchar_t want[64]; swprintf(want, 64, L"Surreal %ls", argv[2]);

    write_size(dir, 125);
    PROCESS_INFORMATION pi = start(dir);
    HWND h = wait_window();
    check(h != NULL, "the window opens");
    if (!h) return 1;
    check(IsZoomed(h), "it opens maximized");
    PROCESS_INFORMATION second = start(dir);
    WaitForSingleObject(second.hProcess, 15000);
    CloseHandle(second.hProcess); CloseHandle(second.hThread);
    check(IsZoomed(h), "starting Surreal again leaves the open window maximized");
    ShowWindow(h, SW_MINIMIZE); Sleep(400);
    second = start(dir);
    WaitForSingleObject(second.hProcess, 15000); Sleep(400);
    CloseHandle(second.hProcess); CloseHandle(second.hThread);
    check(!IsIconic(h) && IsZoomed(h), "starting Surreal again brings a minimized window back maximized");
    ShowWindow(h, SW_RESTORE); Sleep(400);
    wchar_t title[128] = { 0 }; GetWindowTextW(h, title, 128);
    check(wcscmp(title, want) == 0, "the title bar shows the app name and version");
    check((GetWindowLongW(h, GWL_STYLE) & WS_CLIPCHILDREN) != 0, "the window's drawing leaves its text boxes alone");
    HWND search = FindWindowExW(h, NULL, L"Edit", NULL);
    check(search != NULL && IsWindowVisible(search), "the search box shows");
    if (search) {   /* oracle: the empty search box shows its placeholder text on screen (more than one color in it) */
        RECT sr; GetWindowRect(search, &sr);
        HDC scr = GetDC(NULL);
        COLORREF first = GetPixel(scr, sr.left + 2, (sr.top + sr.bottom) / 2);
        int other = 0;
        for (int x = sr.left; x < sr.right; x += 1) for (int y = sr.top; y < sr.bottom; y += 2) if (GetPixel(scr, x, y) != first) other++;
        ReleaseDC(NULL, scr);
        check(other > 20, "the search box shows its placeholder");
    }
    RECT cr; GetClientRect(h, &cr);
    int ew = expected_w(h, 125);
    printf("  client %ld x %ld, expected width %d\n", cr.right, cr.bottom, ew);
    check(labs(cr.right - ew) <= 2, "has the default width for text size 125%");
    POINT p = { cr.right - 3, cr.bottom - 3 }; ClientToScreen(h, &p);
    LRESULT ht = SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(p.x, p.y));
    check(ht == HTBOTTOMRIGHT, "the bottom-right corner is a resize grip");
    POINT q = { cr.right / 2, cr.bottom / 2 }; ClientToScreen(h, &q);
    check(SendMessageW(h, WM_NCHITTEST, 0, MAKELPARAM(q.x, q.y)) == HTCLIENT, "the middle of the window is not the grip");
    RECT wr; GetWindowRect(h, &wr);
    SetWindowPos(h, NULL, wr.left + 20, wr.top + 10, (wr.right - wr.left) * 3 / 4, (wr.bottom - wr.top) * 3 / 4, SWP_NOZORDER);
    Sleep(400);
    RECT cr2; GetClientRect(h, &cr2);
    check(cr2.right < cr.right, "the window can be dragged narrower");
    stop(h, pi);

    pi = start(dir);
    h = wait_window();
    check(h != NULL, "the window opens again");
    if (!h) return 1;
    check(IsZoomed(h), "it opens maximized after it was closed as a smaller window");
    ShowWindow(h, SW_RESTORE); Sleep(400);
    GetClientRect(h, &cr);
    check(labs(cr.right - expected_w(h, 125)) <= 2, "a dragged size is not kept after a restart");
    RECT wr2; GetWindowRect(h, &wr2);
    check(labs(wr2.left - (wr.left + 20)) <= 2, "it opens where it was left");
    stop(h, pi);

    write_size(dir, 100);
    pi = start(dir);
    h = wait_restored();
    if (!h) { check(0, "the window opens at 100%"); return 1; }
    GetClientRect(h, &cr);
    printf("  client %ld x %ld at 100%%\n", cr.right, cr.bottom);
    check(labs(cr.right - expected_w(h, 100)) <= 2, "has the default width for text size 100%");
    stop(h, pi);

    /* The Text size slider ends at 150%; an older 200% opens as 150%. The clicks below cover the other stops. */
    write_size(dir, 200);
    pi = start(dir);
    h = wait_restored();
    if (!h) { check(0, "the window opens at an old text size"); return 1; }
    GetClientRect(h, &cr);
    check(labs(cr.right - expected_w(h, 150)) <= 2, "an older text size of 200% has the default width for 150%");
    stop(h, pi);

    /* The Text size slider: open Settings and click every stop, in an order that jumps both ways; each click is saved
       and resizes the window. Needs the layout numbers from `Surreal.exe --shot ... --settings`. */
    if (argc >= 7) {
        float sbx = (float)_wtof(argv[3]), x0 = (float)_wtof(argv[4]), x1 = (float)_wtof(argv[5]), sy = (float)_wtof(argv[6]);
        write_size(dir, 100);
        pi = start(dir);
        h = wait_restored();
        if (!h) { check(0, "the window opens for the slider test"); return 1; }
        GetClientRect(h, &cr);
        float sc = cr.right / 1320.f;
        click(h, (int)(sbx * sc), (int)(cr.bottom - 28 * sc));
        static const int order[] = { 4, 0, 1, 3, 2, 4, 2, 0 };
        static const int pct[] = { 70, 85, 100, 125, 150 };
        for (int k = 0; k < 8; k++) {
            GetClientRect(h, &cr); sc = cr.right / 1320.f;
            int i = order[k];
            click(h, (int)((x0 + (x1 - x0) * i / 4) * sc), (int)(sy * sc));
            char msg[96]; snprintf(msg, sizeof(msg), "clicking the slider stop %d%% saves %d%%", pct[i], pct[i]);
            check(saved_size(dir) == pct[i], msg);
            GetClientRect(h, &cr);
            snprintf(msg, sizeof(msg), "the window resizes to its default size for %d%%", pct[i]);
            check(labs(cr.right - expected_w(h, pct[i])) <= 2, msg);
        }
        check(copied_size(dir) == pct[order[7]], "a new text size is in the settings copy too");
        stop(h, pi);
    }

    /* Maximized, the text size counts too: the search box grows with it. */
    static const int msize[] = { 70, 100, 150 };
    int sw[3] = { 0 };
    for (int k = 0; k < 3; k++) {
        write_size(dir, msize[k]);
        pi = start(dir); h = wait_window();
        HWND box = h ? FindWindowExW(h, NULL, L"Edit", NULL) : NULL;
        for (int i = 0; box && i < 100; ++i) { GetClientRect(box, &cr); sw[k] = cr.right; if (sw[k] > 10) break; Sleep(100); }   /* 10 until the first frame places it */
        if (k == 2 && argc >= 7 && h) {   /* clicking the slider keeps the window maximized */
            float u = sw[1] ? (float)sw[2] / sw[1] : 1.25f;
            GetClientRect(h, &cr); u *= fminf(cr.right / 1320.f, cr.bottom / 640.f);
            click(h, (int)(_wtof(argv[3]) * u), (int)(cr.bottom - 28 * u));
            click(h, (int)(_wtof(argv[4]) * u), (int)(_wtof(argv[6]) * u));
            check(saved_size(dir) == 70 && IsZoomed(h), "a new text size keeps the window maximized");
            ShowWindow(h, SW_RESTORE); Sleep(400); GetClientRect(h, &cr);
            check(labs(cr.right - expected_w(h, 70)) <= 2, "restored after that, it has the new text size's default width");
        }
        if (h) stop(h, pi);
    }
    printf("  search box %d %d %d\n", sw[0], sw[1], sw[2]);
    check(labs(sw[0] * 100 - sw[1] * 70) <= 200 && labs(sw[2] * 100 - sw[1] * 125) <= 200, "the text size counts in the maximized window");

    /* A text size that isn't offered opens at 100%; a window place saved by 1.5 (left top right bottom maximized)
       keeps its corner and has the default size once restored. */
    write_ini(dir, L"TextSize", L"999");
    write_ini(dir, L"Window", L"60 40 1500 900 1");
    pi = start(dir);
    h = wait_restored();
    if (!h) { check(0, "the window opens with old settings"); return 1; }
    GetClientRect(h, &cr); GetWindowRect(h, &wr2);
    check(labs(cr.right - expected_w(h, 100)) <= 2, "an unknown text size opens at 100%");
    check(!IsZoomed(h), "a window saved by 1.5 can be restored");
    check(labs(wr2.left - 60) <= 2, "a place saved by 1.5 is kept");

    /* Typing in Advanced: saved after a short pause, and at once when the window closes. */
    HWND adv = NULL; EnumChildWindows(h, multiline, (LPARAM)&adv);
    Sleep(1500);   /* the scan for games finishes and selects one */
    check(adv != NULL, "the Advanced box is there");
    if (adv) {
        SetWindowTextW(adv, L"");
        type(adv, L"r.One=1"); Sleep(1500);
        check(saved_lines(dir, "r.One=1"), "typed lines are saved after a short pause");
        type(adv, L"\rr.Two=2");
    }
    stop(h, pi);
    check(saved_lines(dir, "r.Two=2"), "closing the window saves lines typed just before");

    /* Another program has the saved lines open when Surreal selects the game, and lets go later. */
    HANDLE held = CreateFileW(lines_file(dir), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    pi = start(dir); h = wait_restored(); adv = NULL;
    if (h) EnumChildWindows(h, multiline, (LPARAM)&adv);
    Sleep(2500);
    if (held != INVALID_HANDLE_VALUE && adv) {
        type(adv, L"r.Three=3"); Sleep(1500);
        CloseHandle(held);
        type(adv, L" "); Sleep(1500);
        check(saved_lines(dir, "r.One=1") && saved_lines(dir, "r.Two=2") && saved_lines(dir, "r.Three=3"), "lines saved before and typed while their file was in use are both kept");
        held = CreateFileW(lines_file(dir), GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
        type(adv, L"\rr.Four=4"); Sleep(1500);
        CloseHandle(held);
        stop(h, pi); h = NULL;
        check(saved_lines(dir, "r.Four=4"), "lines that couldn't be saved at first are saved when the window closes");
    } else check(0, "the window opens while another program has the saved lines open");
    if (h) stop(h, pi);
    printf("%d failed\n", fails);
    return fails ? 1 : 0;
}
