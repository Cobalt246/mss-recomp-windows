/* Controls: the bound actions (input.c) turned into what the game reads, one scheme at a time.
 *
 * The game has three Wii Remote schemes; each part of a match uses one of them, fed only from the
 * actions that belong to that part:
 *   batting, pitching   sideways scheme (2 tap / hold / release, 1, d-pad as seen held sideways)
 *   everything else     Nunchuk scheme (stick, A / B / Z, shake), so fielders and runners are yours and
 *                       Toy Field works
 *   menus               buttons and the pointer
 *
 * How the game is told: fn_8015BA5C ("control type of player n": 0 upright, 1 Nunchuk, 2 sideways) is
 * asked by the batting, pitching, fielding and running code. It is replaced here and answers per caller:
 * sideways to the batting and pitching code, Nunchuk to the rest. fn_8015AF04, which reads the style
 * byte itself on the per-frame input path, sees sideways (and no Nunchuk) while batting or pitching.
 * Which part is active follows from which code asked recently; the running code doesn't ask, it is
 * recognised by fn_8032D154 (reads the style byte while runners are controlled).
 *
 * All this is for players in control mode 1 (gamepad). Players with an emulated or a real Wii Remote
 * (modes 2 and 3) play the game's own schemes, picked in its Controls screen, as on a Wii; their
 * channels are left alone here. RT_CONTROLS=wii: every player as in mode 2 / 3. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "gpu.h"
#include "mod_api.h"
#include "input.h"
#include "names.h"

#define LIVE_SETTINGS 0x807956C0u   /* -> live per-player settings: style at +0x3A+p, Nunchuk at +0x3E+p */
#define STYLE_TABLE 0x8063B7F0u     /* the Controls screen's table: 4 x [style, guide, cursor] */

enum { WII_LEFT = 0x0001, WII_RIGHT = 0x0002, WII_DOWN = 0x0004, WII_UP = 0x0008, WII_PLUS = 0x0010,
       WII_2 = 0x0100, WII_1 = 0x0200, WII_B = 0x0400, WII_A = 0x0800, WII_MINUS = 0x1000, WII_HOME = 0x8000 };

/* callers of the control-type query, per part of a match (found by watching each practice lesson) */
static const u32 BAT_CALLERS[] = {0x800B9B34, 0x800BBA7C, 0x800BBEFC, 0x800BC094, 0x800BC1C8, 0x800BC8BC, 0x800BDEB4, 0x800BE77C};
static const u32 PITCH_CALLERS[] = {0x8015D3DC, 0x8015D620, 0x801647A4};
static const u32 FIELD_CALLERS[] = {0x800C8384, 0x800CE0E4, 0x800E5A58, 0x800E5C00, 0x80110D1C, 0x8011B288, 0x801225DC};
static const u32 RUN_CALLERS[] = {0x80157AA8, 0x80159190, 0x8032CFAC};
static const u32 MATCH_CALLERS[] = {0x8031335C, 0x800C8AFC};   /* every frame of a match, any part */
#define N(a) (sizeof a / sizeof *a)

extern const u32 g_fn_count;
extern const u32 g_fn_addr[];

static int own = -1;
int controls_own(void) {
    if (own < 0) own = !(ENV("RT_CONTROLS") && !strcmp(ENV("RT_CONTROLS"), "wii"));
    return own;
}
/* is the remote on channel ch driven by a mode 1 (gamepad) player? */
static int ours(int ch) { return controls_own() && ch >= 0 && ch < 4 && g_wii[ch].mode == MODE_GAMEPAD; }

/* ---------------------------------------------------------------- which part of the game */

enum { P_MENU, P_BAT, P_PITCH, P_FIELD, P_RUN };
static const char *PNAME[] = {"menu", "batting", "pitching", "fielding", "running"};
static u64 now, seen[4][5], seen_match[4];   /* per player (controller): in Toy Field the CPU pitches to you
                                              * while you field, so one "part" for everybody doesn't work */
