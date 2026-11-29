/* Texture packs: replace any of the game's textures with your own pictures, and dump the game's
 * textures to start from.
 *
 * Names follow Dolphin's custom-texture scheme, so packs and dumps work the same way as there:
 *   tex1_<w>x<h>[_m]_<data hash>[_<palette hash>]_<format>.png
 * (XXH64 of the texture's data as stored in the console's memory; for paletted formats also of the
 * part of the palette its pixels use; the GX format number; _m when the game samples mipmaps.)
 * As in Dolphin, $ in place of the palette hash matches every palette (this game animates many of its
 * palettes, so a paletted texture can have dozens of names).
 *
 *   %APPDATA%\mss-recomp\textures\         replacement PNGs, in any subfolders (e.g. a pack's RMBE01 folder);
 *                                         any size (an HD version can be 2x, 4x ... the original)
 *   %APPDATA%\mss-recomp\textures\dump\    RT_TEXDUMP=1 (launcher: Dump textures): every texture the game
 *                                         loads, once, as a PNG with its name
 *
 * PNGs are read and written with GDI+, which comes with Windows (loaded at run time). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "platform.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

/* ---------------------------------------------------------------- XXH64 */

#define P1 11400714785074694791ULL
#define P2 14029467366897019727ULL
#define P3 1609587929392839161ULL
#define P4 9650029242287828579ULL
#define P5 2870177450012600261ULL
static u64 rotl64(u64 x, int r) { return (x << r) | (x >> (64 - r)); }
static u64 rd64(const u8 *p) { u64 v; memcpy(&v, p, 8); return v; }
static u32 rd32(const u8 *p) { u32 v; memcpy(&v, p, 4); return v; }
static u64 rnd(u64 acc, u64 in) { acc += in * P2; acc = rotl64(acc, 31); return acc * P1; }
static u64 merge(u64 acc, u64 v) { acc ^= rnd(0, v); return acc * P1 + P4; }
static u64 xxh64(const void *data, size_t len, u64 seed) {
    const u8 *b = data, *end = b + len;
    u64 h;
    if (len >= 32) {
        const u8 *limit = end - 32;
        u64 v1 = seed + P1 + P2, v2 = seed + P2, v3 = seed, v4 = seed - P1;
        do {
            v1 = rnd(v1, rd64(b)); b += 8;
            v2 = rnd(v2, rd64(b)); b += 8;
            v3 = rnd(v3, rd64(b)); b += 8;
            v4 = rnd(v4, rd64(b)); b += 8;
        } while (b <= limit);
        h = rotl64(v1, 1) + rotl64(v2, 7) + rotl64(v3, 12) + rotl64(v4, 18);
        h = merge(h, v1); h = merge(h, v2); h = merge(h, v3); h = merge(h, v4);
    } else
        h = seed + P5;
    h += (u64)len;
    while (b + 8 <= end) { h ^= rnd(0, rd64(b)); h = rotl64(h, 27) * P1 + P4; b += 8; }
    if (b + 4 <= end) { h ^= (u64)rd32(b) * P1; h = rotl64(h, 23) * P2 + P3; b += 4; }
    while (b < end) { h ^= (*b) * P5; h = rotl64(h, 11) * P1; b++; }
    h ^= h >> 33; h *= P2; h ^= h >> 29; h *= P3; h ^= h >> 32;
    return h;
}

/* ---------------------------------------------------------------- names */

/* tex1_..._<fmt>, as Dolphin names it; pal: the palette in TMEM (paletted formats), else NULL */
void texpack_name(char *out, size_t n, int fmt, int w, int h, int mips, const u8 *data, u32 bytes, const u8 *pal) {
    u64 th = xxh64(data, bytes, 0);
    int len = snprintf(out, n, "tex1_%dx%d%s_%016llx", w, h, mips ? "_m" : "", (unsigned long long)th);
    if (pal && (fmt == 8 || fmt == 9 || fmt == 10)) {
        /* only the palette entries the pixels use: from the smallest index to the largest */
        u32 lo = 0xFFFF, hi = 0;
        if (fmt == 8)
            for (u32 i = 0; i < bytes; i++) {
                u32 a = data[i] >> 4, b = data[i] & 15;
                if (a < lo) lo = a; if (a > hi) hi = a; if (b < lo) lo = b; if (b > hi) hi = b;
            }
        else if (fmt == 9)
            for (u32 i = 0; i < bytes; i++) { if (data[i] < lo) lo = data[i]; if (data[i] > hi) hi = data[i]; }
        else
            for (u32 i = 0; i + 1 < bytes; i += 2) { u32 v = (data[i] << 8 | data[i + 1]) & 0x3FFF; if (v < lo) lo = v; if (v > hi) hi = v; }
        if (lo > hi) lo = hi = 0;
        u64 ph = xxh64(pal + 2 * lo, 2 * (hi + 1 - lo), 0);
        len += snprintf(out + len, n - len, "_%016llx", (unsigned long long)ph);
    }
    snprintf(out + len, n - len, "_%d", fmt);
}

