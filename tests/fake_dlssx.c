/* A stand-in for DLSSX in test_presets.py and the screenshots: keeps the game's driver settings and files in dlssx-state.txt next to itself
   and answers in the --log file as DLSSX 2.8.3 does. Everything it was asked goes to dlssx-calls.txt. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
int wmain(int argc, wchar_t** argv) {
    wchar_t dir[MAX_PATH], path[MAX_PATH], preset[64] = L"Default", scale[64] = L"Default", dll[64] = L"game";
    int swapped = 0, refuse = 0;
    const wchar_t *mode = L"", *log = NULL;
    GetModuleFileNameW(NULL, dir, MAX_PATH); wcsrchr(dir, L'\\')[1] = 0;
    swprintf(path, MAX_PATH, L"%lsdlssx-state.txt", dir);
    FILE* f = _wfopen(path, L"r");
    if (f) { fwscanf(f, L"%63l[^\n]\n%63l[^\n]\n%63l[^\n]\n%d %d", preset, scale, dll, &swapped, &refuse); fclose(f); }
    wchar_t calls[MAX_PATH]; swprintf(calls, MAX_PATH, L"%lsdlssx-calls.txt", dir);
    FILE* c = _wfopen(calls, L"a");
    for (int i = 1; i < argc; ++i) {
        fprintf(c, "%ls%c", argv[i], i + 1 < argc ? '|' : '\n');
        if (!wcscmp(argv[i], L"--driver") || !wcscmp(argv[i], L"--list") || !wcscmp(argv[i], L"--swap") || !wcscmp(argv[i], L"--restore")) mode = argv[i];
        if (i + 1 == argc) break;
        if (!wcscmp(argv[i], L"--log")) log = argv[i + 1];
        if (!wcscmp(argv[i], L"--preset")) wcscpy(preset, argv[i + 1]);
        if (!wcscmp(argv[i], L"--scale")) wcscpy(scale, argv[i + 1]);
        if (!wcscmp(argv[i], L"--dll")) wcscpy(dll, argv[i + 1]);
    }
    fclose(c);
    FILE* o = log ? _wfopen(log, L"wb") : NULL;
    if (!o) return 1;
    int bad = refuse && !wcscmp(mode, L"--swap");
    if (!wcscmp(mode, L"--driver")) fprintf(o, "profile: (none)\r\npreset: %ls\r\nscale: %ls\r\ndll: %ls\r\n", preset, scale, dll);
    else {
        if (!wcscmp(mode, L"--swap") && !bad) swapped = 1;
        if (!wcscmp(mode, L"--restore")) swapped = 0;
        fprintf(o, "dll: SR %s nvngx_dlss.dll\r\n%s", swapped ? "310.5.0.0 backup 3.7.0.0" : "3.7.0.0", bad ? "error: Can't write to the game's folder. (admin)\r\n" : "ok: 1\r\n");
    }
    if (refuse == 2 && !wcscmp(mode, L"--list")) return 1;
    fclose(o);
    f = _wfopen(path, L"w");
    fwprintf(f, L"%ls\n%ls\n%ls\n%d %d", preset, scale, dll, swapped, refuse);
    fclose(f);
    return bad;
}
