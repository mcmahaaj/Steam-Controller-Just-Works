/* Automatic updates from GitHub releases.
 *
 * A few times a day: ask GitHub for the latest release. If it's newer than us,
 * download SCJustWorks.exe (and SDL3.dll if the release has it) together with
 * their .sha256 files, check the hashes, then swap the files in place. Windows
 * lets you rename a running exe/dll, so: current -> .old, new -> current, then
 * the app restarts itself. No admin rights needed because the app lives in the
 * user's own folder.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include "updater.h"
#include "version.h"

void applog(const char *fmt, ...);

#define CHECK_FIRST_DELAY_MS   (45 * 1000)
#define CHECK_INTERVAL_MS      (6 * 60 * 60 * 1000)
#define MAX_DOWNLOAD           (16 * 1024 * 1024)

static HWND    g_notify;
static HANDLE  g_wake;
static wchar_t g_status[96] = L"Updates install automatically";
static wchar_t g_new_version[32];
static volatile LONG g_ready;
static volatile LONG g_phase = UPD_IDLE;
static volatile LONG g_progress;          /* 0..100 while downloading */
static volatile LONG g_track;             /* 1 while the big file downloads, for progress */

UpdPhase updater_phase(void) { return (UpdPhase)g_phase; }
int updater_progress(void) { return (int)g_progress; }
static void set_phase(UpdPhase p) { InterlockedExchange(&g_phase, p); }     /* an update is installed and waiting for a restart */

bool updater_update_ready(void) { return g_ready != 0; }

const wchar_t *updater_status(void) { return g_status; }

static void set_status(const wchar_t *fmt, const wchar_t *arg)
{
    swprintf(g_status, 96, fmt, arg ? arg : L"");
}

/* ------------------------------------------------------------- HTTP */

typedef struct { char *data; DWORD len; } Buf;

static bool http_get(const wchar_t *url, Buf *out)
{
    out->data = NULL; out->len = 0;
    URL_COMPONENTS uc;
    wchar_t host[256], path[2048];
    ZeroMemory(&uc, sizeof(uc));
    uc.dwStructSize = sizeof(uc);
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = path;  uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(url, 0, 0, &uc) || uc.nScheme != INTERNET_SCHEME_HTTPS) return false;

    bool ok = false;
    HINTERNET s = WinHttpOpen(L"SCJustWorks-updater/" APP_VERSION_STR_W, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                              WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 15000, 15000, 30000, 60000);
    HINTERNET c = WinHttpConnect(s, host, uc.nPort, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE) : NULL;
    if (r) {
        DWORD policy = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
        WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
        const wchar_t *hdr = L"Accept: application/vnd.github+json, application/octet-stream\r\n";
        if (WinHttpSendRequest(r, hdr, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
            WinHttpReceiveResponse(r, NULL)) {
            DWORD code = 0, sz = sizeof(code);
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, NULL, &code, &sz, NULL);
            if (code == 200) {
                DWORD total = 0, tsz = sizeof(total);
                if (!WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, NULL, &total, &tsz, NULL)) total = 0;
                DWORD cap = 64 * 1024;
                out->data = (char *)malloc(cap + 1);
                ok = out->data != NULL;
                while (ok) {
                    DWORD avail = 0, got = 0;
                    if (!WinHttpQueryDataAvailable(r, &avail)) { ok = false; break; }
                    if (avail == 0) break;
                    if (out->len + avail > MAX_DOWNLOAD) { ok = false; break; }
                    if (out->len + avail > cap) {
                        while (out->len + avail > cap) cap *= 2;
                        char *n = (char *)realloc(out->data, cap + 1);
                        if (!n) { ok = false; break; }
                        out->data = n;
                    }
                    if (!WinHttpReadData(r, out->data + out->len, avail, &got)) { ok = false; break; }
                    out->len += got;
                    if (g_track && total) InterlockedExchange(&g_progress, (LONG)((ULONGLONG)out->len * 100 / total));
                }
                if (ok) out->data[out->len] = 0;
            } else {
                applog("Update check: HTTP %lu for %ls", code, url);
            }
        }
        WinHttpCloseHandle(r);
    }
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    if (!ok) { free(out->data); out->data = NULL; out->len = 0; }
    return ok;
}

