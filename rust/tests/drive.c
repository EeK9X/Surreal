/* Drives the window of the Rust preview from outside, through the shared code's test messages.
   Build: x86_64-w64-mingw32-gcc -O2 -s -municode -o drive.exe drive.c
   Usage: drive.exe <exe> <step> ...   Each step prints one line; exit code: number of steps that failed.
     start[:arguments]   starts the exe and waits for its window or a dialog
     second              starts it once more: that one must end by itself
     adopt               goes on with a window that is there already, such as the one an update started
     run:<arguments>     starts it without waiting for anything
     press:<id>          presses a control (must be there and on)
     has:<id>  hasnot:<id>
     q:<n>               prints a value (see appkit window::query)
     own:<n>[=<value>]   prints the app's own value; with =, waits up to 20 s for it
     clean               no clipped text, nothing outside the window, no control number used twice
     dlg:<id>            waits for a dialog and presses that button
     nodlg               no dialog is open
     type:<text>         types into the control that has the keyboard
     close  ended  kill  sleep:<ms>  size:<w>x<h> */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
#define PRESS (WM_APP + 30)
#define QUERY (WM_APP + 31)
#define OWN (1ull << 32)
static DWORD pid; static HANDLE proc; static int bad;
static const wchar_t *want; static HWND got;
static BOOL CALLBACK each(HWND h, LPARAM lp) {
    wchar_t c[64] = { 0 }; DWORD p = 0;
    GetClassNameW(h, c, 64); GetWindowThreadProcessId(h, &p);
    if (p == pid && !wcscmp(c, want) && IsWindowVisible(h)) { got = h; return FALSE; }
    return TRUE;
}
static HWND find(const wchar_t *cls) { got = NULL; want = cls; EnumWindows(each, 0); return got; }
static HWND mainw(void) { return find(L"Surreal-Rust.Main"); }
static long long ask(unsigned long long n) {
    DWORD_PTR r = 0; HWND h = mainw();
    if (!h || !SendMessageTimeoutW(h, QUERY, (WPARAM)n, 0, SMTO_NORMAL, 5000, &r)) return -999;
    return (long long)r;
}
static void say(const wchar_t *step, int ok, long long v) { wprintf(L"%ls %ls %lld\n", ok ? L"ok" : L"BAD", step, v); fflush(stdout); if (!ok) bad++; }
static int launch(const wchar_t *exe, const wchar_t *args) {
    STARTUPINFOW si = { sizeof si }; PROCESS_INFORMATION pi; wchar_t cl[2048];
    swprintf(cl, 2048, L"\"%ls\" %ls", exe, args);
    if (!CreateProcessW(exe, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return 0;
    pid = pi.dwProcessId; proc = pi.hProcess; return 1;
}
int wmain(int n, wchar_t **a) {
    for (int i = 2; i < n; i++) {
        wchar_t *s = a[i], *v = wcschr(s, L':'); v = v ? v + 1 : L"";
#define IS(x) (!wcsncmp(s, x, wcslen(x)))
        if (IS(L"start")) {
            int ok = launch(a[1], v);
            for (int t = 0; ok && t < 300 && !mainw() && !find(L"TDialog"); t++) Sleep(50);
            say(s, ok && (mainw() || find(L"TDialog")), 0);
        } else if (IS(L"second")) {
            DWORD p1 = pid; HANDLE h1 = proc; int ok = launch(a[1], v) && WaitForSingleObject(proc, 20000) == WAIT_OBJECT_0;
            pid = p1; proc = h1; say(s, ok && mainw(), 0);
        } else if (IS(L"adopt")) {
            HWND h = NULL; for (int t = 0; t < 400 && !(h = FindWindowW(L"Surreal-Rust.Main", NULL)); t++) Sleep(50);
            if (h) { GetWindowThreadProcessId(h, &pid); proc = OpenProcess(PROCESS_ALL_ACCESS, FALSE, pid); }
            say(s, h != NULL, 0);
        } else if (IS(L"run:")) say(s, launch(a[1], v), 0);
        else if (IS(L"press:")) {
            /* Posted: a press that opens a dialog would hold a sent message until the dialog closes. */
            int there = 0; for (int t = 0; t < 40 && !(there = ask(1000 + _wtoi64(v)) == 1); t++) Sleep(50);
            if (there) PostMessageW(mainw(), PRESS, (WPARAM)_wtoi64(v), 0);
            Sleep(250); say(s, there, 0);
        } else if (IS(L"hasnot:")) say(s, ask(1000 + _wtoi64(v)) == 0, 0);
        else if (IS(L"has:")) say(s, ask(1000 + _wtoi64(v)) == 1, 0);
        else if (IS(L"q:")) say(s, 1, ask(_wtoi64(v)));
        else if (IS(L"own:")) {
            wchar_t *e = wcschr(v, L'='); long long x = ask(OWN + _wtoi64(v));
            for (int t = 0; e && x != _wtoi64(e + 1) && t < 200; t++) { Sleep(100); x = ask(OWN + _wtoi64(v)); }
            say(s, !e || x == _wtoi64(e + 1), x);
        } else if (IS(L"clean")) { long long c = ask(0), o = ask(1), d = ask(9); say(s, !c && !o && !d, c * 10000 + o * 100 + d); }
        else if (IS(L"dlg:")) {
            HWND d = NULL; for (int t = 0; t < 200 && !(d = find(L"TDialog")); t++) Sleep(50);
            long long c = d ? SendMessageW(d, QUERY, 0, 0) : -1; Sleep(100);
            if (d) PostMessageW(d, WM_COMMAND, _wtoi(v), 0);
            for (int t = 0; d && t < 100 && IsWindow(d) && IsWindowVisible(d); t++) Sleep(50);
            say(s, d && !c && !(IsWindow(d) && IsWindowVisible(d)), c);
        } else if (IS(L"nodlg")) say(s, !find(L"TDialog"), 0);
        else if (IS(L"type:")) {
            GUITHREADINFO g = { sizeof g }; GetGUIThreadInfo(GetWindowThreadProcessId(mainw(), NULL), &g);
            for (wchar_t *c = v; *c; c++) PostMessageW(g.hwndFocus, WM_CHAR, *c, 0);
            Sleep(200); say(s, g.hwndFocus != NULL, 0);
        } else if (IS(L"close")) { HWND h = mainw(); say(s, h && PostMessageW(h, WM_CLOSE, 0, 0), 0); }
        else if (IS(L"ended")) say(s, WaitForSingleObject(proc, 20000) == WAIT_OBJECT_0, 0);
        else if (IS(L"kill")) { TerminateProcess(proc, 1); say(s, 1, 0); }
        else if (IS(L"sleep:")) Sleep(_wtoi(v));
        else if (IS(L"size:")) { int w = _wtoi(v), h = _wtoi(wcschr(v, L'x') + 1); SetWindowPos(mainw(), NULL, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER); Sleep(300); say(s, 1, 0); }
        else say(s, 0, -1);
    }
    return bad;
}
