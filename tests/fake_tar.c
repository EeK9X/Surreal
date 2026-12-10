/* Test helper only (Wine has no tar.exe): "tar.exe -xf <zip> -C <dir>" for zips with stored (uncompressed) entries.
   Build: x86_64-w64-mingw32-gcc -O2 -s -o tar.exe tests/fake_tar.c */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned rd16(const unsigned char* p) { return p[0] | (p[1] << 8); }
static unsigned rd32(const unsigned char* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24); }

int main(int argc, char** argv) {
    const char *zip = NULL, *dir = ".";
    for (int i = 1; i + 1 < argc; ++i) { if (!strcmp(argv[i], "-xf")) zip = argv[i + 1]; if (!strcmp(argv[i], "-C")) dir = argv[i + 1]; }
    if (!zip) return 2;
    FILE* f = fopen(zip, "rb"); if (!f) return 3;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char* b = malloc(n); if (fread(b, 1, n, f) != (size_t)n) return 4; fclose(f);
    long at = 0;
    while (at + 30 <= n && rd32(b + at) == 0x04034b50) {
        unsigned method = rd16(b + at + 8), csize = rd32(b + at + 18), nlen = rd16(b + at + 26), xlen = rd16(b + at + 28);
        char name[1024]; if (nlen >= sizeof(name)) return 5;
        memcpy(name, b + at + 30, nlen); name[nlen] = 0;
        const unsigned char* data = b + at + 30 + nlen + xlen;
        if (strstr(name, "..")) return 6;
        char path[2048]; snprintf(path, sizeof(path), "%s\\%s", dir, name);
        for (char* p = path; *p; ++p) if (*p == '/') *p = '\\';
        if (name[nlen - 1] == '/') { CreateDirectoryA(path, NULL); }
        else {
            if (method != 0) return 7;
            for (char* p = path + strlen(dir) + 1; *p; ++p) if (*p == '\\') { *p = 0; CreateDirectoryA(path, NULL); *p = '\\'; }
            FILE* o = fopen(path, "wb"); if (!o) return 8;
            fwrite(data, 1, csize, o); fclose(o);
        }
        at = (long)(data - b) + csize;
    }
    return 0;
}