#define RECENT(t) ((t) && now - (t) < 20)
static int last_specific(int pl) {
    int best = P_MENU;
    u64 t = 0;
    for (int p = P_BAT; p <= P_RUN; p++)
        if (seen[pl][p] > t) { best = p; t = seen[pl][p]; }
    return best;
}
/* the part of the game player pl is in: the part whose code asked last for them; it stays for as long
 * as the match does (the batting code, for one, doesn't ask every frame) and falls back to menus only
 * once no match code asks any more */
static int part_of(int pl) {
    int best = last_specific(pl);
    if (best == P_MENU) return RECENT(seen_match[pl]) ? P_FIELD : P_MENU;
    return RECENT(seen[pl][best]) || RECENT(seen_match[pl]) ? best : P_MENU;
}
static int local_player(void) { return wpad_channel_of(0); }
static int part(void) { return part_of(local_player()); }
/* a match is running but no batting / pitching / fielding / running code asks about this player:
 * replays, highlights, celebrations, scene changes */
static int cutscene(int pl) { return RECENT(seen_match[pl]) && !RECENT(seen[pl][last_specific(pl)]); }

static u32 fn_containing(u32 addr) {
    u32 lo = 0, hi = g_fn_count;
    while (hi - lo > 1) {
        u32 mid = (lo + hi) / 2;
        if (g_fn_addr[mid] <= addr) lo = mid; else hi = mid;
    }
    return g_fn_addr[lo];
}
static int in(const u32 *set, unsigned n, u32 fn) {
    for (unsigned i = 0; i < n; i++) if (set[i] == fn) return 1;
    return 0;
}
/* call site -> part (P_*), 5 = match, 6 = other; cached */
static int caller_part(u32 lr) {
    static struct { u32 lr; u8 p; } cache[512];
    static int n;
    for (int i = 0; i < n; i++) if (cache[i].lr == lr) return cache[i].p;
    u32 f = fn_containing(lr - 4);
    int p = in(BAT_CALLERS, N(BAT_CALLERS), f) ? P_BAT : in(PITCH_CALLERS, N(PITCH_CALLERS), f) ? P_PITCH
          : in(FIELD_CALLERS, N(FIELD_CALLERS), f) ? P_FIELD : in(RUN_CALLERS, N(RUN_CALLERS), f) ? P_RUN
          : in(MATCH_CALLERS, N(MATCH_CALLERS), f) ? 5 : 6;
    if (n < 512) { cache[n].lr = lr; cache[n].p = (u8)p; n++; }
    return p;
}

/* fn_8015BA5C(this, s8 player): control type */
void FN_fn_8015BA5C(CPU *c) {
    u32 live = mr32(LIVE_SETTINGS) + (u32)(s32)(s8)c->r[4];
    int p = caller_part(c->lr), pl = (s32)(s8)c->r[4] & 3;
    if (p <= P_RUN) seen[pl][p] = now;   /* (for every player: in a match or not) */
    else if (p == 5) seen_match[pl] = now;
    if (!ours(pl)) { c->r[3] = mr8(live + 0x3A) ? 2 : mr8(live + 0x3E) ? 1 : 0; return; }   /* as the game has it */
    if (ENV("RT_CTLQLOG")) {   /* debug: who asks, for which player */
        static u32 lastlr[64]; static int nl;
        u32 key = c->lr ^ ((u32)pl << 30);
        int known = 0;
        for (int i = 0; i < nl; i++) if (lastlr[i] == key) known = 1;
        if (!known && nl < 64) { lastlr[nl++] = key; fprintf(stderr, "ctlq: frame %llu lr %08X fn %08X player %d kind %d\n",
                                                                 (unsigned long long)g_gpu.frames, c->lr, fn_containing(c->lr - 4), pl, p); }
    }
    if (p == 6) p = part_of(pl);   /* any other code (star swing / pitch, curves, changeup, stealing while batting ...):
                               * the scheme of the part being played, as a real player's remote would be */
    c->r[3] = p == P_BAT || p == P_PITCH ? 2 : 1;
}

static int sideways_part(int pl) { int p = part_of(pl); return ours(pl) && (p == P_BAT || p == P_PITCH); }

/* fn_8015AF04 reads the style (and Nunchuk) bytes itself on the per-frame input path: the players
 * batting or pitching see the sideways style and no Nunchuk */
