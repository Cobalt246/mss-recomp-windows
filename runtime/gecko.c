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
 * Supported: writes (00 / 02 / 04, 06 string, 08 serial), conditionals (20-2E, with the endif-first bit),
 * base address / pointer (40-4C), repeat / return / goto / gosub (60-68), Gecko registers (80-8C:
 * set, load, store, operations, memory copies), register conditionals (A0-A6), on/off switch (CC),
 * endif / else (E2), full terminator (E0), end (F0).
 *
 * Codes that change the game's instructions. The game was recompiled to C ahead of time, so a write
 * into its code area doesn't change what runs by itself. The build (tools/setup.py) reads gecko.ini,
 * works out every instruction such codes write, and compiles each of those instructions in both
 * versions: the generated code looks at the word in memory and runs whichever is there, exactly as
 * the Wii would (functab.c: g_patch). Insert codes (C2 / D2) work the same way: the build translates
 * their own instructions into C (gen_gecko.c), and the word a code handler writes at the hooked
 * instruction (a branch to the code) selects that version (g_insert). A code that isn't compiled in yet
 * is reported here ("needs a rebuild"), and the launcher offers to rebuild (mss --check-codes). Codes
 * that run their own PowerPC code some other way (C0 each frame, C4 / F2 / F4 hooks) can't work. */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "platform.h"
#include "gpu.h"

#define MAXT 256   /* instruction words a code may write */
typedef struct {
    char name[96];
    u32 *w;
    int n;
    u8 *cc;                    /* on/off state per line (CC) */
    u32 tw[MAXT], tw_orig[MAXT];   /* instruction words this code wrote, and what they were before */
    int ntw, warned, asm_, missing;   /* missing: a C2 code this build doesn't have */
} Code;
static Code codes[64];
static int ncodes, loaded;
static u32 gr[16];             /* Gecko registers, kept across retraces as on the Wii */
static struct { int line; u32 count; } blk[16];   /* block registers (repeat / gosub) */

static void add_code(const char *name, const u32 *w, int n) {
    if (ncodes >= 64 || n < 2) return;
    Code *c = &codes[ncodes++];
    memset(c, 0, sizeof *c);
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

/* the codes in gecko.ini: the enabled ones, or every one (all = 1, for --check-codes) */
static void load(int all) {
    loaded = 1;
    static u32 w[4096];
    const char *env = ENV("RT_GECKO");
    if (env && !all) {
        int n = hex_words(env, w, 4096);
        add_code("RT_GECKO", w, n);
    }
    char path[600];
    snprintf(path, sizeof path, "%s/gecko.ini", plat_data_dir());
    FILE *f = fopen(path, "r");
    if (!f) {
        if (ncodes && !all) fprintf(stderr, "gecko: %s\n", codes[0].name);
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
            on = all;
            for (int i = 0; i < nen; i++) if (!strcmp(enabled[i], name)) on = 1;
            continue;
        }
        if (section && on) n += hex_words(line, w + n, 4096 - n);
    }
    if (on && n) add_code(name, w, n);
    fclose(f);
    if (!all) for (int i = 0; i < ncodes; i++) fprintf(stderr, "gecko: %s\n", codes[i].name);
}

static int ok_addr(u32 a, u32 len) {   /* MEM1 / MEM2, cached or uncached */
    u32 p = a & 0x3FFFFFFFu;
    return (a >> 30) == 2 || (a >> 30) == 3 ? (p + len <= 0x01800000u || (p >= 0x10000000u && p + len <= 0x14000000u)) : 0;
}

/* ---------------------------------------------------------------- writes (instruction words noted) */

static Code *cur;
static void note_text(u32 a) {   /* before a write into the game's code: remember the word */
    if (!rt_is_text(a)) return;
    u32 wa = a & ~3u;
    for (int i = 0; i < cur->ntw; i++) if (cur->tw[i] == wa) return;
    if (cur->ntw < MAXT) { cur->tw[cur->ntw] = wa; cur->tw_orig[cur->ntw] = mr32(wa); cur->ntw++; }
}
static void w8(u32 a, u8 v) { if (ok_addr(a, 1)) { note_text(a); mw8(a, v); } }
static void w16(u32 a, u16 v) { if (ok_addr(a, 2)) { note_text(a); note_text(a + 1); mw16(a, v); } }
static void w32(u32 a, u32 v) { if (ok_addr(a, 4)) { note_text(a); note_text(a + 3); mw32(a, v); } }
static u32 rd(u32 a, int size) {
    if (!ok_addr(a, 1u << size)) return 0;
    return size == 0 ? mr8(a) : size == 1 ? mr16(a) : mr32(a);
}
static void wr(u32 a, int size, u32 v) { if (size == 0) w8(a, (u8)v); else if (size == 1) w16(a, (u16)v); else w32(a, v); }

