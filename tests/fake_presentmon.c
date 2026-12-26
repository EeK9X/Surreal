/* A stand-in for PresentMon in test_safety.py: writes what is in its own folder to the file after --output_file. */
#include <windows.h>
#include <stdio.h>
#include <wchar.h>
int wmain(int argc, wchar_t** argv) {
    const wchar_t* out = NULL;
    for (int i = 1; i + 1 < argc; ++i) if (!wcscmp(argv[i], L"--output_file")) out = argv[i + 1];
    FILE* f = out ? _wfopen(out, L"wb") : NULL;
    if (!f) return 1;
    wchar_t p[MAX_PATH];
    GetModuleFileNameW(NULL, p, MAX_PATH);
    wcscpy(wcsrchr(p, L'\\') + 1, L"*");
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW(p, &d);
    do if (d.cFileName[0] != L'.') fprintf(f, "beside %ls\n", d.cFileName); while (FindNextFileW(h, &d));
    fprintf(f, "%64s\n", "done");
    fclose(f);
    return 0;
}
