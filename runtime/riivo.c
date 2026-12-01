/* Riivolution patches: replaced and added disc files, memory patches, a separate save.
 *
 * The launcher reads Riivolution XMLs (build\sd\riivolution\*.xml, the SD card's layout),
 * applies the options chosen on its Riivolution tab and writes the result as a plain list, which the
 * game gets in RT_RIIVOLUTION. One patch per line, fields separated by '|':
 *
 *   file|<disc path>|<file on this PC>|<create 0/1>[|<offset>|<length>]
 *                                                     replace a disc file (or add it, with create); with an
 *                                                     offset, write the file's bytes (or `length` of them) into
 *                                                     the disc file there instead (the rest stays); a disc
 *                                                     path without a leading '/' is a file name, replaced
 *                                                     wherever it is on the disc
 *   memory|<address>|<bytes, hex>|<original, hex or ->   write bytes when the game loads (only if the original
 *                                                     bytes are there, when given)
 *   search|<bytes, hex>|<original, hex>|<align>       find the original bytes in the game's code and data and
 *                                                     write over the first match
 *   save|<folder on this PC>|<clone 0/1>              play on this save folder (clone: start it as a copy of
 *                                                     yours)
 *
 * Files are served through the disc's file table (disc.c rebuilds it): a replaced or added file gets its
 * own place past the end of the disc. Memory patches into the game's instructions only work in the
 * codes build (mss-gecko.exe; tools/gecko_patches.py compiles them in, as for Gecko codes), and so does a
 * mod's own code: a memory patch outside the game's code that the patched instructions jump into is
 * compiled in as well (ppcrecomp.py mod_code; g_modcode says which, with a hash of its bytes). */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "runtime.h"
#include "platform.h"

typedef struct { char kind, *a, *b, *c, *d, *e; } Line;
static Line *lines;
static int nlines, loaded;

static char *field(char **s) {   /* next '|'-separated field (the line is cut up in place) */
    char *f = *s;
    if (!f) return "";
    char *bar = strchr(f, '|');
    if (bar) { *bar = 0; *s = bar + 1; } else *s = NULL;
    return f;
}

static void load(void) {
    if (loaded) return;
    loaded = 1;
    const char *path = ENV("RT_RIIVOLUTION");
    if (!path) return;
    FILE *f = fopen(path, "r");
    if (!f) { fprintf(stderr, "riivolution: can't read %s\n", path); return; }
    size_t cap = 4096;
    char *buf = malloc(cap);
    for (;;) {   /* lines of any length (a mod's code can be a megabyte of hex) */
        size_t n = 0;
        int ch;
        while ((ch = fgetc(f)) != EOF && ch != '\n') {
            if (n + 1 >= cap) buf = realloc(buf, cap *= 2);
            buf[n++] = (char)ch;
        }
        if (ch == EOF && !n) break;
        buf[n] = 0;
        buf[strcspn(buf, "\r")] = 0;
        if (!buf[0] || buf[0] == '#') continue;
        char *s = strdup(buf), *k = field(&s);
        Line l = {0};
        l.kind = !strcmp(k, "file") ? 'f' : !strcmp(k, "memory") ? 'm' : !strcmp(k, "search") ? 's' : !strcmp(k, "save") ? 'v' : 0;
        if (!l.kind) continue;
        l.a = field(&s); l.b = field(&s); l.c = field(&s); l.d = field(&s); l.e = field(&s);
        lines = realloc(lines, (nlines + 1) * sizeof *lines);
        lines[nlines++] = l;
    }
    free(buf);
    fclose(f);
    fprintf(stderr, "riivolution: %d patch lines from %s\n", nlines, path);
}

int riivo_active(void) { load(); return nlines > 0; }

/* the file patches, in order: kind 'f' lines (disc path, host path, create; offset: -1 for the whole file,
 * else where in the disc file the host file's bytes go, and how many: length, 0 for all of it) */
int riivo_file(int i, const char **disc, const char **host, int *create, long long *offset, unsigned long long *length) {
    load();
    for (int k = 0, n = 0; k < nlines; k++) {
        if (lines[k].kind != 'f') continue;
        if (n++ == i) {
            *disc = lines[k].a; *host = lines[k].b; *create = lines[k].c[0] == '1';
            *offset = lines[k].d[0] ? (long long)strtoull(lines[k].d, NULL, 0) : -1;
            *length = lines[k].e[0] ? strtoull(lines[k].e, NULL, 0) : 0;
            return 1;
        }
    }
    return 0;
}

static int hexbytes(const char *s, u8 *out, int max) {
    int n = 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) s += 2;
    while (isxdigit((unsigned char)s[0]) && isxdigit((unsigned char)s[1]) && n < max) {
        char t[3] = {s[0], s[1], 0};
        out[n++] = (u8)strtoul(t, NULL, 16);
        s += 2;
    }
    return n;
}