/* is this instruction word compiled in (the original, or a version from the build's patch list)? */
extern const u32 g_npatch;
extern const u32 g_patch[][2];
extern const u32 g_ninsert;
extern const u32 g_insert[][2];   /* C2 codes compiled in: (id, the word that selects them) */
static int compiled(u32 a, u32 w, u32 orig) {
    if (w == orig) return 1;
    for (u32 i = 0; i < g_npatch; i++) if (g_patch[i][0] == a && g_patch[i][1] == w) return 1;
    return 0;
}

/* ---------------------------------------------------------------- the code handler */

static float u2fl(u32 v) { float f; memcpy(&f, &v, 4); return f; }
static u32 fl2u(float f) { u32 v; memcpy(&v, &f, 4); return v; }
static u32 op(int t, u32 a, u32 b) {
    switch (t) {
    case 0: return a + b;
    case 1: return a * b;
    case 2: return a | b;
    case 3: return a & b;
    case 4: return a ^ b;
    case 5: return b & 32 ? 0 : a << (b & 31);
    case 6: return b & 32 ? 0 : a >> (b & 31);
    case 7: b &= 31; return b ? (a << b) | (a >> (32 - b)) : a;
    case 8: return (u32)((s32)a >> (b & 32 ? 31 : b & 31));
    case 9: return fl2u(u2fl(a) + u2fl(b));
    case 10: return fl2u(u2fl(a) * u2fl(b));
    }
    return a;
}