/* ------------------------------------------------------------- tiny JSON helpers */

static bool json_string_after(const char *from, const char *key, char *out, size_t n)
{
    char pat[64];
    snprintf(pat, sizeof(pat), "\"%s\"", key);
    const char *p = strstr(from, pat);
    if (!p) return false;
    p += strlen(pat);
    while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    if (*p != '"') return false;
    p++;
    size_t i = 0;
    while (*p && *p != '"' && i + 1 < n) out[i++] = *p++;
    out[i] = 0;
    return *p == '"';
}

/* Finds the browser_download_url of the asset whose URL ends in "/<name>". */
static bool find_asset(const char *json, const char *name, wchar_t *url, size_t n)
{
    const char *p = json;
    char tmp[1024];
    size_t nl = strlen(name);
    while ((p = strstr(p, "\"browser_download_url\"")) != NULL) {
        if (json_string_after(p, "browser_download_url", tmp, sizeof(tmp))) {
            size_t tl = strlen(tmp);
            if (tl > nl && tmp[tl - nl - 1] == '/' && strcmp(tmp + tl - nl, name) == 0) {
                MultiByteToWideChar(CP_UTF8, 0, tmp, -1, url, (int)n);
                return true;
            }
        }
        p += 20;
    }
    return false;
}

static bool parse_version(const char *s, int v[3])
{
    if (*s == 'v' || *s == 'V') s++;
    return sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]) == 3;
}

static int cmp_version(const int a[3], const int b[3])
{
    for (int i = 0; i < 3; i++) if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    return 0;
}

/* ------------------------------------------------------------- hashing */

static bool sha256_hex(const Buf *b, char hex[65])
{
    BCRYPT_ALG_HANDLE alg = NULL;
    BCRYPT_HASH_HANDLE h = NULL;
    UCHAR digest[32];
    bool ok = false;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) == 0 &&
        BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) == 0 &&
        BCryptHashData(h, (PUCHAR)b->data, b->len, 0) == 0 &&
        BCryptFinishHash(h, digest, sizeof(digest), 0) == 0) {
        for (int i = 0; i < 32; i++) sprintf(hex + i * 2, "%02x", digest[i]);
        ok = true;
    }
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    return ok;
}

static bool hash_matches(const Buf *file, const Buf *sumfile)
{
    char want[65] = { 0 }, got[65];
    int j = 0;
    for (DWORD i = 0; i < sumfile->len && j < 64; i++) {
        char ch = sumfile->data[i];
        if ((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f')) want[j++] = ch;
        else if (ch >= 'A' && ch <= 'F') want[j++] = (char)(ch - 'A' + 'a');
        else if (j > 0) break;    /* stop at the end of the first hex run */
    }
    if (j != 64) return false;
    return sha256_hex(file, got) && strcmp(want, got) == 0;
}

/* ------------------------------------------------------------- install */

static bool write_file(const wchar_t *path, const Buf *b)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    bool ok = WriteFile(f, b->data, b->len, &w, NULL) && w == b->len && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) DeleteFileW(path);
    return ok;
}

static void exe_dir(wchar_t *dir)
{
    GetModuleFileNameW(NULL, dir, MAX_PATH);
    wchar_t *s = wcsrchr(dir, L'\\');
    if (s) *s = 0;
}

/* Deletes every leftover "*.old" file from earlier updates. One that's still in use
   (the old copy of a running dll) just stays until the next start. */