#ifdef _WIN32
/* ---------------------------------------------------------------- GDI+ (flat API, loaded at run time) */

typedef struct { UINT32 ver; void *cb; BOOL nothread, nocodecs; } GpStartup;
typedef struct { UINT w, h; INT stride, fmt; void *scan0; UINT_PTR res; } GpData;
typedef struct { INT x, y, w, h; } GpRect;
#define PF_ARGB 0x26200A
static int (WINAPI *GdiplusStartup_)(ULONG_PTR *, const GpStartup *, void *);
static int (WINAPI *GdipCreateBitmapFromFile_)(const WCHAR *, void **);
static int (WINAPI *GdipGetImageWidth_)(void *, UINT *);
static int (WINAPI *GdipGetImageHeight_)(void *, UINT *);
static int (WINAPI *GdipBitmapLockBits_)(void *, const GpRect *, UINT, INT, GpData *);
static int (WINAPI *GdipBitmapUnlockBits_)(void *, GpData *);
static int (WINAPI *GdipDisposeImage_)(void *);
static int (WINAPI *GdipCreateBitmapFromScan0_)(INT, INT, INT, INT, BYTE *, void **);
static int (WINAPI *GdipSaveImageToFile_)(void *, const WCHAR *, const CLSID *, const void *);

static int gdip(void) {
    static int state;   /* 0 untried, 1 ok, -1 unavailable */
    if (state) return state > 0;
    state = -1;
    HMODULE m = LoadLibraryA("gdiplus.dll");
    if (!m) return 0;
#define G(n) if (!(*(FARPROC *)&n##_ = GetProcAddress(m, #n))) return 0
    G(GdiplusStartup); G(GdipCreateBitmapFromFile); G(GdipGetImageWidth); G(GdipGetImageHeight); G(GdipBitmapLockBits);
    G(GdipBitmapUnlockBits); G(GdipDisposeImage); G(GdipCreateBitmapFromScan0); G(GdipSaveImageToFile);
#undef G
    GpStartup in = {1, NULL, FALSE, FALSE};
    ULONG_PTR token;
    if (GdiplusStartup_(&token, &in, NULL)) return 0;
    state = 1;
    return 1;
}

static u8 *png_load(const WCHAR *path, int *w, int *h) {
    if (!gdip()) return NULL;
    void *bm = NULL;
    if (GdipCreateBitmapFromFile_(path, &bm) || !bm) return NULL;
    UINT W = 0, H = 0;
    GdipGetImageWidth_(bm, &W);
    GdipGetImageHeight_(bm, &H);
    u8 *out = NULL;
    GpRect r = {0, 0, (INT)W, (INT)H};
    GpData d;
    if (W && H && W <= 8192 && H <= 8192 && !GdipBitmapLockBits_(bm, &r, 1 /* read */, PF_ARGB, &d)) {
        out = malloc((size_t)W * H * 4);
        for (UINT y = 0; out && y < H; y++) {
            const u8 *s = (const u8 *)d.scan0 + (size_t)y * d.stride;
            u8 *o = out + (size_t)y * W * 4;
            for (UINT x = 0; x < W; x++) { o[4 * x] = s[4 * x + 2]; o[4 * x + 1] = s[4 * x + 1]; o[4 * x + 2] = s[4 * x]; o[4 * x + 3] = s[4 * x + 3]; }
        }
        GdipBitmapUnlockBits_(bm, &d);
        *w = (int)W;
        *h = (int)H;
    }
    GdipDisposeImage_(bm);
    return out;
}

static void png_save(const WCHAR *path, const u8 *rgba, int w, int h) {
    if (!gdip()) return;
    u8 *argb = malloc((size_t)w * h * 4);
    if (!argb) return;
    for (int i = 0; i < w * h; i++) { argb[4 * i] = rgba[4 * i + 2]; argb[4 * i + 1] = rgba[4 * i + 1]; argb[4 * i + 2] = rgba[4 * i]; argb[4 * i + 3] = rgba[4 * i + 3]; }
    void *bm = NULL;
    static const CLSID png = {0x557CF406, 0x1A04, 0x11D3, {0x9A, 0x73, 0x00, 0x00, 0xF8, 0x1E, 0xF3, 0x2E}};
    if (!GdipCreateBitmapFromScan0_(w, h, w * 4, PF_ARGB, argb, &bm) && bm) {
        GdipSaveImageToFile_(bm, path, &png, NULL);
        GdipDisposeImage_(bm);
    }
    free(argb);
}

/* ---------------------------------------------------------------- the pack: name -> file */

typedef struct { char *key; WCHAR *path; } Entry;
static Entry *table;
static u32 tcap, tcount;
static int scanned;