/* instruction words the memory patches change (for --check-patches) */
static u32 tw[1024], tw_orig[1024];
static int ntw;
static void note(u32 at, int n) {
    for (u32 a = at & ~3u; a < at + (u32)n; a += 4) {
        if (!rt_is_text(a)) continue;
        int seen = 0;
        for (int k = 0; k < ntw; k++) if (tw[k] == a) seen = 1;
        if (!seen && ntw < 1024) { tw[ntw] = a; tw_orig[ntw] = mr32(a); ntw++; }
    }
}

/* the memory patches, once the game is loaded (hle_init) */
void riivo_memory(void) {
    load();
    size_t max = 16;   /* bytes in the longest patch */
    for (int k = 0; k < nlines; k++) {
        size_t m = strlen(lines[k].a) > strlen(lines[k].b) ? strlen(lines[k].a) : strlen(lines[k].b);
        if (strlen(lines[k].c) > m) m = strlen(lines[k].c);
        if (m / 2 + 1 > max) max = m / 2 + 1;
    }
    u8 *v = malloc(max), *o = malloc(max);
    int ninsn = 0;   /* patches into the game's instructions */
    for (int k = 0; k < nlines; k++) {
        Line *l = &lines[k];
        if (l->kind == 'm') {
            u32 at = (u32)strtoul(l->a, NULL, 16) | 0x80000000u;
            int n = hexbytes(l->b, v, (int)max), on = l->c[0] && l->c[0] != '-' ? hexbytes(l->c, o, (int)max) : 0;
            if ((at & 0x3FFFFFFFu) + n > 0x01800000u) continue;
            if (on && memcmp(MEM + at, o, on)) {
                fprintf(stderr, "riivolution: memory patch at %08X skipped (the original bytes aren't there)\n", at);
                continue;
            }
            note(at, n);
            memcpy(MEM + at, v, n);
            if (rt_is_text(at)) ninsn++;
        } else if (l->kind == 's') {
            int n = hexbytes(l->a, v, (int)max), on = hexbytes(l->b, o, (int)max), align = atoi(l->c);
            if (align < 1) align = 1;
            if (!on || n > on) continue;
            u32 found = 0;
            for (u32 at = 0x80000000u; at + on <= 0x81800000u && !found; at += align)
                if (!memcmp(MEM + at, o, on)) found = at;
            if (!found) { fprintf(stderr, "riivolution: search patch: the bytes to replace weren't found\n"); continue; }
            note(found, n);
            memcpy(MEM + found, v, n);
        }
    }
    free(v);
    free(o);
    if (ninsn) fprintf(stderr, "riivolution: %d memory patches change the game's instructions%s\n", ninsn,
                       ENV("RT_CODES_BUILD") ? "" : " (they work in the codes build)");
}

/* `mss --check-patches <list>`: for the launcher, "rebuild" if the patches change instructions this build
 * doesn't have compiled in (the codes build), "ok" otherwise. The game must be loaded. */
int gecko_compiled(u32 a, u32 w, u32 orig);
extern const u32 g_nmodcode, g_modcode[][3];
/* a mod's own code the game jumps to at t (outside the game's code): compiled in, and the same bytes? */
static int mod_code_compiled(u32 t) {
    for (u32 i = 0; i < g_nmodcode; i++) {
        if (t < g_modcode[i][0] || t >= g_modcode[i][0] + g_modcode[i][1]) continue;
        u32 h = 2166136261u;
        for (u32 a = g_modcode[i][0]; a < g_modcode[i][0] + g_modcode[i][1]; a++) h = (h ^ MEM[a]) * 16777619u;
        return h == g_modcode[i][2];
    }
    return 0;
}
int riivo_check_main(void) {
    riivo_memory();
    for (int k = 0; k < ntw; k++) {
        u32 w = mr32(tw[k]);
        if (!gecko_compiled(tw[k], w, tw_orig[k])) {
            fprintf(stderr, "riivolution: the instruction at %08X isn't compiled in\n", tw[k]);
            printf("rebuild\n");
            return 0;
        }
        if (w >> 26 == 18) {   /* b / bl into a mod's own code */
            u32 t = (w & 2 ? 0 : tw[k]) + (u32)(((s32)(w << 6)) >> 6 & ~3);
            if (!rt_is_text(t) && !mod_code_compiled(t)) {
                fprintf(stderr, "riivolution: the mod's code at %08X isn't compiled in (or has changed)\n", t);
                printf("rebuild\n");
                return 0;
            }
        }
    }
    printf("ok\n");
    return 0;
}

/* the save folder (NULL: the usual one); a clone starts as a copy of `normal` */
const char *riivo_save(const char *normal) {
    load();
    for (int k = 0; k < nlines; k++) {
        if (lines[k].kind != 'v') continue;
        struct stat st;
        if (stat(lines[k].a, &st)) {
            if (lines[k].b[0] == '1') plat_copy_tree(normal, lines[k].a);
            else plat_mkdirs(lines[k].a);
            fprintf(stderr, "riivolution: new save folder %s\n", lines[k].a);
        }
        return lines[k].a;
    }
    return NULL;
}