void updater_cleanup_old_files(void)
{
    wchar_t dir[MAX_PATH], pat[MAX_PATH], p[MAX_PATH];
    exe_dir(dir);
    swprintf(pat, MAX_PATH, L"%ls\\*.old", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        swprintf(p, MAX_PATH, L"%ls\\%ls", dir, fd.cFileName);
        DeleteFileW(p);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static bool read_file(const wchar_t *path, Buf *out)
{
    out->data = NULL; out->len = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz;
    bool ok = GetFileSizeEx(f, &sz) && sz.QuadPart <= MAX_DOWNLOAD;
    if (ok) {
        out->len = (DWORD)sz.QuadPart;
        out->data = (char *)malloc(out->len + 1);
        DWORD got = 0;
        ok = out->data && ReadFile(f, out->data, out->len, &got, NULL) && got == out->len;
    }
    CloseHandle(f);
    if (!ok) { free(out->data); out->data = NULL; out->len = 0; }
    return ok;
}

/* True if the file on disk already has exactly these bytes (e.g. SDL3.dll didn't change). */
static bool already_current(const wchar_t *name, const Buf *want)
{
    wchar_t dir[MAX_PATH], cur[MAX_PATH];
    exe_dir(dir);
    swprintf(cur, MAX_PATH, L"%ls\\%ls", dir, name);
    Buf have;
    if (!read_file(cur, &have)) return false;
    bool same = have.len == want->len && memcmp(have.data, want->data, have.len) == 0;
    free(have.data);
    return same;
}

/* Stage every file as .new first, then swap them all; roll back on any failure.
   Each swap moves the current file to a fresh, uniquely named .old file, so an
   old copy that's still loaded (and can't be deleted) never blocks an update. */
static bool swap_in(const wchar_t **names, Buf *files, int count)
{
    wchar_t dir[MAX_PATH], cur[MAX_PATH], nw[MAX_PATH];
    wchar_t old[2][MAX_PATH];
    bool had[2] = { false, false };
    exe_dir(dir);
    for (int i = 0; i < count; i++) {
        swprintf(nw, MAX_PATH, L"%ls\\%ls.new", dir, names[i]);
        if (!write_file(nw, &files[i])) {
            applog("Update: can't write %ls (error %lu)", nw, GetLastError());
            for (int k = 0; k < i; k++) { swprintf(nw, MAX_PATH, L"%ls\\%ls.new", dir, names[k]); DeleteFileW(nw); }
            return false;
        }
    }
    DWORD stamp = GetTickCount();
    int done = 0;
    DWORD err = 0;
    for (; done < count; done++) {
        swprintf(cur, MAX_PATH, L"%ls\\%ls", dir, names[done]);
        swprintf(nw, MAX_PATH, L"%ls\\%ls.new", dir, names[done]);
        swprintf(old[done], MAX_PATH, L"%ls\\%ls.%lu.old", dir, names[done], stamp);
        had[done] = GetFileAttributesW(cur) != INVALID_FILE_ATTRIBUTES;
        if (had[done] && !MoveFileExW(cur, old[done], 0)) { err = GetLastError(); break; }
        if (!MoveFileExW(nw, cur, MOVEFILE_REPLACE_EXISTING)) {
            err = GetLastError();
            if (had[done]) MoveFileExW(old[done], cur, MOVEFILE_REPLACE_EXISTING);
            break;
        }
    }
    if (done == count) {
        /* Antivirus can quarantine a freshly written exe a moment later. Make sure the new
           files are still there before we commit to restarting; otherwise put the old ones back. */
        Sleep(3000);
        bool all_there = true;
        for (int k = 0; k < count; k++) {
            swprintf(cur, MAX_PATH, L"%ls\\%ls", dir, names[k]);
            HANDLE f = CreateFileW(cur, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
            if (f == INVALID_HANDLE_VALUE) { all_there = false; break; }
            LARGE_INTEGER sz; GetFileSizeEx(f, &sz); CloseHandle(f);
            if ((DWORD)sz.QuadPart != files[k].len) { all_there = false; break; }
        }
        if (all_there) return true;
        applog("Update: new files vanished after install (antivirus?), restoring the old version");
        done = count;
    } else {
        applog("Update: swap failed at %ls (error %lu), rolling back", names[done], err);
    }
    /* undo only what this attempt actually moved */
    for (int k = 0; k < done; k++) {
        swprintf(cur, MAX_PATH, L"%ls\\%ls", dir, names[k]);
        if (had[k]) MoveFileExW(old[k], cur, MOVEFILE_REPLACE_EXISTING);
    }
    for (int k = 0; k < count; k++) { swprintf(nw, MAX_PATH, L"%ls\\%ls.new", dir, names[k]); DeleteFileW(nw); }
    return false;
}

/* ------------------------------------------------------------- the check */

static void check_once(void)
{
    static const int mine[3] = { APP_VERSION_MAJOR, APP_VERSION_MINOR, APP_VERSION_PATCH };
    if (g_ready) {   /* already installed; nothing to do until the app restarts */
        set_status(L"Update %ls ready: installs when you're not playing", g_new_version);
        set_phase(UPD_READY);
        return;
    }
    Buf rel;
    if (!http_get(L"https://api.github.com/repos/" UPDATE_OWNER L"/" UPDATE_REPO L"/releases/latest", &rel)) {
        set_status(L"Couldn't reach GitHub. Check your internet, it will retry", NULL);
        set_phase(UPD_FAILED);
        return;
    }
    char tag[64];
    int theirs[3];
    if (!json_string_after(rel.data, "tag_name", tag, sizeof(tag)) || !parse_version(tag, theirs)) {
        free(rel.data);
        set_status(L"No releases found yet", NULL);
        set_phase(UPD_UPTODATE);
        return;
    }
    wchar_t wtag[64];
    MultiByteToWideChar(CP_UTF8, 0, tag[0] == 'v' || tag[0] == 'V' ? tag + 1 : tag, -1, wtag, 64);
    if (cmp_version(theirs, mine) <= 0) {
        free(rel.data);
        set_status(L"You're up to date (version %ls)", L"" APP_VERSION_STR_W);
        set_phase(UPD_UPTODATE);
        return;
    }
    applog("Update: %s is available (we are %s)", tag, APP_VERSION_STR);

    static const wchar_t *all_names[] = { L"SCJustWorks.exe", L"SDL3.dll" };
    static const char *all_assets[] = { "SCJustWorks.exe", "SDL3.dll" };
    const wchar_t *names[2];
    Buf files[2];
    int count = 0;
    bool ok = true;
    for (int i = 0; i < 2 && ok; i++) {
        wchar_t url[1024], sumurl[1024];
        char sumname[64];
        snprintf(sumname, sizeof(sumname), "%s.sha256", all_assets[i]);
        if (!find_asset(rel.data, all_assets[i], url, 1024)) {
            if (i == 0) ok = false;         /* the exe is required, the dll is optional */
            continue;
        }
        if (!find_asset(rel.data, sumname, sumurl, 1024)) { ok = false; break; }   /* never install unverified */
        Buf f, sum;
        set_status(L"Downloading version %ls...", wtag);
        InterlockedExchange(&g_progress, 0);
        set_phase(UPD_DOWNLOADING);
        InterlockedExchange(&g_track, 1);
        bool got = http_get(url, &f);
        InterlockedExchange(&g_track, 0);
        if (!got) { ok = false; break; }
        if (!http_get(sumurl, &sum)) { free(f.data); ok = false; break; }
        bool match = hash_matches(&f, &sum);
        free(sum.data);
        if (!match) {
            applog("Update: checksum mismatch for %s, ignoring this release", all_assets[i]);
            free(f.data); ok = false; break;
        }
        if (already_current(all_names[i], &f)) { free(f.data); continue; }   /* unchanged file */
        names[count] = all_names[i];
        files[count] = f;
        count++;
    }
    free(rel.data);

    if (ok) { set_status(L"Installing version %ls...", wtag); set_phase(UPD_INSTALLING); }
    if (ok && (count == 0 || swap_in(names, files, count))) {
        wcsncpy(g_new_version, wtag, 31);
        InterlockedExchange(&g_ready, 1);
        applog("Update: installed %ls, will restart when the controller is idle", wtag);
        set_status(L"Update %ls ready: installs when you're not playing", wtag);
        set_phase(UPD_READY);
        PostMessageW(g_notify, WM_APP_UPDATE_READY, (WPARAM)g_new_version, 0);
    } else {
        set_status(L"Version %ls found but couldn't install. It will retry", wtag);
        set_phase(UPD_FAILED);
    }
    for (int i = 0; i < count; i++) free(files[i].data);
}

static DWORD WINAPI worker(LPVOID arg)
{
    (void)arg;
    DWORD wait = CHECK_FIRST_DELAY_MS;
    for (;;) {
        WaitForSingleObject(g_wake, wait);
        if (!g_ready) { set_status(L"Checking for updates...", NULL); set_phase(UPD_CHECKING); }
        check_once();
        wait = CHECK_INTERVAL_MS;
    }
    return 0;
}

void updater_start(HWND notify)
{
    g_notify = notify;
    g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    HANDLE t = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (t) CloseHandle(t);
}

void updater_check_now(void)
{
    if (g_wake) SetEvent(g_wake);
}