static int sideways_while(CPU *c, void *user) {
    int any = 0;
    for (int p = 0; p < 4; p++) any |= sideways_part(p);
    if (!any) return 0;   /* run as it is */
    u32 live = mr32(LIVE_SETTINGS);
    u8 saved[8];
    for (int i = 0; i < 8; i++) saved[i] = mr8(live + 0x3A + i);
    for (int p = 0; p < 4; p++) if (sideways_part(p)) { mw8(live + 0x3A + p, 1); mw8(live + 0x3E + p, 0); }
    void rt_call_original(CPU *c, u32 addr);
    rt_call_original(c, (u32)(uintptr_t)user);
    for (int i = 0; i < 8; i++) mw8(live + 0x3A + i, saved[i]);
    return 1;
}
/* the running code doesn't say for whom: the batting side's players (the batter becomes a runner) */
static int running(CPU *c, void *user) {
    (void)c; (void)user;
    for (int pl = 0; pl < 4; pl++) {
        int p = last_specific(pl);
        if (p == P_BAT || p == P_RUN) seen[pl][P_RUN] = now;
    }
    return 0;
}

/* fn_8015C3D0(this, player): the Nunchuk stick's direction as a gate on moving the batter / pitcher
 * (2 left, 1 right, +4 / +8 up / down); with a sideways remote (stick at rest) it answers 3, "either
 * way". While batting or pitching the d-pad alone moves them, as on a sideways remote: pushing the stick
 * as well made the game see a "return to the middle" press when moving left from the right. */
static int stick_gate(CPU *c, void *user) {
    (void)user;
    if (!sideways_part((s32)(s8)c->r[4] & 3)) return 0;
    c->r[3] = 3;
    return 1;
}

/* KPADRead(chan, KPADStatus *buf, len) -> samples: the pointer is exactly where the mouse / stick put it.
 * KPAD smooths and lags the position it computes from the sensor-bar dots (a Wii Remote shakes in the
 * hand); a mouse doesn't need that. KPADStatus is 0x84 bytes: pos at +0x20 / +0x24, dpd_valid at +0x5E. */
static int exact_pointer(CPU *c, void *user) {
    (void)user;
    s32 chan = (s32)c->r[3];
    u32 buf = c->r[4];
    void rt_call_original(CPU *c, u32 addr);
    rt_call_original(c, 0x805FCE10u);
    s32 n = (s32)c->r[3];
    if (chan < 0 || chan > 3 || !(g_wii[chan].flags & WF_IR)) return 1;   /* real remotes: KPAD's own pointer */
    for (s32 i = 0; i < n && i < 16; i++) {
        u32 st = buf + 0x84 * (u32)i;
        if ((s8)mr8(st + 0x5E) <= 0) continue;   /* KPAD doesn't see the pointer (off screen) */
        mw32(st + 0x20, f2u(g_wii[chan].ir_x));
        mw32(st + 0x24, f2u(g_wii[chan].ir_y));
    }
    return 1;
}

void controls_init(void) {
    input_init();
    int rt_hook(u32 addr, MssHook fn, void *user);
    if (!ENV("RT_POINTER_SMOOTH")) rt_hook(0x805FCE10u, exact_pointer, NULL);
    if (!controls_own()) return;
    if (rt_hook(0x8015AF04u, sideways_while, (void *)(uintptr_t)0x8015AF04u) || rt_hook(0x8032D154u, running, NULL) ||
        rt_hook(0x8015C3D0u, stick_gate, NULL))
        fprintf(stderr, "controls: could not hook the game's input path\n");
}

/* ---------------------------------------------------------------- actions -> Wii Remote + Nunchuk */

static int pressed_now(int pl, Action a) {   /* held this tick, not last tick */
    static u8 was[4][ACT_COUNT];
    int v = input_pressed_p(pl, a), p = v && !was[pl][a];
    was[pl][a] = (u8)v;
    return p;
}

/* is the player on channel ch in a menu outside a match (the main menu, a mode's setup ...)? The pause
 * menu doesn't count: the match's player-input object (*(r13 - 5536), what the pitching and batting code
 * hand to the control-type query) only exists during a match, paused or not; the game reads a sideways
 * remote's d-pad in its pause menu itself. */
#define MATCH_INPUT 0x80794C20u
int controls_in_menu(int ch) { return part_of(ch & 3) == P_MENU && mr32(MATCH_INPUT) == 0; }

