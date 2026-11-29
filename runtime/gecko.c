/* Gecko codes (cheats and tweaks), run once per retrace like the Gecko code handler on a Wii.
 *
 * Codes come from %APPDATA%\mss-recomp\gecko.ini in Dolphin's format, so codes can be pasted from
 * Dolphin's game settings or code sites:
 *
 *   [Gecko]
 *   $CPU vs CPU
 *   29317bb0 00001800
 *   ...
 *   [Gecko_Enabled]
 *   $CPU vs CPU
 *
 * or from RT_GECKO="<hex words>" (one code, always on; for testing).
 *
 * Supported: RAM writes (00 / 02 / 04 / 06 string, 08 serial), conditionals (20-2E, with the endif-first bit),
 * endif / else (E2), full terminator (E0, sets ba / po), on/off switch (CC), end (F0). Codes that patch
 * or run PowerPC instructions (C0, C2, 04 writes into code ...) can't work on a recompiled game: the
 * game's code isn't in memory as instructions any more. Unsupported codes are reported and skipped. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "platform.h"
#include "gpu.h"

typedef struct { char name[96]; u32 *w; int n; u8 *cc; } Code;   /* w: pairs of words; cc: on/off state per line */
static Code codes[64];
static int ncodes, loaded;

static void add_code(const char *name, const u32 *w, int n) {
    if (ncodes >= 64 || n < 2) return;
    Code *c = &codes[ncodes++];
    snprintf(c->name, sizeof c->name, "%s", name);
    c->w = malloc(n * sizeof *w);
    memcpy(c->w, w, n * sizeof *w);
    c->n = n & ~1;
    c->cc = calloc(n / 2 + 1, 2);
}

/* hex words from a line ("29317bb0 00001800"); returns how many */
static int hex_words(const char *s, u32 *out, int max) {
    int n = 0;
    while (*s && n < max) {
        while (*s && !isxdigit((unsigned char)*s)) { if (*s == '*' || *s == '#' || *s == ';') return n; s++; }
        if (!*s) break;
        char *e;
        unsigned long v = strtoul(s, &e, 16);
        if (e - s != 8) return n;   /* not a code word */
        out[n++] = (u32)v;
        s = e;
    }
    return n;
}

static void load(void) {
    loaded = 1;
    static u32 w[4096];
    const char *env = ENV("RT_GECKO");
    if (env) {
        int n = hex_words(env, w, 4096);
        add_code("RT_GECKO", w, n);
    }
    char path[600];
    snprintf(path, sizeof path, "%s/gecko.ini", plat_data_dir());
    FILE *f = fopen(path, "r");
    if (!f) {
        if (ncodes) fprintf(stderr, "gecko: %s\n", codes[0].name);
        return;
    }
    /* first pass: which codes are enabled */
    static char enabled[64][96];
    int nen = 0, section = 0;
    char line[512];
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '[') { section = !strncmp(line, "[Gecko_Enabled]", 15) ? 2 : !strncmp(line, "[Gecko]", 7) ? 1 : 0; continue; }
        if (section == 2 && line[0] == '$' && nen < 64) snprintf(enabled[nen++], 96, "%s", line + 1);
    }
    rewind(f);
    section = 0;
    char name[96] = "";
    int n = 0, on = 0;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        if (line[0] == '[' || line[0] == '$') {
            if (on && n) add_code(name, w, n);
            n = 0; on = 0;
            if (line[0] == '[') { section = !strncmp(line, "[Gecko]", 7); continue; }
            if (!section) continue;
            snprintf(name, sizeof name, "%s", line + 1);
            for (int i = 0; i < nen; i++) if (!strcmp(enabled[i], name)) on = 1;
            continue;
        }
        if (section && on) n += hex_words(line, w + n, 4096 - n);
    }
    if (on && n) add_code(name, w, n);
    fclose(f);
    for (int i = 0; i < ncodes; i++) fprintf(stderr, "gecko: %s\n", codes[i].name);
}

static int ok_addr(u32 a, u32 len) {   /* MEM1 / MEM2, cached or uncached */
    u32 p = a & 0x3FFFFFFFu;
    return (a >> 30) == 2 || (a >> 30) == 3 ? (p + len <= 0x01800000u || (p >= 0x10000000u && p + len <= 0x14000000u)) : 0;
}

