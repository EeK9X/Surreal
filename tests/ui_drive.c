/* Drives the real Surreal window with the mouse and keys given, then closes it. test_ui.py checks what was saved.
   Build: x86_64-w64-mingw32-gcc -O2 -s -municode -o ui_drive.exe tests/ui_drive.c -luser32
   Usage: ui_drive.exe <folder with Surreal.exe> { click x y | rclick x y | drag x y to-x | dragesc x y to-x | key code | wait ms }...   (design units) */
#include <windows.h>
#include <stdio.h>
#include <math.h>

static HWND h;
static float scale;
static void draw(void) { RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW); }
static LPARAM at(float x, float y) { return MAKELPARAM(lroundf(x * scale), lroundf(y * scale)); }
static void move(float x, float y, WPARAM keys) {
    POINT pt = { lroundf(x * scale), lroundf(y * scale) }; ClientToScreen(h, &pt); SetCursorPos(pt.x, pt.y); Sleep(60);
    PostMessageW(h, WM_MOUSEMOVE, keys, at(x, y)); Sleep(100); draw();
}
static void button(UINT m, float x, float y, WPARAM keys) { PostMessageW(h, m, keys, at(x, y)); Sleep(200); draw(); Sleep(200); }

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) return 2;
    wchar_t exe[MAX_PATH]; swprintf(exe, MAX_PATH, L"%ls\\Surreal.exe", argv[1]);
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = { 0 };
    CreateProcessW(exe, NULL, NULL, NULL, FALSE, 0, NULL, argv[1], &si, &pi);
    for (int i = 0; i < 300 && !((h = FindWindowW(L"SurrealMain", NULL)) && IsWindowVisible(h)); ++i) Sleep(100);
    if (!h) { printf("no window\n"); return 3; }
    Sleep(2500);   /* the game list */
    ShowWindow(h, SW_RESTORE); Sleep(400);   /* the layout the coordinates come from */
    RECT cr; GetClientRect(h, &cr); scale = cr.right / 1320.f;
    int bad = 0;
    for (int i = 2; i < argc;) {
        const wchar_t* c = argv[i];
        int drag = !wcsncmp(c, L"drag", 4), one = !wcscmp(c, L"key") || !wcscmp(c, L"wait"), n = drag ? 4 : one ? 2 : 3;
        if (i + n > argc) { bad = 1; break; }
        if (one) {
            int v = _wtoi(argv[i + 1]);
            if (*c == L'w') Sleep(v); else { PostMessageW(h, WM_KEYDOWN, v, 0); Sleep(400); draw(); }
            i += n;
            continue;
        }
        float x = (float)_wtof(argv[i + 1]), y = (float)_wtof(argv[i + 2]);
        move(x, y, 0);
        if (drag) {
            float to = (float)_wtof(argv[i + 3]);
            button(WM_LBUTTONDOWN, x, y, MK_LBUTTON);
            for (int k = 1; k <= 8; ++k) move(x + (to - x) * k / 8, y, MK_LBUTTON);
            if (!wcscmp(c, L"dragesc")) button(WM_KEYDOWN, 0, 0, VK_ESCAPE);
            button(WM_LBUTTONUP, to, y, 0);
        } else {
            int right = !wcscmp(c, L"rclick");
            button(right ? WM_RBUTTONDOWN : WM_LBUTTONDOWN, x, y, right ? MK_RBUTTON : MK_LBUTTON);
            button(right ? WM_RBUTTONUP : WM_LBUTTONUP, x, y, 0);
        }
        Sleep(400);
        i += n;
    }
    PostMessageW(h, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(pi.hProcess, 15000) != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 1); bad = 1; }
    return bad;
}