/* dry: every conditional true, a bounded run (for --check-codes: what a code would write) */
static void run(Code *c, int dry) {
    u32 ba = 0x80000000u, po = 0x80000000u;
    u8 stack[64];   /* execution status per open conditional */
    int sp = 0, active = 1, steps = 0;
    cur = c;
#define RECOMPUTE() do { active = 1; for (int k_ = 0; k_ < sp; k_++) active &= stack[k_]; } while (0)
    for (int i = 0; i < c->n; i += 2) {
        if (++steps > 100000) break;   /* a loop that never ends: stop for this retrace */
        u32 a = c->w[i], v = c->w[i + 1];
        u32 t = a >> 24, kind = t & 0xEE, off = a & 0x01FFFFFFu;
        u32 base = (t & 0x10) ? po : ba, addr = base + off;
        if (kind >= 0x20 && kind <= 0x2E) {   /* conditionals on memory */
            if (off & 1) { if (sp) sp--; addr &= ~1u; RECOMPUTE(); }
            int r = 0;
            if (dry) r = 1;
            else if (active && ok_addr(addr, 4)) {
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
        if (kind >= 0xA0 && kind <= 0xA6) {   /* register conditionals: ATXXXXXX NM00YYYY, 16-bit, masked */
            if (off & 1) { if (sp) sp--; addr &= ~1u; RECOMPUTE(); }
            int N = v >> 28, M = (v >> 24) & 15, r = 0;
            u32 y = v & 0xFFFF;
            if (dry) r = 1;
            else if (active) {
                u32 x = (N == 15 ? rd(addr, 1) : rd(gr[N], 1)) & ~y & 0xFFFF, z = (M == 15 ? rd(addr, 1) : rd(gr[M], 1)) & ~y & 0xFFFF;
                r = kind == 0xA0 ? x == z : kind == 0xA2 ? x != z : kind == 0xA4 ? x > z : x < z;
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
            if (dry) continue;
            if (active && !*was) *st ^= 1;
            *was = (u8)active;
            if (sp) stack[sp - 1] = stack[sp - 1] && !*st;
            RECOMPUTE();
            continue;
        }
        case 0xF0:
            return;
        }
        /* 6x: repeat / return / goto / gosub (T: 0 if the code is executing, 1 if not, 2 always) */
        if (kind >= 0x60 && kind <= 0x68) {
            int T = (a >> 20) & 15, P = v & 15, go = T == 2 ? 1 : T == 1 ? !active : active;
            s16 jump = (s16)(a & 0xFFFF);
            if (kind == 0x60) { if (active) { blk[P].line = i + 2; blk[P].count = a & 0xFFFF; } continue; }
            if (kind == 0x62) { if (active && blk[P].count) { blk[P].count--; i = blk[P].line - 2; } continue; }
            if (!go) continue;
            if (kind == 0x64) { i = blk[P].line - 2; continue; }                     /* return */
            if (kind == 0x66) { i += 2 * jump; continue; }                           /* goto */
            if (kind == 0x68) { blk[P].line = i + 2; i += 2 * jump; continue; }     /* gosub */
            continue;
        }
        if (kind == 0xC6) {   /* C6XXXXXX YYYYYYYY: a branch (b) at XXXXXX to YYYYYYYY: an instruction like any other */
            if (active) w32(addr, 0x48000000u | ((v - addr) & 0x03FFFFFCu));
            continue;
        }
        if (t == 0xC2 || t == 0xD2) {   /* insert: C2XXXXXX NNNNNNNN, then N lines of its own instructions */
            u32 n = 2 * v, id = 2166136261u, at = (addr & 0x3FFFFFFFu) | 0x80000000u;
            if ((u32)i + 2 + n > (u32)c->n) break;
            for (u32 k = 0; k <= n; k++) {   /* its id: FNV-1a over the address and the instructions (gecko_patches.py) */
                u32 x = k ? c->w[i + 1 + k] : at;
                for (int b = 24; b >= 0; b -= 8) id = (id ^ ((x >> b) & 0xFF)) * 16777619u;
            }
            u32 mark = 0;
            for (u32 k = 0; k < g_ninsert; k++) if (g_insert[k][0] == id) mark = g_insert[k][1];
            if (!mark) c->missing = 1;           /* not compiled into this build: needs a rebuild */
            else if (active) w32(at, mark);      /* the "branch" a code handler writes: selects the compiled insert */
            i += (int)n;
            continue;
        }
        if (t == 0xC0 || t == 0xC3 || t == 0xC4 || t == 0xF2 || t == 0xF3 || t == 0xF4 || t == 0xF5) {
            /* PowerPC code of the code's own run some other way (C0 runs it each frame, C4 / F2 / F4 hooks):
             * there's no PowerPC to run it */
            c->asm_ = 1;
            if (t >= 0xF2) {
                if (!c->warned++) fprintf(stderr, "gecko: %s: runs its own PowerPC code (type %02X), which can't work on a recompiled game (skipped)\n", c->name, t);
                break;   /* the rest of the code belongs to it */
            }
            if (!c->warned++) fprintf(stderr, "gecko: %s: runs its own PowerPC code (type %02X), which can't work on a recompiled game (skipped)\n", c->name, t);
            i += 2 * (int)v;
            continue;
        }
        if (kind == 0x06) {   /* string write: v bytes follow */
            u32 len = v, words = ((len + 7) / 8) * 2;
            if (active) for (u32 k = 0; k < len; k++) w8(addr + k, (u8)(c->w[i + 2 + k / 4] >> (24 - 8 * (k % 4))));
            i += (int)words;
            continue;
        }
        if (kind == 0x08) {   /* serial write: 08XXXXXX YYYYYYYY / TNNNZZZZ VVVVVVVV */
            if (i + 3 >= c->n) break;
            u32 a2 = c->w[i + 2], inc = c->w[i + 3], size = a2 >> 28, cnt = ((a2 >> 16) & 0xFFF) + 1, step = a2 & 0xFFFF;
            i += 2;
            if (active)
                for (u32 k = 0; k < cnt; k++, addr += step, v += inc) wr(addr, (int)size, v);
            continue;
        }
        if (kind == 0x8A || kind == 0x8C) {   /* memory copy: 8AYYYYNM / 8CYYYYNM XXXXXXXX */
            if (!active) continue;
            u32 len = (a >> 8) & 0xFFFF, N = (a >> 4) & 15, M = a & 15, src, dst;
            if (kind == 0x8A) { src = gr[N]; dst = (M == 15 ? base : gr[M]) + v; }
            else { src = (N == 15 ? base : gr[N]) + v; dst = gr[M]; }
            for (u32 k = 0; k < len; k++) w8(dst + k, (u8)rd(src + k, 0));
            continue;
        }
        if (!active) continue;
        int Y = (a >> 16) & 15, T = (a >> 20) & 15;
        u32 ybase = Y == 1 ? ba : Y == 2 ? po : 0;   /* 8x: the address is X, + ba (Y=1) or + po (Y=2) */
        switch (kind) {
        case 0x00: { u32 cnt = (v >> 16) + 1; for (u32 k = 0; k < cnt; k++) w8(addr + k, (u8)v); continue; }
        case 0x02: { u32 cnt = (v >> 16) + 1; for (u32 k = 0; k < cnt; k++) w16(addr + 2 * k, (u16)v); continue; }
        case 0x04: w32(addr, v); continue;
        /* 40TYZ0NN XXXXXXXX ba / po: load ([address]), set (address), store (to [address]); address = X (+ ba or po
         * if Y=1, the 0x10 bit choosing po) (+ grNN if Z=1); T=1 adds to the register instead of setting it */
        case 0x40: case 0x42: case 0x44: case 0x48: case 0x4A: case 0x4C: {
            int Tb = (a >> 20) & 1, Yb = (a >> 16) & 1, Zb = (a >> 12) & 1;
            u32 x = v + (Yb ? base : 0) + (Zb ? gr[a & 15] : 0);
            u32 *reg = kind < 0x48 ? &ba : &po;
            if (kind == 0x44 || kind == 0x4C) { w32(x, *reg); continue; }
            u32 val = (kind == 0x40 || kind == 0x48) ? rd(x, 2) : x;
            *reg = Tb ? *reg + val : val;
            continue;
        }
        case 0x80: { u32 x = v + ybase; gr[a & 15] = (T & 1) ? gr[a & 15] + x : x; continue; }   /* 80SY000N: set / add */
        case 0x82: gr[a & 15] = rd(v + ybase, T & 3); continue;                                   /* 82UY000N: load */
        case 0x84: {                                                                                /* 84UYZZZN: store */
            u32 n = ((a >> 4) & 0xFFF) + 1, x = v + ybase;
            for (u32 k = 0; k < n; k++) wr(x + k * (1u << (T & 3)), T & 3, gr[a & 15]);
            continue;
        }
        case 0x86: case 0x88: {   /* 86TY000N XXXXXXXX: grN = grN op X;  88TY000N 0000000M: grN = grN op grM */
            int N = a & 15;
            u32 l = (Y & 1) ? rd(gr[N], 2) : gr[N];
            u32 r = kind == 0x86 ? ((Y & 2) ? rd(v, 2) : v) : ((Y & 2) ? rd(gr[v & 15], 2) : gr[v & 15]);
            gr[N] = op(T, l, r);
            continue;
        }
        }
        if (!c->warned++) fprintf(stderr, "gecko: %s: code type %02X isn't supported (skipped)\n", c->name, t);
    }
#undef RECOMPUTE
}

/* after a code ran: an instruction it wrote that isn't compiled in yet needs a rebuild */
static int needs_rebuild(Code *c) {
    if (c->missing) return 1;
    for (int k = 0; k < c->ntw; k++)
        if (!compiled(c->tw[k], mr32(c->tw[k]), c->tw_orig[k])) return 1;
    return 0;
}

/* netplay: which codes this machine has ticked, and whether this build can run them all (none needs a
 * rebuild). The fingerprint is the same for the same set of codes in any order (FNV-1a over each code's
 * words, summed); 0 for none. Runs each code once against a copy of memory (the game must be loaded),
 * then puts everything back. */
u64 gecko_fingerprint(int *ready) {
    if (!loaded) load(0);
    u64 sum = 0;
    *ready = 1;
    if (!ncodes) return 0;
    static u8 *saved;
    if (!saved) saved = malloc(0x01800000u);
    if (saved) memcpy(saved, MEM + 0x80000000u, 0x01800000u);
    for (int i = 0; i < ncodes; i++) {
        Code *c = &codes[i];
        u64 h = 1469598103934665603ull;
        for (int k = 0; k < c->n; k++)
            for (int b = 24; b >= 0; b -= 8) h = (h ^ ((c->w[k] >> b) & 0xFF)) * 1099511628211ull;
        sum += h;
        if (saved) {
            run(c, 1);
            if (needs_rebuild(c)) *ready = 0;
        }
        c->ntw = 0; c->missing = 0; c->warned = 0; c->asm_ = 0;   /* as if it never ran */
        memset(c->cc, 0, (size_t)(c->n / 2 + 1) * 2);
    }
    if (saved) memcpy(MEM + 0x80000000u, saved, 0x01800000u);
    memset(gr, 0, sizeof gr);
    memset(blk, 0, sizeof blk);
    return sum ? sum : 1;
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
    /* netplay: only in a session hosted with codes, where every player has the same ones (net.c checks);
     * codes on one machine only would make the games go out of sync */
    if (net_active() && !net_gecko()) return;
    if (!loaded) load(0);
    for (int i = 0; i < ncodes; i++) {
        Code *c = &codes[i];
        int before = c->ntw, miss = c->missing;
        run(c, 0);
        if ((c->ntw != before || c->missing != miss) && needs_rebuild(c) && c->warned < 1000) {
            c->warned = 1000;
            fprintf(stderr, "gecko: %s changes the game's instructions, and this build doesn't have them compiled in: it works "
                            "in the codes build (the launcher's Cheats tab: Play with codes; it rebuilds it if needed)\n", c->name);
        }
    }
}

/* `mss --check-codes`: for the launcher, one line per code in gecko.ini: name, tab, what it is
 *   data      changes the game's data: works
 *   patch     changes instructions, all compiled into this build: works
 *   rebuild   changes instructions this build doesn't have: needs build-windows.bat again
 *   asm       runs its own PowerPC code: can't work */
int gecko_check_main(void) {
    load(1);
    for (int i = 0; i < ncodes; i++) {
        Code *c = &codes[i];
        run(c, 1);
        const char *what = c->asm_ ? "asm" : !c->ntw && !c->missing ? "data" : needs_rebuild(c) ? "rebuild" : "patch";
        printf("%s\t%s\n", c->name, what);
    }
    return 0;
}
