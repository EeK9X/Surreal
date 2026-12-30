// Surreal: shared declarations (utilities, game model, catalog, apply engine, Live mode, tools).
#pragma once
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <knownfolders.h>
#include <cmath>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <functional>
#include <memory>
#include <cstdint>

#include "version.h"

typedef std::wstring wstr;
typedef std::string str;

// ---------------------------------------------------------------- strings
wstr widen(const str& s);
str narrow(const wstr& w);
wstr fmt(const wchar_t* f, ...);
str fmta(const char* f, ...);
wstr lower(wstr s);
str lowera(str s);
wstr trim(const wstr& s);
str trima(const str& s);
bool ieq(const wstr& a, const wstr& b);
bool starts_with_i(const wstr& s, const wstr& p);
bool ends_with_i(const wstr& s, const wstr& p);
bool contains_i(const wstr& hay, const wstr& needle);
std::vector<wstr> split(const wstr& s, wchar_t sep);
std::vector<str> split_lines(const str& s);
wstr replace_all(wstr s, const wstr& a, const wstr& b);
bool wild(const wchar_t* pat, const wchar_t* s);   // case-insensitive * and ?
double to_num(const wstr& s, bool* ok = nullptr);

// ---------------------------------------------------------------- files and paths
bool exists(const wstr& p);
bool is_dir(const wstr& p);
bool is_file(const wstr& p);
wstr with_slash(wstr p);
wstr no_slash(wstr p);
wstr parent_of(const wstr& p);
wstr file_part(const wstr& p);
wstr full_path(const wstr& p);
wstr join(const wstr& a, const wstr& b);
bool mkdirs(const wstr& dir);
bool read_file(const wstr& p, str& out);
bool write_file(const wstr& p, const str& data);          // atomic: temp file then replace; keeps read-only state off
bool copy_file(const wstr& src, const wstr& dst);
bool delete_file(const wstr& p);                          // clears read-only first
bool delete_tree(const wstr& dir);                        // a link goes, never what it points to
unsigned long long file_size(const wstr& p);
unsigned long long file_time(const wstr& p);              // last write, FILETIME as 64-bit (0 if missing)
bool is_readonly(const wstr& p);
bool set_readonly(const wstr& p, bool ro);
bool dir_writable(const wstr& dir);
std::vector<wstr> list_dir(const wstr& dir, const wstr& pattern = L"*", bool dirs = false, bool files = true);
wstr now_stamp();                                         // 2026-11-21 22:14
wstr time_text(unsigned long long ft);                    // file time to local "21 Nov 22:14"
unsigned long long now_ft();

// Text with its original encoding kept for writing back.
enum { ENC_UTF8, ENC_UTF8BOM, ENC_UTF16LE, ENC_ANSI, ENC_BYTES };   // ANSI: old files in the PC's own code page; BYTES: in neither, one character per byte
wstr decode_text(const str& raw, int* enc);
str encode_text(const wstr& text, int enc);

// ---------------------------------------------------------------- system
wstr known_folder(const GUID& id);
wstr local_appdata();
wstr roaming_appdata();
wstr documents_dir();
wstr program_data();
wstr reg_str(HKEY root, const wstr& key, const wstr& name, bool wow64_32 = false);
std::vector<wstr> reg_subkeys(HKEY root, const wstr& key, bool wow64_32 = false);
wstr exe_dir();                                           // Surreal's own folder (from the module path)
wstr env(const wchar_t* name);
unsigned long long gpu_vram_mb(wstr* name);
unsigned long long ram_mb();                              // installed memory, 0 if unknown
int cpu_cores();                                          // physical cores, 0 if unknown
wstr gpu_name();                                          // the main graphics card ("NVIDIA GeForce RTX 4090"), cached
wstr file_version(const wstr& path);                      // "310.2.1.0", empty if none
bool ultrawide_display();
bool copy_to_clipboard(HWND owner, const wstr& text);

bool unpack_zip(const wstr& zip, const wstr& to, wstr& output);   // into an empty folder, with Windows' own tools; output: what they said
bool run_elevated(const wstr& exe, const wstr& args, const wstr& dir);   // false: declined or failed
wstr system_exe(const wstr& name);   // full path of a program that comes with Windows, so a file with its name elsewhere is never run
bool open_text(const wstr& file);    // in Notepad
bool open_shell(const wstr& target, const wstr& args = L"");
DWORD find_process(const wstr& exe_name);                 // first pid with this image name, 0 if none

// ---------------------------------------------------------------- hashing, http, json
bool sha256_file(const wstr& p, str& hex);
str sha256_bytes(const str& data);
// HTTPS GET. Returns HTTP status (0 on network error). to_file: stream to that path instead of body.
extern volatile bool g_http_cancel;   // set to stop a download in progress
int http_get(const wstr& url, str* body, const wstr& to_file = L"", const std::function<void(unsigned long long, unsigned long long)>& progress = nullptr);
struct HttpOpts {
    wstr headers;              // extra request headers ("Name: value\r\n" each); empty: GitHub's Accept header
    bool follow = true;        // follow redirects (false: the caller follows them itself)
    bool timeouts = false;     // 15 s to connect, 60 s to read
    bool quick = false;        // 5 s to connect, 8 s to read: for what nobody is waiting for
    wstr* location = nullptr;  // gets the Location header of a redirect
    unsigned long long max_bytes = 0;   // refuse a response larger than this (0: no limit)
};
int http_request(const wstr& url, const HttpOpts& o, str* body, const wstr& to_file = L"", const std::function<void(unsigned long long, unsigned long long)>& progress = nullptr);

struct Json {
    enum Type { NUL, BOOL, NUM, STR, ARR, OBJ } type = NUL;
    bool b = false; double n = 0; str s;
    std::vector<Json> a;
    std::vector<std::pair<str, Json>> o;
    const Json& operator[](const char* k) const;
    str text(const char* k) const;          // string member or ""
};
bool json_parse(const str& text, Json& out);

// ---------------------------------------------------------------- logging and app data
extern wstr g_app_dir;      // folder of Surreal.exe
extern wstr g_data_dir;     // <app>\Data\ (portable) — the only place Surreal keeps its own files
void log_line(const wstr& line);
int run_process(const wstr& exe, const wstr& args, const wstr& dir, wstr& out, DWORD timeout_ms);   // without a window, waits for it; its exit code, -1 if it didn't start
wstr app_ini();             // Data\Surreal.ini
wstr ini_read(const wstr& file, const wstr& sec, const wstr& key, const wstr& def = L"");
bool ini_write(const wstr& file, const wstr& sec, const wstr& key, const wstr* value);   // value null deletes
bool ini_write_section(const wstr& file, const wstr& sec, const std::vector<std::pair<wstr, wstr>>& kv);   // the whole section in one write
std::vector<wstr> ini_keys(const wstr& file, const wstr& sec);