static void run(Code *c) {
    u32 ba = 0x80000000u, po = 0x80000000u;
    u8 stack[64];   /* execution status per open conditional */
    int sp = 0, active = 1;
#define RECOMPUTE() do { active = 1; for (int k_ = 0; k_ < sp; k_++) active &= stack[k_]; } while (0)
    for (int i = 0; i < c->n; i += 2) {
        u32 a = c->w[i], v = c->w[i + 1];
        u32 t = a >> 24, kind = t & 0xEE, off = a & 0x01FFFFFFu;
        u32 addr = ((t & 0x10) ? po : ba) + off;
        if (kind >= 0x20 && kind <= 0x2E) {   /* conditionals */
            if (off & 1) { if (sp) sp--; addr &= ~1u; RECOMPUTE(); }
            int r = 0;
            if (active && ok_addr(addr, 4)) {
                if (kind <= 0x26) {
                    u32 m = mr32(addr);
                    r = kind == 0x20 ? m == v : kind == 0x22 ? m != v : kind == 0x24 ? m > v : m < v;
                } else {
                    u32 m = mr16(addr) & ~(v >> 16) & 0xFFFF, y = v & 0xFFFF;
                    r = kind == 0x28 ? m == y : kind == 0x2A ? m != y : kind == 0x2C ? m > y : m < y;
                }
            }
            if (sp < 64) stack[sp++] = (u8)r;
            RECOMPUTE();
            continue;
        }
        switch (t) {
        case 0xE0:   /* full terminator */
            sp = 0; active = 1;
            if (v >> 16) ba = v & 0xFFFF0000u;
            if (v & 0xFFFF) po = v << 16;
            continue;
        case 0xE2: {   /* E2T000VV: VV endifs, T=1: else */
            int cnt = a & 0xFF;
            while (cnt-- && sp) sp--;
            if ((a >> 20) & 1 && sp) stack[sp - 1] = !stack[sp - 1];
            if (v >> 16) ba = v & 0xFFFF0000u;
            if (v & 0xFFFF) po = v << 16;
            RECOMPUTE();
            continue;
        }
        case 0xCC: {   /* on/off switch: flips at each activation; what follows runs while "off" */
            u8 *st = &c->cc[i / 2 * 2], *was = st + 1;
            if (active && !*was) *st ^= 1;
            *was = (u8)active;
            if (sp) stack[sp - 1] = stack[sp - 1] && !*st;
            RECOMPUTE();
            continue;
        }
        case 0xF0:
            return;
        }
        if (kind == 0x06) {   /* string write: v bytes follow */
            u32 len = v, words = ((len + 7) / 8) * 2;
            if (active && ok_addr(addr, len))
                for (u32 k = 0; k < len; k++) mw8(addr + k, (u8)(c->w[i + 2 + k / 4] >> (24 - 8 * (k % 4))));
            i += (int)words;
            continue;
        }
        if (!active) continue;
        if (kind == 0x00) { u32 cnt = (v >> 16) + 1; if (ok_addr(addr, cnt)) for (u32 k = 0; k < cnt; k++) mw8(addr + k, (u8)v); continue; }
        if (kind == 0x02) { u32 cnt = (v >> 16) + 1; if (ok_addr(addr, 2 * cnt)) for (u32 k = 0; k < cnt; k++) mw16(addr + 2 * k, (u16)v); continue; }
        if (kind == 0x04) { if (ok_addr(addr, 4)) mw32(addr, v); continue; }
        if (kind == 0x08 && i + 3 < c->n) {   /* serial write: 08XXXXXX YYYYYYYY / TNNNZZZZ VVVVVVVV */
            u32 a2 = c->w[i + 2], inc = c->w[i + 3], size = a2 >> 28, cnt = ((a2 >> 16) & 0xFFF) + 1, step = a2 & 0xFFFF;
            i += 2;
            for (u32 k = 0; k < cnt; k++, addr += step, v += inc) {
                if (size == 0 && ok_addr(addr, 1)) mw8(addr, (u8)v);
                else if (size == 1 && ok_addr(addr, 2)) mw16(addr, (u16)v);
                else if (size == 2 && ok_addr(addr, 4)) mw32(addr, v);
            }
            continue;
        }
        static int warned;
        if (!warned++) fprintf(stderr, "gecko: %s: code type %02X isn't supported (skipped)\n", c->name, t);
    }
#undef RECOMPUTE
}

/* every retrace */
void gecko_tick(void) {
    static long dump_at = -2;   /* debugging: RT_MEMDUMP=<frame>:<file> writes MEM1 to a file at that frame */
    if (dump_at == -2) { const char *d = ENV("RT_MEMDUMP"); dump_at = d ? atol(d) : -1; }
    if (dump_at >= 0 && (long)g_gpu.frames == dump_at) {
        const char *p = strchr(ENV("RT_MEMDUMP"), ':');
        FILE *f = p ? fopen(p + 1, "wb") : NULL;
        if (f) { fwrite(MEM + 0x80000000u, 1, 0x01800000u, f); fclose(f); }
        dump_at = -1;
    }
    if (net_active()) return;   /* codes change the game: on one machine only, the players would desync */
    if (!loaded) load();
    for (int i = 0; i < ncodes; i++) run(&codes[i]);
}
