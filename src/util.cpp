// Surreal: utilities (strings, files, encodings, system, processes, hashing, HTTP, JSON, logging).
#include "common.h"
#include <shlobj.h>
#include <shellapi.h>
#include <tlhelp32.h>
#include <bcrypt.h>
#include <winhttp.h>
#include <dxgi.h>
#include <cstdarg>
#include <cstdio>
#include <cwctype>
#include <algorithm>

wstr g_app_dir, g_data_dir;

// ---------------------------------------------------------------- strings
wstr widen(const str& s) {
    if (s.empty()) return wstr();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
    wstr w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}
str narrow(const wstr& w) {
    if (w.empty()) return str();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    str s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
wstr fmt(const wchar_t* f, ...) {
    wchar_t buf[4096];
    va_list a; va_start(a, f);
    int n = _vsnwprintf(buf, 4095, f, a);
    va_end(a);
    if (n < 0) n = 4095;
    buf[n] = 0;
    return buf;
}
str fmta(const char* f, ...) {
    char buf[4096];
    va_list a; va_start(a, f);
    int n = vsnprintf(buf, 4095, f, a);
    va_end(a);
    if (n < 0 || n > 4095) n = 4095;
    buf[n] = 0;
    return buf;
}
wstr lower(wstr s) { for (auto& c : s) c = (wchar_t)towlower(c); return s; }
str lowera(str s) { for (auto& c : s) c = (char)tolower((unsigned char)c); return s; }
wstr trim(const wstr& s) {
    size_t a = s.find_first_not_of(L" \t\r\n\xFEFF");
    if (a == wstr::npos) return wstr();
    size_t b = s.find_last_not_of(L" \t\r\n");
    return s.substr(a, b - a + 1);
}
str trima(const str& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == str::npos) return str();
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}
bool ieq(const wstr& a, const wstr& b) { return _wcsicmp(a.c_str(), b.c_str()) == 0; }
bool starts_with_i(const wstr& s, const wstr& p) { return s.size() >= p.size() && _wcsnicmp(s.c_str(), p.c_str(), p.size()) == 0; }
bool ends_with_i(const wstr& s, const wstr& p) { return s.size() >= p.size() && _wcsicmp(s.c_str() + s.size() - p.size(), p.c_str()) == 0; }
bool contains_i(const wstr& hay, const wstr& needle) { return lower(hay).find(lower(needle)) != wstr::npos; }
std::vector<wstr> split(const wstr& s, wchar_t sep) {
    std::vector<wstr> out; size_t a = 0;
    for (;;) { size_t b = s.find(sep, a); out.push_back(s.substr(a, b == wstr::npos ? wstr::npos : b - a)); if (b == wstr::npos) break; a = b + 1; }
    return out;
}
std::vector<str> split_lines(const str& s) {
    std::vector<str> out; size_t a = 0;
    while (a <= s.size()) {
        size_t b = s.find('\n', a);
        str l = s.substr(a, b == str::npos ? str::npos : b - a);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        out.push_back(l);
        if (b == str::npos) break;
        a = b + 1;
    }
    return out;
}
wstr replace_all(wstr s, const wstr& a, const wstr& b) {
    if (a.empty()) return s;
    for (size_t p = 0; (p = s.find(a, p)) != wstr::npos; p += b.size()) s.replace(p, a.size(), b);
    return s;
}
bool wild(const wchar_t* p, const wchar_t* s) {
    if (!*p) return !*s;
    if (*p == L'*') { for (; ; ++s) { if (wild(p + 1, s)) return true; if (!*s) return false; } }
    if (!*s) return false;
    if (*p == L'?' || towlower(*p) == towlower(*s)) return wild(p + 1, s + 1);
    return false;
}
double to_num(const wstr& s, bool* ok) {
    wstr t = trim(s);
    if (ieq(t, L"true")) { if (ok) *ok = true; return 1; }
    if (ieq(t, L"false")) { if (ok) *ok = true; return 0; }
    wchar_t* end = nullptr;
    double v = wcstod(t.c_str(), &end);
    if (ok) *ok = !t.empty() && end && *end == 0;
    return v;
}