/* once per retrace, before the players' remotes are built */
void controls_begin_tick(void) {
    now++;
    if (ENV("RT_CUTLOG")) {   /* debug: how long since each kind of code last asked about player 1 */
        static u64 last;
        if (now - last >= 30) {
            last = now;
            fprintf(stderr, "cut: frame %llu bat %llu pitch %llu field %llu run %llu match %llu\n", (unsigned long long)g_gpu.frames,
                    (unsigned long long)(seen[0][P_BAT] ? now - seen[0][P_BAT] : 0), (unsigned long long)(seen[0][P_PITCH] ? now - seen[0][P_PITCH] : 0),
                    (unsigned long long)(seen[0][P_FIELD] ? now - seen[0][P_FIELD] : 0), (unsigned long long)(seen[0][P_RUN] ? now - seen[0][P_RUN] : 0),
                    (unsigned long long)(seen_match[0] ? now - seen_match[0] : 0));
        }
    }
    if (!controls_own()) return;
    /* the mode 1 players' style setting stays upright (the Controls screen can't change it): only this
     * file picks their schemes */
    u32 live = mr32(LIVE_SETTINGS);
    for (int ch = 0; ch < 4; ch++) {
        if (!ours(ch)) continue;
        mw8(STYLE_TABLE + 3 * ch, 0);
        if (live >= 0x80000000u && live < 0x81800000u) mw8(live + 0x3A + ch, 0);
    }
}

