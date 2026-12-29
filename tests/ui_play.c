/* Presses Play in Surreal's open window (any size), with real mouse messages. Built and used by test_presets.py. */
#include <windows.h>
int main(void) {
    HWND h = NULL;
    for (int i = 0; i < 60 && !h; ++i) { Sleep(250); h = FindWindowW(L"SurrealMain", NULL); }
    if (!h) return 1;
    Sleep(4000);   /* the games are listed first */
    RECT r; GetClientRect(h, &r);
    float s = r.right / 1320.f;   /* the layout scales with the width */
    int x = (int)(r.right - 60 * s), y = (int)(134 * s);
    LPARAM at = MAKELPARAM(x, y);
    POINT p = { x, y }; ClientToScreen(h, &p); SetCursorPos(p.x, p.y);
    UINT msgs[] = { WM_MOUSEMOVE, WM_LBUTTONDOWN, WM_LBUTTONUP };
    for (int i = 0; i < 3; ++i) { PostMessageW(h, msgs[i], i == 1 ? MK_LBUTTON : 0, at); Sleep(400); RedrawWindow(h, NULL, NULL, RDW_INVALIDATE | RDW_UPDATENOW); Sleep(200); }
    return 0;
}