// ---------------------------------------------------------------- files
bool exists(const wstr& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool is_dir(const wstr& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY); }
bool is_file(const wstr& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY); }
wstr with_slash(wstr p) { if (!p.empty() && p.back() != L'\\' && p.back() != L'/') p += L'\\'; return p; }
wstr no_slash(wstr p) { while (p.size() > 3 && (p.back() == L'\\' || p.back() == L'/')) p.pop_back(); return p; }
wstr parent_of(const wstr& p) { wstr q = no_slash(p); size_t s = q.find_last_of(L"\\/"); return s == wstr::npos ? wstr() : q.substr(0, s); }
wstr file_part(const wstr& p) { size_t s = p.find_last_of(L"\\/"); return s == wstr::npos ? p : p.substr(s + 1); }
wstr full_path(const wstr& p) { wchar_t b[MAX_PATH * 4]; DWORD n = GetFullPathNameW(p.c_str(), MAX_PATH * 4, b, nullptr); return n ? wstr(b, n) : p; }
wstr join(const wstr& a, const wstr& b) { return with_slash(a) + b; }
bool mkdirs(const wstr& dir) {
    wstr d = no_slash(dir);
    if (d.empty() || is_dir(d)) return true;
    wstr p = parent_of(d);
    if (!p.empty() && p != d && !is_dir(p) && !mkdirs(p)) return false;
    return CreateDirectoryW(d.c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
}
bool read_file(const wstr& p, str& out) {
    HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz; GetFileSizeEx(h, &sz);
    if (sz.QuadPart > (1LL << 30)) { CloseHandle(h); return false; }
    out.resize((size_t)sz.QuadPart);
    DWORD got = 0; bool ok = true; size_t done = 0;
    while (done < out.size()) {
        DWORD want = (DWORD)std::min<size_t>(out.size() - done, 1 << 24);
        if (!ReadFile(h, &out[done], want, &got, nullptr) || got == 0) { ok = false; break; }
        done += got;
    }
    CloseHandle(h);
    if (!ok) out.resize(done);
    return ok;
}
bool write_file(const wstr& p, const str& data) {
    mkdirs(parent_of(p));
    wstr tmp = p + L".surreal-tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0; bool ok = data.empty() || (WriteFile(h, data.data(), (DWORD)data.size(), &w, nullptr) && w == data.size());
    FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok) { DeleteFileW(tmp.c_str()); return false; }
    if (is_file(p)) SetFileAttributesW(p.c_str(), GetFileAttributesW(p.c_str()) & ~FILE_ATTRIBUTE_READONLY);
    if (!MoveFileExW(tmp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(tmp.c_str()); return false; }
    return true;
}
bool copy_file(const wstr& src, const wstr& dst) {
    mkdirs(parent_of(dst));
    if (is_file(dst)) SetFileAttributesW(dst.c_str(), FILE_ATTRIBUTE_NORMAL);
    return CopyFileW(src.c_str(), dst.c_str(), FALSE) != 0;
}
bool delete_file(const wstr& p) {
    if (!exists(p)) return true;
    SetFileAttributesW(p.c_str(), FILE_ATTRIBUTE_NORMAL);
    return DeleteFileW(p.c_str()) != 0;
}
bool delete_tree(const wstr& dir) {
    if (!is_dir(dir)) return delete_file(dir);
    if (GetFileAttributesW(dir.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) return RemoveDirectoryW(no_slash(dir).c_str()) != 0;
    bool ok = true;
    for (auto& f : list_dir(dir, L"*", true, true)) ok = delete_tree(join(dir, f)) && ok;
    return RemoveDirectoryW(no_slash(dir).c_str()) && ok;
}
unsigned long long file_size(const wstr& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((unsigned long long)d.nFileSizeHigh << 32) | d.nFileSizeLow;
}
unsigned long long file_time(const wstr& p) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return 0;
    return ((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime;
}
bool is_readonly(const wstr& p) { DWORD a = GetFileAttributesW(p.c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_READONLY); }
bool set_readonly(const wstr& p, bool ro) {
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES) return false;
    a = ro ? (a | FILE_ATTRIBUTE_READONLY) : (a & ~FILE_ATTRIBUTE_READONLY);
    if (a == 0) a = FILE_ATTRIBUTE_NORMAL;
    return SetFileAttributesW(p.c_str(), a) != 0;
}
bool dir_writable(const wstr& dir) {
    wstr t = join(dir, fmt(L"surreal-write-test-%u.tmp", GetCurrentProcessId()));
    HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    CloseHandle(h);
    return true;
}
std::vector<wstr> list_dir(const wstr& dir, const wstr& pattern, bool dirs, bool files) {
    std::vector<wstr> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileExW(join(dir, pattern).c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        wstr n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        bool d = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if ((d && dirs) || (!d && files)) out.push_back(n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const wstr& a, const wstr& b) { return _wcsicmp(a.c_str(), b.c_str()) < 0; });
    return out;
}
unsigned long long now_ft() { FILETIME f; GetSystemTimeAsFileTime(&f); return ((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime; }
wstr now_stamp() { SYSTEMTIME t; GetLocalTime(&t); return fmt(L"%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond); }
wstr time_text(unsigned long long ft) {
    if (!ft) return L"never";
    FILETIME f = { (DWORD)ft, (DWORD)(ft >> 32) }, l; SYSTEMTIME t;
    FileTimeToLocalFileTime(&f, &l); FileTimeToSystemTime(&l, &t);
    static const wchar_t* M[] = { L"Jan", L"Feb", L"Mar", L"Apr", L"May", L"Jun", L"Jul", L"Aug", L"Sep", L"Oct", L"Nov", L"Dec" };
    return fmt(L"%d %s %02d:%02d", t.wDay, M[(t.wMonth + 11) % 12], t.wHour, t.wMinute);
}

wstr decode_text(const str& raw, int* enc) {
    if (raw.size() >= 2 && (unsigned char)raw[0] == 0xFF && (unsigned char)raw[1] == 0xFE) {
        if (enc) *enc = ENC_UTF16LE;
        return wstr((const wchar_t*)(raw.data() + 2), (raw.size() - 2) / 2);
    }
    if (raw.size() >= 3 && (unsigned char)raw[0] == 0xEF && (unsigned char)raw[1] == 0xBB && (unsigned char)raw[2] == 0xBF) {
        if (enc) *enc = ENC_UTF8BOM;
        return widen(raw.substr(3));
    }
    if (enc) *enc = ENC_UTF8;
    if (raw.empty() || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, raw.data(), (int)raw.size(), nullptr, 0)) return widen(raw);
    // Not valid UTF-8: an old file in the PC's own code page, unless that doesn't give the same bytes back.
    wstr w(raw.size(), 0);
    w.resize(MultiByteToWideChar(CP_ACP, 0, raw.data(), (int)raw.size(), &w[0], (int)w.size()));
    if (enc) *enc = ENC_ANSI;
    if (encode_text(w, ENC_ANSI) == raw) return w;
    if (enc) *enc = ENC_BYTES;
    w.clear();
    for (char c : raw) w += (wchar_t)(unsigned char)c;
    return w;
}
str encode_text(const wstr& text, int enc) {
    if (enc == ENC_UTF16LE) { str s("\xFF\xFE", 2); s.append((const char*)text.data(), text.size() * 2); return s; }
    if (enc == ENC_UTF8BOM) return str("\xEF\xBB\xBF") + narrow(text);
    if (enc == ENC_ANSI || enc == ENC_BYTES) {
        str s;
        for (wchar_t c : text) {
            char b[8]; int n = enc == ENC_BYTES && c < 0x100 ? 0 : WideCharToMultiByte(CP_ACP, 0, &c, 1, b, 8, nullptr, nullptr);
            if (n > 0) s.append(b, n); else s += (char)c;
        }
        return s;
    }
    return narrow(text);
}

// ---------------------------------------------------------------- system
wstr known_folder(const GUID& id) {
    PWSTR p = nullptr; wstr r;
    if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &p)) && p) r = p;
    if (p) CoTaskMemFree(p);
    return r;
}
wstr local_appdata() { return known_folder(FOLDERID_LocalAppData); }
wstr roaming_appdata() { return known_folder(FOLDERID_RoamingAppData); }
wstr documents_dir() { return known_folder(FOLDERID_Documents); }
wstr program_data() { wstr p = known_folder(FOLDERID_ProgramData); return p.empty() ? L"C:\\ProgramData" : p; }
wstr reg_str(HKEY root, const wstr& key, const wstr& name, bool wow64_32) {
    HKEY h; wstr r;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ | (wow64_32 ? KEY_WOW64_32KEY : 0), &h) != ERROR_SUCCESS) return r;
    wchar_t buf[2048]; DWORD sz = sizeof(buf), type = 0;
    if (RegQueryValueExW(h, name.empty() ? nullptr : name.c_str(), nullptr, &type, (BYTE*)buf, &sz) == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ))
        r.assign(buf, wcsnlen(buf, sz / 2));
    RegCloseKey(h);
    return r;
}
std::vector<wstr> reg_subkeys(HKEY root, const wstr& key, bool wow64_32) {
    std::vector<wstr> out; HKEY h;
    if (RegOpenKeyExW(root, key.c_str(), 0, KEY_READ | (wow64_32 ? KEY_WOW64_32KEY : 0), &h) != ERROR_SUCCESS) return out;
    wchar_t name[512];
    for (DWORD i = 0; ; ++i) { DWORD n = 512; if (RegEnumKeyExW(h, i, name, &n, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS) break; out.push_back(name); }
    RegCloseKey(h);
    return out;
}
static void exe_dir_anchor() {}
wstr exe_dir() {
    HMODULE m = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)(void*)&exe_dir_anchor, &m);
    wchar_t b[MAX_PATH * 2]; DWORD n = GetModuleFileNameW(m, b, MAX_PATH * 2);
    return with_slash(parent_of(wstr(b, n)));
}
wstr env(const wchar_t* name) { wchar_t b[4096]; DWORD n = GetEnvironmentVariableW(name, b, 4096); return n && n < 4096 ? wstr(b, n) : wstr(); }
static unsigned long long gpu_probe(wstr* name);
// Cached: availability checks call this for every row on every frame.
unsigned long long gpu_vram_mb(wstr* name) {
    static bool done = false; static unsigned long long mb = 0; static wstr nm;
    if (!done) { mb = gpu_probe(&nm); done = true; }
    if (name) *name = nm;
    return mb;
}
static unsigned long long gpu_probe(wstr* name) {
    // Tests: SURREAL_TEST_GPU="<MB>|<name>" stands in for the graphics card.
    wstr fake = env(L"SURREAL_TEST_GPU");
    if (!fake.empty()) { size_t b = fake.find(L'|'); if (name) *name = b == wstr::npos ? L"" : fake.substr(b + 1); return wcstoull(fake.c_str(), nullptr, 10); }
    // DXGI from System32 only, so a game folder's proxy dxgi.dll is never loaded.
    HMODULE m = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!m) return 0;
    typedef HRESULT(WINAPI * Create)(REFIID, void**);
    auto create = (Create)(void*)GetProcAddress(m, "CreateDXGIFactory1");
    unsigned long long best = 0;
    IDXGIFactory1* f = nullptr;
    if (create && SUCCEEDED(create(__uuidof(IDXGIFactory1), (void**)&f)) && f) {
        IDXGIAdapter1* a = nullptr;
        for (UINT i = 0; f->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; ++i) {
            DXGI_ADAPTER_DESC1 d; a->GetDesc1(&d);
            if (!(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.DedicatedVideoMemory / (1024 * 1024) > best) {
                best = d.DedicatedVideoMemory / (1024 * 1024);
                if (name) *name = d.Description;
            }
            a->Release();
        }
        f->Release();
    }
    return best;
}
wstr gpu_name() { wstr n; gpu_vram_mb(&n); return n; }
// Tests: SURREAL_TEST_PC="<memory in MB>|<cores>" stands in for this PC.
static bool test_pc(unsigned long long& mb, int& cores) {
    auto p = split(env(L"SURREAL_TEST_PC"), L'|');
    if (p.size() != 2) return false;
    mb = wcstoull(p[0].c_str(), nullptr, 10); cores = _wtoi(p[1].c_str());
    return true;
}
struct Pc { unsigned long long mb = 0; int cores = 0; };
static const Pc& this_pc() {
    static const Pc pc = [] {
        Pc p;
        if (test_pc(p.mb, p.cores)) return p;
        MEMORYSTATUSEX m = {}; m.dwLength = sizeof(m);
        ULONGLONG kb = 0;
        if (GetPhysicallyInstalledSystemMemory(&kb) && kb) p.mb = kb >> 10;   // with the part built-in graphics keep for themselves
        else if (GlobalMemoryStatusEx(&m)) p.mb = m.ullTotalPhys >> 20;
        DWORD n = 0;
        GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &n);
        std::vector<char> b(n);
        if (n && GetLogicalProcessorInformationEx(RelationProcessorCore, (SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)b.data(), &n))
            for (DWORD at = 0; at < n; at += ((SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*)(b.data() + at))->Size) ++p.cores;
        return p;
    }();
    return pc;
}
unsigned long long ram_mb() { return this_pc().mb; }
int cpu_cores() { return this_pc().cores; }
wstr file_version(const wstr& path) {
    DWORD h = 0, n = GetFileVersionInfoSizeW(path.c_str(), &h);
    if (!n) return wstr();
    std::vector<char> b(n); VS_FIXEDFILEINFO* fi = nullptr; UINT l = 0;
    if (!GetFileVersionInfoW(path.c_str(), 0, n, b.data()) || !VerQueryValueW(b.data(), L"\\", (void**)&fi, &l) || !fi) return wstr();
    return fmt(L"%d.%d.%d.%d", HIWORD(fi->dwFileVersionMS), LOWORD(fi->dwFileVersionMS), HIWORD(fi->dwFileVersionLS), LOWORD(fi->dwFileVersionLS));
}
bool ultrawide_display() {
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    return h > 0 && (double)w / h > 2.0;
}
bool copy_to_clipboard(HWND owner, const wstr& text) {
    if (!OpenClipboard(owner)) return false;
    EmptyClipboard();
    HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * 2);
    if (g) { memcpy(GlobalLock(g), text.c_str(), (text.size() + 1) * 2); GlobalUnlock(g); SetClipboardData(CF_UNICODETEXT, g); }
    CloseClipboard();
    return g != nullptr;
}