/* mode 1: player pl's bound actions as the remote on channel ch gets them this retrace */
void controls_tick(int pl, int ch, ControlsOut *out) {
    memset(out, 0, sizeof *out);
    int p = controls_own() ? part_of(ch) : P_MENU;
    static int last_p[4] = {-1, -1, -1, -1};
    if (p != last_p[ch] && ENV("RT_CTLLOG")) fprintf(stderr, "controls: player %d %s (frame %llu)\n", pl + 1, PNAME[p], (unsigned long long)g_gpu.frames);
    last_p[ch] = p;
    u16 b = 0;
    float sx = 0, sy = 0;   /* Nunchuk stick, -1..1, +y down */
    int shake = 0;
#define V(a) input_value_p(pl, ACT_##a)
#define HELD(a) input_pressed_p(pl, ACT_##a)

    /* everywhere */
    if (HELD(PAUSE)) b |= WII_PLUS;
    if (HELD(MINUS)) b |= WII_MINUS;
    if (HELD(HOME)) b |= WII_HOME;
    if (HELD(WII_A)) b |= WII_A;
    if (HELD(WII_B)) b |= WII_B;
    if (HELD(WII_1)) b |= WII_1;
    if (HELD(WII_2)) b |= WII_2;
    if (HELD(WII_C)) out->nc_c = 1;
    if (HELD(WII_Z)) out->nc_z = 1;
    if (pressed_now(pl, ACT_WII_SHAKE)) shake = 1;

    switch (p) {
    case P_MENU:
        if (HELD(MENU_CONFIRM)) b |= WII_A;
        if (HELD(MENU_BACK)) b |= WII_B;
        if (HELD(MENU_UP)) b |= WII_UP;
        if (HELD(MENU_DOWN)) b |= WII_DOWN;
        if (HELD(MENU_LEFT)) b |= WII_LEFT;
        if (HELD(MENU_RIGHT)) b |= WII_RIGHT;
        /* character select: star player on 2 (C with a Nunchuk), special ability on 1 (Z) */
        if (HELD(MENU_STAR)) { b |= WII_2; out->nc_c = 1; }
        if (HELD(MENU_ABILITY)) { b |= WII_1; out->nc_z = 1; }
        out->ptr_dx = V(POINTER_RIGHT) - V(POINTER_LEFT);
        out->ptr_dy = V(POINTER_DOWN) - V(POINTER_UP);
        /* the Nunchuk stick is there too, as on a Wii: Toy Field's fielders move with it during the slots
         * and the pitch, when no game code asks which scheme is in use */
        sx = V(FIELD_RIGHT) - V(FIELD_LEFT);
        sy = V(FIELD_DOWN) - V(FIELD_UP);
        break;
    /* sideways scheme: the remote's d-pad as the player holding it sideways sees it (top pointing left):
     * left = remote Up, right = remote Down, up = remote Right, down = remote Left */
    case P_BAT:
        /* a star swing is 1 + 2 held together (fn_800BE288): the star button only adds 1 to a swing */
        if (HELD(BAT_SWING)) b |= HELD(BAT_STAR) ? WII_1 | WII_2 : WII_2;
        if (HELD(BAT_BUNT)) b |= WII_1;
        if (HELD(BAT_LEFT)) b |= WII_UP;
        if (HELD(BAT_RIGHT)) b |= WII_DOWN;
        if (HELD(BAT_CENTER)) b |= WII_LEFT;
        /* stealing (fn_80157724): mash 1 with the d-pad toward the base (up 2nd, left 3rd, down home) */
        if (HELD(BAT_STEAL)) b |= WII_1;
        if (HELD(BAT_STEAL_2ND)) b |= WII_RIGHT;
        if (HELD(BAT_STEAL_3RD)) b |= WII_UP;
        if (HELD(BAT_STEAL_HOME)) b |= WII_LEFT;
        break;
    case P_PITCH:
        if (HELD(PITCH_THROW)) b |= WII_2;
        if (HELD(PITCH_STAR)) b |= WII_1;   /* fn_80163F24: 1 held as the pitch starts = star pitch */
        /* fn_8015D620 moves the pitcher while the (sideways) d-pad direction is held; its stick gate
         * fn_8015C3D0 answers "either way" here (stick_gate) */
        if (HELD(PITCH_LEFT)) b |= WII_UP;
        if (HELD(PITCH_RIGHT)) b |= WII_DOWN;
        if (HELD(PITCH_CURVE_LEFT)) b |= WII_UP;
        if (HELD(PITCH_CURVE_RIGHT)) b |= WII_DOWN;
        if (HELD(PITCH_CHANGEUP)) b |= WII_RIGHT;
        if (HELD(PITCH_CENTER)) b |= WII_LEFT;
        break;
    /* Nunchuk scheme */
    case P_FIELD:
        sx = V(FIELD_RIGHT) - V(FIELD_LEFT);
        sy = V(FIELD_DOWN) - V(FIELD_UP);
        if (pressed_now(pl, ACT_FIELD_THROW) | pressed_now(pl, ACT_FIELD_DASH)) shake = 1;
        if (HELD(FIELD_JUMP)) b |= WII_A;
        if (HELD(FIELD_ATTACK)) b |= WII_B;
        if (HELD(FIELD_SWAP)) out->nc_z = 1;
        break;
    case P_RUN:
        sx = V(RUN_RIGHT) - V(RUN_LEFT);
        sy = V(RUN_DOWN) - V(RUN_UP);
        if (HELD(RUN_ADVANCE)) b |= WII_A;
        if (HELD(RUN_RETURN)) b |= WII_B;
        if (pressed_now(pl, ACT_RUN_DASH)) shake = 1;
        break;
    }
    /* the co-op cheer at an RBI Chance: a shake (the Wii Remote / Nunchuk schemes) and a tap of 1 (sideways); the
     * teammate isn't batting, so this works in any part */
    static u8 cheer_tap[4];
    if (pressed_now(pl, ACT_BAT_CHEER)) { shake = 1; cheer_tap[pl] = 3; }   /* a tap of 1 per press (a rhythm game), not held */
    if (cheer_tap[pl]) { b |= WII_1; cheer_tap[pl]--; }
    if (controls_own() && cutscene(ch)) {   /* any button skips (the game wants A) */
        static const Action ANY[] = {ACT_FIELD_JUMP, ACT_FIELD_THROW, ACT_FIELD_DASH, ACT_FIELD_ATTACK, ACT_BAT_SWING, ACT_BAT_BUNT,
                                     ACT_PITCH_THROW, ACT_RUN_ADVANCE, ACT_RUN_RETURN, ACT_RUN_DASH, ACT_MENU_CONFIRM, ACT_MENU_BACK};
        for (unsigned i = 0; i < sizeof ANY / sizeof *ANY; i++) if (input_pressed_p(pl, ANY[i])) b |= WII_A;
    }
    if (p != P_MENU) {   /* items, any part of a match */
        out->ptr_dx = V(ITEM_AIM_RIGHT) - V(ITEM_AIM_LEFT);
        out->ptr_dy = V(ITEM_AIM_DOWN) - V(ITEM_AIM_UP);
        if (HELD(ITEM_FIRE)) out->nc_z = 1;
    }
#undef V
#undef HELD
    out->buttons = b;
    out->nc_x = sx < -1 ? -1 : sx > 1 ? 1 : sx;
    out->nc_y = sy < -1 ? -1 : sy > 1 ? 1 : sy;
    out->shake = shake;
}

