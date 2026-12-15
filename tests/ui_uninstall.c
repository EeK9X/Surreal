/* UI test: uninstall must not flash a console window (the self-delete helper runs hidden).
   Starts "Surreal.exe --uninstall-silent delete", then counts visible console windows (ConsoleWindowClass on Windows,
   WineConsoleClass under Wine) from the start until Surreal.exe is gone plus 2 seconds. Prints the count.
   Build: x86_64-w64-mingw32-gcc -O2 -s -municode -o ui_uninstall.exe tests/ui_uninstall.c -luser32
   Usage: ui_uninstall.exe <folder with Surreal.exe> */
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

int wmain(int argc, wchar_t** argv) {
    if (argc < 2) { printf("usage: ui_uninstall <folder>\n"); return 2; }
    wchar_t exe[MAX_PATH], cl[MAX_PATH * 2];
    swprintf(exe, MAX_PATH, L"%ls\\Surreal.exe", argv[1]);
    swprintf(cl, MAX_PATH * 2, L"\"%ls\" --uninstall-silent delete", exe);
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