static u32 strhash(const char *s) { u32 h = 2166136261u; while (*s) h = (h ^ (u8)*s++) * 16777619u; return h; }
static void put(const char *key, const WCHAR *path) {
    if (tcount * 2 >= tcap) {   /* grow */
        u32 ncap = tcap ? tcap * 2 : 1024;
        Entry *nt = calloc(ncap, sizeof *nt);
        if (!nt) return;
        for (u32 i = 0; i < tcap; i++)
            if (table[i].key) { u32 j = strhash(table[i].key) & (ncap - 1); while (nt[j].key) j = (j + 1) & (ncap - 1); nt[j] = table[i]; }
        free(table);
        table = nt;
        tcap = ncap;
    }
    u32 j = strhash(key) & (tcap - 1);
    while (table[j].key) { if (!strcmp(table[j].key, key)) return; j = (j + 1) & (tcap - 1); }
    table[j].key = _strdup(key);
    table[j].path = _wcsdup(path);
    tcount++;
}
static const WCHAR *get(const char *key) {
    if (!tcap) return NULL;
    u32 j = strhash(key) & (tcap - 1);
    while (table[j].key) { if (!strcmp(table[j].key, key)) return table[j].path; j = (j + 1) & (tcap - 1); }
    return NULL;
}

/* lookup key: the name without "_m" (packs often have mipmapped and plain variants interchangeably) */
static void key_of(const char *name, char *key, size_t n) {
    snprintf(key, n, "%s", name);
    char *m = strstr(key, "_m_");
    if (m) memmove(m, m + 2, strlen(m + 2) + 1);
    for (char *p = key; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
}

static void scan(const WCHAR *dir, int depth) {
    if (depth > 8) return;
    WCHAR pat[1024];
    _snwprintf(pat, 1024, L"%ls\\*", dir);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const WCHAR *n = fd.cFileName;
        if (!wcscmp(n, L".") || !wcscmp(n, L"..")) continue;
        WCHAR full[1024];
        _snwprintf(full, 1024, L"%ls\\%ls", dir, n);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth == 0 && !_wcsicmp(n, L"dump")) continue;   /* our own dumps aren't a pack */
            scan(full, depth + 1);
            continue;
        }
        size_t l = wcslen(n);
        if (l < 9 || _wcsicmp(n + l - 4, L".png") || _wcsnicmp(n, L"tex1_", 5)) continue;
        char name[256];
        int k = WideCharToMultiByte(CP_UTF8, 0, n, (int)l - 4, name, sizeof name - 1, NULL, NULL);
        name[k > 0 ? k : 0] = 0;
        char key[256];
        key_of(name, key, sizeof key);
        put(key, full);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static WCHAR *tex_dir(void) {
    static WCHAR d[700];
    if (!d[0]) MultiByteToWideChar(CP_UTF8, 0, plat_data_dir(), -1, d, 600), wcscat(d, L"\\textures");
    return d;
}

static int packs_on(void) {
    if (!scanned) {
        scanned = 1;
        const char *e = ENV("RT_TEXPACKS");
        if (e && !strcmp(e, "0")) return 0;
        scan(tex_dir(), 0);
        if (tcount) fprintf(stderr, "textures: %u replacement%s in %s\\textures\n", tcount, tcount == 1 ? "" : "s", plat_data_dir());
    }
    return tcount > 0;
}
int texpack_dumping(void) { const char *e = ENV("RT_TEXDUMP"); return e && !strcmp(e, "1"); }
int texpack_active(void) { return packs_on() || texpack_dumping(); }

/* the replacement for a texture, if the pack has one: malloc'd RGBA and its size */
u8 *texpack_find(const char *name, int *w, int *h) {
    if (!packs_on()) return NULL;
    char key[256];
    key_of(name, key, sizeof key);
    const WCHAR *p = get(key);
    if (!p) {   /* Dolphin's wildcard: tex1_<w>x<h>_<data hash>_$_<format> matches every palette */
        char *a = strchr(key + 5, '_'), *b = a ? strchr(a + 1, '_') : NULL, *c = b ? strchr(b + 1, '_') : NULL;
        if (!c) return NULL;   /* not paletted */
        memmove(b + 2, c, strlen(c) + 1);
        b[1] = '$';
        p = get(key);
        if (!p) return NULL;
    }
    u8 *img = png_load(p, w, h);
    if (!img) fprintf(stderr, "textures: couldn't read %ls\n", p);
    return img;
}

/* RT_TEXDUMP=1: save the texture once */
void texpack_dump(const char *name, const u8 *rgba, int w, int h) {
    static WCHAR dir[760];
    if (!dir[0]) {
        _snwprintf(dir, 760, L"%ls\\dump", tex_dir());
        CreateDirectoryW(tex_dir(), NULL);
        CreateDirectoryW(dir, NULL);
    }
    WCHAR path[1024], wn[256];
    MultiByteToWideChar(CP_UTF8, 0, name, -1, wn, 256);
    _snwprintf(path, 1024, L"%ls\\%ls.png", dir, wn);
    if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return;
    png_save(path, rgba, w, h);
}
#else
int texpack_dumping(void) { return 0; }
int texpack_active(void) { return 0; }
u8 *texpack_find(const char *name, int *w, int *h) { (void)name; (void)w; (void)h; return NULL; }
void texpack_dump(const char *name, const u8 *rgba, int w, int h) { (void)name; (void)rgba; (void)w; (void)h; }
#endif