// Runs a program without a window and waits for it. out: what it wrote (UTF-8 or the system's code page).
int run_process(const wstr& exe, const wstr& args, const wstr& dir, wstr& out, DWORD timeout_ms) {
    SECURITY_ATTRIBUTES sa = { sizeof(sa), nullptr, TRUE };
    HANDLE rd = nullptr, wr = nullptr;
    if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
    SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);
    STARTUPINFOW si = { sizeof(si) };
    PROCESS_INFORMATION pi = {};
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    si.hStdOutput = wr; si.hStdError = wr; si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    wstr cmd = L"\"" + exe + L"\" " + args;
    BOOL ok = CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, TRUE, CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT, nullptr, dir.c_str(), &si, &pi);
    CloseHandle(wr);
    if (!ok) { CloseHandle(rd); return -1; }
    str raw; char buf[4096]; DWORD got;
    ULONGLONG t0 = GetTickCount64();
    for (bool ended = false;;) {   // never waits for output that doesn't come
        while (PeekNamedPipe(rd, nullptr, 0, nullptr, &got, nullptr) && got && ReadFile(rd, buf, sizeof(buf), &got, nullptr) && got) raw.append(buf, got);
        if (ended || GetTickCount64() - t0 >= timeout_ms) break;
        ended = WaitForSingleObject(pi.hProcess, 20) != WAIT_TIMEOUT;
    }
    CloseHandle(rd);
    for (auto& l : split_lines(raw)) out += (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, l.data(), (int)l.size(), nullptr, 0) || l.empty() ? widen(l) : wstr(l.begin(), l.end())) + L"\r\n";
    DWORD code = (DWORD)-1;
    if (WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT) { TerminateProcess(pi.hProcess, 1); WaitForSingleObject(pi.hProcess, 5000); }   // never leave it running
    else GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return (int)code;
}
bool unpack_zip(const wstr& zip, const wstr& to, wstr& output) {
    wstr sys = known_folder(FOLDERID_System), tar = sys + L"\\tar.exe";
    if (is_file(tar) && run_process(tar, L"-xf \"" + zip + L"\" -C \"" + no_slash(to) + L"\"", to, output, 120000) == 0) return true;
    // Older Windows without tar.exe: PowerShell's Expand-Archive, into an emptied folder. Quotes in the paths are doubled.
    delete_tree(no_slash(to)); mkdirs(to);
    auto q = [](const wstr& p) { wstr o; for (wchar_t c : p) { o += c; if (c == L'\'' || (c >= 0x2018 && c <= 0x201B)) o += c; } return o; };
    return run_process(sys + L"\\WindowsPowerShell\\v1.0\\powershell.exe", L"-NoProfile -NonInteractive -Command \"Expand-Archive -LiteralPath '" + q(zip)
                       + L"' -DestinationPath '" + q(no_slash(to)) + L"' -Force\"", to, output, 180000) == 0;
}
bool run_elevated(const wstr& exe, const wstr& args, const wstr& dir) {
    SHELLEXECUTEINFOW se = { sizeof(se) };
    se.fMask = SEE_MASK_NOASYNC;
    se.lpVerb = L"runas"; se.lpFile = exe.c_str(); se.lpParameters = args.c_str(); se.lpDirectory = dir.empty() ? nullptr : dir.c_str();
    se.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&se) != 0;
}
wstr system_exe(const wstr& name) {
    return known_folder(FOLDERID_System) + L"\\" + name;
}
bool open_shell(const wstr& target, const wstr& args) {
    return (INT_PTR)ShellExecuteW(nullptr, L"open", target.c_str(), args.empty() ? nullptr : args.c_str(), nullptr, SW_SHOWNORMAL) > 32;
}
bool open_text(const wstr& file) {
    wstr np = system_exe(L"notepad.exe");
    return is_file(np) ? open_shell(np, L"\"" + file + L"\"") : open_shell(file);   // it can be uninstalled
}
DWORD find_process(const wstr& exe_name) {
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (s == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe = { sizeof(pe) }; DWORD pid = 0;
    for (BOOL ok = Process32FirstW(s, &pe); ok; ok = Process32NextW(s, &pe))
        if (_wcsicmp(pe.szExeFile, exe_name.c_str()) == 0) { pid = pe.th32ProcessID; break; }
    CloseHandle(s);
    return pid;
}

// ---------------------------------------------------------------- hashing
static str hex_of(const unsigned char* d, size_t n) { static const char* H = "0123456789abcdef"; str s; for (size_t i = 0; i < n; ++i) { s += H[d[i] >> 4]; s += H[d[i] & 15]; } return s; }
str sha256_bytes(const str& data) {
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr; unsigned char out[32] = {};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) return str();
    BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0);
    BCryptHashData(h, (PUCHAR)data.data(), (ULONG)data.size(), 0);
    BCryptFinishHash(h, out, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(alg, 0);
    return hex_of(out, 32);
}
bool sha256_file(const wstr& p, str& hex) {
    HANDLE f = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    BCRYPT_ALG_HANDLE alg = nullptr; BCRYPT_HASH_HANDLE h = nullptr; unsigned char out[32] = {};
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) { CloseHandle(f); return false; }
    BCryptCreateHash(alg, &h, nullptr, 0, nullptr, 0, 0);
    std::vector<char> buf(1 << 20); DWORD got;
    while (ReadFile(f, buf.data(), (DWORD)buf.size(), &got, nullptr) && got) BCryptHashData(h, (PUCHAR)buf.data(), got, 0);
    BCryptFinishHash(h, out, 32, 0);
    BCryptDestroyHash(h); BCryptCloseAlgorithmProvider(alg, 0); CloseHandle(f);
    hex = hex_of(out, 32);
    return true;
}

