/* Host OS layer (see platform.h). */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "platform.h"

long plat_gmtoff(time_t t) {
#ifdef _WIN32
    struct tm lt, g;
    localtime_s(&lt, &t);
    gmtime_s(&g, &t);
    g.tm_isdst = lt.tm_isdst;   /* mktime reads `g` as local time: the difference is the offset */
    return (long)(t - mktime(&g));
#else
    struct tm lt;
    localtime_r(&t, &lt);
    return lt.tm_gmtoff;
#endif
}

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

const char *plat_data_dir(void) {
    static char dir[MAX_PATH + 32];
    if (!dir[0]) {
        const char *a = getenv("APPDATA");
        snprintf(dir, sizeof dir, "%s/mss-recomp", a ? a : ".");
        for (char *p = dir; *p; p++) if (*p == '\\') *p = '/';
    }
    return dir;
}

int plat_has_display(void) { return 1; }

const char *plat_exe_dir(void) {
    static char dir[MAX_PATH];
    if (!dir[0]) {
        DWORD n = GetModuleFileNameA(NULL, dir, sizeof dir);
        if (!n || n == sizeof dir) { strcpy(dir, "."); return dir; }
        for (char *p = dir; *p; p++) if (*p == '\\') *p = '/';
        char *s = strrchr(dir, '/');
        if (s) *s = 0;
    }
    return dir;
}

static char dl_err[256];
void *plat_dlopen(const char *name) {
    HMODULE h = LoadLibraryA(name);
    if (!h) snprintf(dl_err, sizeof dl_err, "%s: cannot load (error %lu)", name, GetLastError());
    return (void *)h;
}
void *plat_dlsym(void *lib, const char *sym) { return (void *)GetProcAddress((HMODULE)lib, sym); }
const char *plat_dlerror(void) { return dl_err; }

int plat_rename(const char *from, const char *to) {
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

intptr_t plat_open_ro(const char *path) {
    HANDLE h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    return h == INVALID_HANDLE_VALUE ? -1 : (intptr_t)h;
}
long long plat_pread(intptr_t fd, void *buf, size_t n, unsigned long long off) {
    OVERLAPPED ov = {0};
    ov.Offset = (DWORD)off;
    ov.OffsetHigh = (DWORD)(off >> 32);
    DWORD got = 0;
    if (!ReadFile((HANDLE)fd, buf, (DWORD)n, &got, &ov)) return GetLastError() == ERROR_HANDLE_EOF ? 0 : -1;
    return got;
}

#else
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

const char *plat_data_dir(void) {
    static char dir[512];
    if (!dir[0]) snprintf(dir, sizeof dir, "%s/.local/share/mss-recomp", getenv("HOME") ? getenv("HOME") : ".");
    return dir;
}
int plat_has_display(void) { return getenv("DISPLAY") || getenv("WAYLAND_DISPLAY"); }
const char *plat_exe_dir(void) {
    static char dir[4096];
    if (!dir[0]) {
        ssize_t n = readlink("/proc/self/exe", dir, sizeof dir - 1);
        if (n <= 0) { strcpy(dir, "."); return dir; }
        dir[n] = 0;
        char *s = strrchr(dir, '/');
        if (s) *s = 0;
    }
    return dir;
}
void *plat_dlopen(const char *name) { return dlopen(name, RTLD_NOW | RTLD_LOCAL); }
void *plat_dlsym(void *lib, const char *sym) { return dlsym(lib, sym); }
const char *plat_dlerror(void) { return dlerror(); }

int plat_rename(const char *from, const char *to) { return rename(from, to); }
intptr_t plat_open_ro(const char *path) { return open(path, O_RDONLY | O_CLOEXEC); }
long long plat_pread(intptr_t fd, void *buf, size_t n, unsigned long long off) {
    for (;;) {   /* signals (profiler, timers) can interrupt a read */
        ssize_t k = pread((int)fd, buf, n, (off_t)off);
        if (k < 0 && errno == EINTR) continue;
        return k;
    }
}
#endif
