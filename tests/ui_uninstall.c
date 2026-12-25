/* UI test: uninstall must not flash a console window (the self-delete helper runs hidden).
   Starts "Surreal.exe --uninstall-silent delete", then counts visible console windows (ConsoleWindowClass on Windows,
   WineConsoleClass under Wine) from the start until Surreal.exe is gone plus 2 seconds. Prints the count.
   With a game's program as second argument (a copy of this one, which then only sleeps): starts it, then runs
   "Surreal.exe --uninstall" and answers its dialogs: delete everything, Retry once the game is closed, OK.
   Build: x86_64-w64-mingw32-gcc -O2 -s -municode -o ui_uninstall.exe tests/ui_uninstall.c -luser32
   Usage: ui_uninstall.exe <folder with Surreal.exe> [game program] */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

static int seen = 0;
static BOOL CALLBACK each(HWND h, LPARAM lp) {
    wchar_t cls[64] = { 0 };
    GetClassNameW(h, cls, 64);
    if ((!wcscmp(cls, L"ConsoleWindowClass") || !wcscmp(cls, L"WineConsoleClass")) && IsWindowVisible(h)) seen++;
    return TRUE;
}
static int exists(const wchar_t* p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

/* The dialog on screen with that button (dialog buttons answer WM_COMMAND with their id), or NULL after 15 seconds. */
static HWND dialog(HWND after) {
    for (int i = 0; i < 150; i++) { HWND d = FindWindowW(L"TDialog", NULL); if (d && d != after && IsWindowVisible(d)) { Sleep(300); return d; } Sleep(100); }
    return NULL;
}
static int with_game(const wchar_t* dir, const wchar_t* exe, const wchar_t* game) {
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION gp = { 0 }, pi = { 0 };
    wchar_t cl[MAX_PATH * 2];
    if (!CreateProcessW(game, NULL, NULL, NULL, FALSE, 0, NULL, dir, &si, &gp)) { printf("FAIL game start\n"); return 1; }
    Sleep(500);
    swprintf(cl, MAX_PATH * 2, L"\"%ls\" --uninstall", exe);
    if (!CreateProcessW(exe, cl, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) { printf("FAIL start\n"); TerminateProcess(gp.hProcess, 0); return 1; }
    HWND d1 = dialog(NULL), d2 = NULL, d3 = NULL;
    if (d1) { PostMessageW(d1, WM_COMMAND, 102, 0); d2 = dialog(d1); }
    wchar_t data[MAX_PATH]; swprintf(data, MAX_PATH, L"%ls\\Data", dir);
    printf("asked to close the game: %s\n", d2 && exists(data) ? "yes" : "no");
    TerminateProcess(gp.hProcess, 0); WaitForSingleObject(gp.hProcess, 5000);
    if (d2) { PostMessageW(d2, WM_COMMAND, IDRETRY, 0); d3 = dialog(d2); }
    if (d3) PostMessageW(d3, WM_COMMAND, IDOK, 0);
    int ended = WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0;
    if (!ended) TerminateProcess(pi.hProcess, 1);
    printf("went on after retry: %s\n", d3 && ended && !exists(data) ? "yes" : "no");
    return 0;
}

int wmain(int argc, wchar_t** argv) {
    if (wcsstr(argv[0], L"-Shipping")) { Sleep(60000); return 0; }   /* running as the game */
    if (argc < 2) { printf("usage: ui_uninstall <folder>\n"); return 2; }
    wchar_t exe[MAX_PATH], cl[MAX_PATH * 2];
    swprintf(exe, MAX_PATH, L"%ls\\Surreal.exe", argv[1]);
    swprintf(cl, MAX_PATH * 2, L"\"%ls\" --uninstall-silent delete", exe);
    if (argc > 2) return with_game(argv[1], exe, argv[2]);
    STARTUPINFOW si = { sizeof(si) }; PROCESS_INFORMATION pi = { 0 };
    if (!CreateProcessW(exe, cl, NULL, NULL, FALSE, 0, NULL, argv[1], &si, &pi)) { printf("FAIL start\n"); return 1; }
    CloseHandle(pi.hThread);
    int peak = 0;
    ULONGLONG t0 = GetTickCount64(), gone = 0;
    for (;;) {
        seen = 0; EnumWindows(each, 0);
        if (seen > peak) peak = seen;
        ULONGLONG now = GetTickCount64();
        if (!gone && !exists(exe)) gone = now;
        if (gone && now - gone > 2000) break;
        if (now - t0 > 40000) break;
        Sleep(10);
    }
    CloseHandle(pi.hProcess);
    printf("exe removed: %s\n", gone ? "yes" : "no");
    printf("console windows seen: %d\n", peak);
    return (gone && peak == 0) ? 0 : 1;
}