// ---------------------------------------------------------------- HTTPS (WinHTTP, follows redirects)
volatile bool g_http_cancel = false;
int http_get(const wstr& url, str* body, const wstr& to_file, const std::function<void(unsigned long long, unsigned long long)>& progress) {
    HttpOpts o; o.timeouts = true; o.max_bytes = 200ull << 20;
    return http_request(url, o, body, to_file, progress);
}
int http_request(const wstr& url, const HttpOpts& o, str* body, const wstr& to_file, const std::function<void(unsigned long long, unsigned long long)>& progress) {
    URL_COMPONENTSW uc = { sizeof(uc) };
    wchar_t host[256] = {}, path[4096] = {};
    uc.lpszHostName = host; uc.dwHostNameLength = 255; uc.lpszUrlPath = path; uc.dwUrlPathLength = 4095;
    wchar_t extra[2048] = {}; uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 2047;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &uc)) return 0;
    HINTERNET s = WinHttpOpen(L"Surreal/" SURREAL_VERSION, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) s = WinHttpOpen(L"Surreal/" SURREAL_VERSION, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return 0;
    if (o.quick) WinHttpSetTimeouts(s, 5000, 5000, 8000, 8000);
    else if (o.timeouts) WinHttpSetTimeouts(s, 15000, 15000, 60000, 60000);
    int status = 0;
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", (wstr(path) + extra).c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                         uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : nullptr;
    if (r) {
        DWORD redir = o.follow ? WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP : WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &redir, sizeof(redir));
        wstr hdr = o.headers.empty() ? wstr(L"Accept: application/vnd.github+json, */*\r\n") : o.headers;
        if (WinHttpSendRequest(r, hdr.c_str(), (DWORD)-1, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
            DWORD st = 0, sz = sizeof(st);
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &st, &sz, nullptr);
            status = (int)st;
            if (o.location) {
                wchar_t loc[4096] = {}; DWORD lsz = sizeof(loc);
                if (WinHttpQueryHeaders(r, WINHTTP_QUERY_LOCATION, nullptr, loc, &lsz, nullptr)) *o.location = loc;
            }
            unsigned long long total = 0; wchar_t len[64]; DWORD ls = sizeof(len);
            if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, nullptr, len, &ls, nullptr)) total = _wcstoui64(len, nullptr, 10);
            HANDLE f = INVALID_HANDLE_VALUE;
            if (!to_file.empty() && status == 200) {
                mkdirs(parent_of(to_file));
                f = CreateFileW((to_file + L".part").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
            }
            unsigned long long done = 0; std::vector<char> buf(1 << 16); bool ok = true;
            if (o.max_bytes && total > o.max_bytes) ok = false;
            for (; ok;) {
                DWORD avail = 0, got = 0;
                if (g_http_cancel) { ok = false; break; }
                if (!WinHttpQueryDataAvailable(r, &avail)) { ok = false; break; }
                if (!avail) break;
                if (avail > buf.size()) avail = (DWORD)buf.size();
                if (!WinHttpReadData(r, buf.data(), avail, &got) || !got) { ok = got == 0; break; }
                done += got;
                if (o.max_bytes && done > o.max_bytes) { ok = false; break; }   // larger than it can be: refuse
                if (f != INVALID_HANDLE_VALUE) { DWORD w = 0; if (!WriteFile(f, buf.data(), got, &w, nullptr) || w != got) { ok = false; break; } }
                else if (body) body->append(buf.data(), got);
                if (progress) progress(done, total);
            }
            if (f != INVALID_HANDLE_VALUE) {
                CloseHandle(f);
                if (ok && (!total || done == total)) { DeleteFileW(to_file.c_str()); MoveFileW((to_file + L".part").c_str(), to_file.c_str()); }
                else { DeleteFileW((to_file + L".part").c_str()); status = 0; }
            } else if (!ok) { status = 0; if (body) body->clear(); }
        }
        WinHttpCloseHandle(r);
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return status;
}