int controls_nunchuk(void) { return controls_own(); }   /* a Nunchuk is always attached in our scheme */

/* ---------------------------------------------------------------- on-screen button icons */

/* the actions a Wii Remote / Nunchuk button icon stands for in the part of the game being played (the
 * inverse of controls_tick); the d-pad icon gets the movement actions (2: left, right; 4: up, down,
 * left, right). Falls back to the plain Wii-button action. Returns how many were written. */
int controls_glyph_actions(int icon, int out[4]) {
    int p = controls_own() ? part() : P_MENU, n = 0;
#define ONE(a) (out[0] = ACT_##a, 1)
    switch (icon) {
    case GI_A: n = p == P_MENU ? ONE(MENU_CONFIRM) : p == P_FIELD ? ONE(FIELD_JUMP) : p == P_RUN ? ONE(RUN_ADVANCE) : 0; break;
    case GI_B: n = p == P_MENU ? ONE(MENU_BACK) : p == P_FIELD ? ONE(FIELD_ATTACK) : p == P_RUN ? ONE(RUN_RETURN) : 0; break;
    case GI_1: n = p == P_BAT ? ONE(BAT_BUNT) : p == P_PITCH ? ONE(PITCH_STAR) : p == P_MENU ? ONE(MENU_ABILITY) : 0; break;
    case GI_2: n = p == P_BAT ? ONE(BAT_SWING) : p == P_PITCH ? ONE(PITCH_THROW) : p == P_MENU ? ONE(MENU_STAR) : 0; break;
    case GI_Z: n = p == P_FIELD ? ONE(FIELD_SWAP) : p != P_MENU ? ONE(ITEM_FIRE) : ONE(MENU_ABILITY); break;
    case GI_C: n = p == P_MENU ? ONE(MENU_STAR) : 0; break;
    case GI_SHAKE: n = p == P_FIELD ? ONE(FIELD_THROW) : p == P_RUN ? ONE(RUN_DASH) : 0; break;
    case GI_PLUS: n = ONE(PAUSE); break;
    case GI_MINUS: n = ONE(MINUS); break;
    case GI_HOME: n = ONE(HOME); break;
    case GI_DPAD: {
        static const int Q[][4] = {
            [P_MENU] = {ACT_MENU_UP, ACT_MENU_DOWN, ACT_MENU_LEFT, ACT_MENU_RIGHT},
            [P_BAT] = {ACT_BAT_LEFT, ACT_BAT_RIGHT},
            [P_PITCH] = {ACT_PITCH_LEFT, ACT_PITCH_RIGHT},
            [P_FIELD] = {ACT_FIELD_UP, ACT_FIELD_DOWN, ACT_FIELD_LEFT, ACT_FIELD_RIGHT},
            [P_RUN] = {ACT_RUN_UP, ACT_RUN_DOWN, ACT_RUN_LEFT, ACT_RUN_RIGHT}};
        n = p == P_BAT || p == P_PITCH ? 2 : 4;
        memcpy(out, Q[p], sizeof Q[p]);
        break;
    }
    }
#undef ONE
    if (n) return n;
    static const int WII[] = {[GI_A] = ACT_WII_A, [GI_B] = ACT_WII_B, [GI_1] = ACT_WII_1, [GI_2] = ACT_WII_2,
                              [GI_C] = ACT_WII_C, [GI_Z] = ACT_WII_Z, [GI_SHAKE] = ACT_WII_SHAKE};
    if (icon < (int)N(WII) && WII[icon]) { out[0] = WII[icon]; return 1; }
    return 0;
}