// ---------------------------------------------------------------- JSON (enough for store manifests and GitHub's API)
static const Json kNull;
const Json& Json::operator[](const char* k) const { if (type == OBJ) for (auto& p : o) if (p.first == k) return p.second; return kNull; }
str Json::text(const char* k) const { const Json& j = (*this)[k]; return j.type == STR ? j.s : j.type == NUM ? fmta("%.0f", j.n) : str(); }
namespace {
struct JP {
    const char* p; const char* e;
    void ws() { while (p < e && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) ++p; }
    bool lit(const char* s) { size_t n = strlen(s); if ((size_t)(e - p) >= n && !strncmp(p, s, n)) { p += n; return true; } return false; }
    bool string(str& out) {
        if (p >= e || *p != '"') return false;
        ++p;
        while (p < e && *p != '"') {
            if (*p == '\\' && p + 1 < e) {
                ++p;
                switch (*p) {
                case 'n': out += '\n'; break; case 't': out += '\t'; break; case 'r': out += '\r'; break;
                case 'b': out += '\b'; break; case 'f': out += '\f'; break;
                case 'u': {
                    if (e - p < 5) return false;
                    unsigned cp = (unsigned)strtoul(str(p + 1, 4).c_str(), nullptr, 16); p += 4;
                    if (cp >= 0xD800 && cp < 0xDC00 && e - p > 6 && p[1] == '\\' && p[2] == 'u') {
                        unsigned lo = (unsigned)strtoul(str(p + 3, 4).c_str(), nullptr, 16);
                        if (lo >= 0xDC00 && lo < 0xE000) { cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00); p += 6; }
                    }
                    wchar_t w[3] = {}; if (cp >= 0x10000) { w[0] = (wchar_t)(0xD800 + ((cp - 0x10000) >> 10)); w[1] = (wchar_t)(0xDC00 + ((cp - 0x10000) & 0x3FF)); } else w[0] = (wchar_t)cp;
                    out += narrow(w);
                    break;
                }
                default: out += *p;
                }
                ++p;
            } else out += *p++;
        }
        if (p >= e) return false;
        ++p;
        return true;
    }
    bool value(Json& j, int depth) {
        if (depth > 64) return false;
        ws();
        if (p >= e) return false;
        if (*p == '{') {
            j.type = Json::OBJ; ++p; ws();
            if (p < e && *p == '}') { ++p; return true; }
            for (;;) {
                ws(); str k; if (!string(k)) return false;
                ws(); if (p >= e || *p != ':') return false; ++p;
                Json v; if (!value(v, depth + 1)) return false;
                j.o.emplace_back(k, std::move(v));
                ws(); if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == '}') { ++p; return true; }
                return false;
            }
        }
        if (*p == '[') {
            j.type = Json::ARR; ++p; ws();
            if (p < e && *p == ']') { ++p; return true; }
            for (;;) {
                Json v; if (!value(v, depth + 1)) return false;
                j.a.push_back(std::move(v));
                ws(); if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == ']') { ++p; return true; }
                return false;
            }
        }
        if (*p == '"') { j.type = Json::STR; return string(j.s); }
        if (lit("true")) { j.type = Json::BOOL; j.b = true; return true; }
        if (lit("false")) { j.type = Json::BOOL; j.b = false; return true; }
        if (lit("null")) { j.type = Json::NUL; return true; }
        char* end = nullptr; j.n = strtod(p, &end);
        if (end == p) return false;
        j.type = Json::NUM; p = end;
        return true;
    }
};
}
bool json_parse(const str& text, Json& out) {
    JP jp{ text.data(), text.data() + text.size() };
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF) jp.p += 3;
    return jp.value(out, 0);
}

// ---------------------------------------------------------------- logging and settings files
void log_line(const wstr& line) {
    if (g_data_dir.empty()) return;
    wstr p = g_data_dir + L"Logs\\surreal.log";
    mkdirs(parent_of(p));
    if (file_size(p) > 2 * 1024 * 1024) { DeleteFileW((p + L".old").c_str()); MoveFileW(p.c_str(), (p + L".old").c_str()); }
    HANDLE h = CreateFileW(p.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    str s = narrow(now_stamp() + L"  " + line + L"\r\n"); DWORD w;
    WriteFile(h, s.data(), (DWORD)s.size(), &w, nullptr);
    CloseHandle(h);
}
wstr app_ini() { return g_data_dir + L"Surreal.ini"; }
wstr ini_read(const wstr& file, const wstr& sec, const wstr& key, const wstr& def) {
    std::vector<wchar_t> b(32768);
    DWORD n = GetPrivateProfileStringW(sec.c_str(), key.c_str(), def.c_str(), b.data(), (DWORD)b.size(), file.c_str());
    return wstr(b.data(), n);
}
bool ini_write(const wstr& file, const wstr& sec, const wstr& key, const wstr* value) {
    mkdirs(parent_of(file));
    if (!is_file(file)) write_file(file, str("\xFF\xFE", 2));   // UTF-16 so the profile API keeps any characters
    return WritePrivateProfileStringW(sec.c_str(), key.c_str(), value ? value->c_str() : nullptr, file.c_str()) != 0;
}
bool ini_write_section(const wstr& file, const wstr& sec, const std::vector<std::pair<wstr, wstr>>& kv) {
    mkdirs(parent_of(file));
    if (!is_file(file)) write_file(file, str("\xFF\xFE", 2));
    wstr all;   // "key=value" strings, each ended by a NUL, and one more NUL at the end
    for (auto& [k, v] : kv) { all += k + L"=" + v; all.push_back(0); }
    all.push_back(0);
    return WritePrivateProfileSectionW(sec.c_str(), all.c_str(), file.c_str()) != 0;
}
std::vector<wstr> ini_keys(const wstr& file, const wstr& sec) {
    std::vector<wchar_t> b(65536);
    DWORD n = GetPrivateProfileStringW(sec.c_str(), nullptr, L"", b.data(), (DWORD)b.size(), file.c_str());
    std::vector<wstr> out;
    for (DWORD i = 0; i < n; ) { wstr k(&b[i]); if (k.empty()) break; out.push_back(k); i += (DWORD)k.size() + 1; }
    return out;
}
