/* Wii Remote: the Bluetooth stack (WUD/BTE) is skipped; WPAD's public API is answered from host
 * input. Each retrace every player's input becomes a WiiFrame for their channel (player n on channel
 * n), by their control mode (input.h): 1 our schemes (controls.c), 2 an emulated remote bound like an
 * emulator's, 3 a real Wii Remote (wiimote_hid.c). The KPAD library above runs as recompiled code. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "runtime.h"
#include "gpu.h"
#include "names.h"
#include "input.h"

#define HLE(name) void FN_##name(CPU *c)
#define STUB(name, val) HLE(name) { c->r[3] = (u32)(val); }

HostPad g_pad = {.acc_z = 1.0f, .rest_z = 1.0f, .ir_valid = 1};

static u32 connect_cb[4], ext_cb[4], sampling_cb[4], fmt[4];
static int announced[4], ext_announced[4];
WiiFrame g_wii[4];
/* player n's remote is on channel n; in netplay only player 1 plays here, on this machine's channel */
int wpad_channel_of(int pl) { return net_active() ? (pl == 0 ? net_local_channel() : -1) : pl & 3; }
#define WPAD_DEV_FREESTYLE 1

/* a swing / throw / shake being played on a channel's accelerometer */
typedef struct { int t, gesture; } Swing;
static Swing sw[4];

/* scripted input for testing without a window: RT_INPUT="from-to:KEYS;..." in retrace ticks
 * (60 per second). KEYS: A B 1 2 + - H (home) U D L R (d-pad), S (swing), K (shake), T / Y (pitch up / down),
 * P / Q (hold pointing up / down), @x,y (point at x,y in -1..1), Nunchuk (RT_NUNCHUK=1):
 * < > ^ v stick, Z / C buttons; e.g. "2200-2205:A" */
static u64 ticks;
static void scripted_input(void) {
    const char *s = ENV("RT_INPUT");
    if (!s) return;
    u16 b = 0;
    int swing = 0, pose = 0, ptr = 0, nx = 0, ny = 0, nz = 0, ncb = 0;
    float px = 0, py = 0;
    while (*s) {
        unsigned long a = strtoul(s, (char **)&s, 10), z = a;
        if (*s == '-') z = strtoul(s + 1, (char **)&s, 10);
        if (*s == ':') s++;
        /* RT_INPUT_FRAMES=1: times are presented frames (as in RT_FRAMES dumps), not retrace ticks */
        u64 now = ENV("RT_INPUT_FRAMES") ? g_gpu.frames : ticks;
        int on = now >= a && now <= z;
        for (; *s && *s != ';'; s++) {
            if (*s == '@') {   /* @x,y: point at x,y (-1..1) */
                float x = strtof(s + 1, (char **)&s), y = 0;
                if (*s == ',') y = strtof(s + 1, (char **)&s);
                if (on) { ptr = 1; px = x; py = y; }
                s--;
                continue;
            }
            if (!on) continue;
            switch (*s) {
            case 'A': b |= 0x0800; break; case 'B': b |= 0x0400; break;
            case '1': b |= 0x0200; break; case '2': b |= 0x0100; break;
            case '+': b |= 0x0010; break; case '-': b |= 0x1000; break;
            case 'H': b |= 0x8000; break;
            case 'U': b |= 0x0008; break; case 'D': b |= 0x0004; break;
            case 'L': b |= 0x0001; break; case 'R': b |= 0x0002; break;
            case 'S': swing = 1; break;
            case 'K': swing = 2; break; case 'T': swing = 3; break; case 'Y': swing = 4; break;
            default: if (*s >= 'a' && *s <= 'n') swing = 5 + (*s - 'a'); break;   /* probe bursts */
            case 'P': pose = 1; break; case 'Q': pose = -1; break;
            case '<': nx = -1; break; case '>': nx = 1; break; case '^': ny = -1; break; case 'v': ny = 1; break;
            case 'Z': nz = 1; break; case 'C': ncb = 1; break;
            }
        }
        if (*s == ';') s++;
    }
    g_pad.buttons = b;
    g_pad.nc_x = (float)nx; g_pad.nc_y = (float)ny; g_pad.nc_z = nz; g_pad.nc_c = ncb;
    /* pointer, -1..1; without RT_IR it points off-screen so scripts navigate with the d-pad */
    g_pad.ir_valid = ENV("RT_IR") && sscanf(ENV("RT_IR"), "%f,%f", &g_pad.ir_x, &g_pad.ir_y) == 2;
    if (ptr) { g_pad.ir_valid = 1; g_pad.ir_x = px; g_pad.ir_y = py; }
    /* P / Q: hold the remote pointing up / down (gravity along the remote's length) instead of flat */
    g_pad.rest_y = (float)pose; g_pad.rest_z = pose ? 0.0f : 1.0f;
    Swing *w = &sw[wpad_channel_of(0) & 3];
    static int swing_was;   /* once per tap, like a bound button */
    if (swing && swing != swing_was) { w->t = 1; w->gesture = swing - 1; }
    swing_was = swing;
}

/* The motions, as a real Wii Remote's accelerometer reports them at 200 Hz (3-4 samples a retrace), in WPAD's units
 * (about 104 per g; +-512 is as far as the sensor goes). Recorded from a real remote in Dolphin by the
 * Super Sluggers Patch (https://github.com/Wii-Patches/Super-Sluggers-Patch, MIT License, (c) 2026
 * quatric; tools/sluggers.py), which replays them the same way for Classic and GameCube controllers.
 * The game's own gesture code then sees a real swing, shake or pitch. While one plays it replaces the
 * accelerometer (tilt included); the remote at rest reads (0, 0, 104). */
typedef struct { s16 x, y, z; } Sample;
#define REST {0, 0, 104}
static const Sample g_swing[] = {{-512, 366, 404}, {-512, 510, 508}, {-512, 510, 508}, {-512, 510, 508}, {-512, 510, 508},
    {-512, 510, 508}, {-512, 366, 404}, {-512, 180, 252}, REST, REST, REST, {511, -190, -48}, {511, -374, -200},
    {511, -190, -48}, REST, REST, REST, REST, REST, REST};
static const Sample g_shake[] = {{511, 0, 104}, {511, 0, 104}, {511, 0, 104}, {-512, 0, 104}, {-512, 0, 104}, {-512, 0, 104},
    {511, 0, 104}, {511, 0, 104}, {511, 0, 104}, {-512, 0, 104}, {-512, 0, 104}, {-512, 0, 104}};
static const Sample g_pitch_up[] = {{18, -4, 100}, {138, -32, 508}, {172, -38, 508}, {68, -16, 508}, {-226, 50, 508},
    {-512, 168, 508}, {-512, 232, 508}, {-512, 256, 508}, {-512, 232, 508}, {-512, 152, 508}, {-79, 16, 68},
    {511, -160, -216}, {511, -350, -264}, {511, -164, -112}, REST, REST, REST, REST};
#define N(a) (int)(sizeof a / sizeof *a)
enum { G_SWING, G_SHAKE, G_PITCH_UP, G_PITCH_DOWN, G_PROBE };   /* G_PROBE + 0..13: RT_INPUT a-n */
/* sample i of gesture g (0: past its end); the pitch down (the throw) is the pitch up played backwards,
 * then at rest (found by the patch's search) */
static int gesture_sample(int g, int i, float acc[3]) {
    const Sample *s = NULL;
    if (g == G_SWING && i < N(g_swing)) s = &g_swing[i];
    else if (g == G_SHAKE && i < N(g_shake)) s = &g_shake[i];
    else if (g == G_PITCH_UP && i < N(g_pitch_up)) s = &g_pitch_up[i];
    else if (g == G_PITCH_DOWN && i < 18) { static const Sample rest = REST; s = i < 14 ? &g_pitch_up[13 - i] : &rest; }   /* the windup backwards */
    if (!s) return 0;
    acc[0] = s->x / 100.0f; acc[1] = s->y / 100.0f; acc[2] = s->z / 100.0f;   /* (x100 again below) */
    return 1;
}
#undef N
void wpad_start_swing(void) { Swing *w = &sw[wpad_channel_of(0) & 3]; w->t = 1; w->gesture = G_SWING; }
void wpad_start_gesture(int g) { Swing *w = &sw[wpad_channel_of(0) & 3]; w->t = 1; w->gesture = g; }
/* the accelerometer this retrace (g): the resting pose, or the gesture being played */
static void motion(Swing *s, const float rest[3], float acc[3]) {
    acc[0] = rest[0]; acc[1] = rest[1]; acc[2] = rest[2];
    if (!s->t) return;
    int i = s->t - 1;
    if (s->gesture >= G_PROBE) {   /* probe: a 3 g bell-shaped burst along one sign combination of x, y, z */
        static const float bell[] = {0.2f, 0.5f, 0.8f, 1.0f, 1.0f, 0.8f, 0.5f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
        int m = s->gesture - G_PROBE;
        float b = 3.0f * bell[i];
        if (m < 8) {   /* a-h: diagonals */
            acc[0] += m & 1 ? -b : b; acc[1] += m & 2 ? -b : b; acc[2] += m & 4 ? -b : b;
        } else {       /* i-n: +x -x +y -y +z -z */
            acc[(m - 8) / 2] += (m - 8) & 1 ? -b : b;
        }
        if (++s->t > (int)(sizeof bell / sizeof *bell)) s->t = 0;
        return;
    }
    if (!gesture_sample(s->gesture, i, acc)) { s->t = 0; return; }
    s->t++;
}

static float clamp1(float v) { return v < -1 ? -1 : v > 1 ? 1 : v; }

/* accelerometer samples per retrace at 200 Hz: 3, 3, 4, ... (10 every 3 retraces) */
static int samples_this_retrace(void) { return (int)((ticks + 1) * 10 / 3 - ticks * 10 / 3); }
static u8 cur_sample[4];   /* which of a channel's samples WPADRead gives (wpad_tick sets it per sampling callback) */

/* player pl's remote (on channel ch) this retrace, as the game will read it */
static float pptr[4][2];   /* pointers of players without the mouse */
static void build_frame(int pl, int ch, WiiFrame *f) {
    memset(f, 0, sizeof *f);
    int mode = input_player_mode(pl);
    f->mode = (u8)mode;
    if (mode == MODE_OFF) return;
    if (mode == MODE_REAL) {
        int idx = input_player_wiimote(pl);
        if (wiimote_hid_frame(idx, f)) f->flags |= WF_PRESENT;
        f->mode = MODE_REAL;
        wiimote_hid_set(idx, g_motor[ch], ch + 1);
        return;
    }
    f->flags = WF_PRESENT;
    u16 btn = 0;
    float nx = 0, ny = 0, pdx = 0, pdy = 0, rest[3] = {0, 0, 1};
    int nc = 0, nz = 0, shake = 0, nunchuk = 1, gesture = 0;
    {   /* MODE_WIIMOTE: the buttons themselves */
#define V(a) input_value_p(pl, ACT_##a)
#define H(a) input_pressed_p(pl, ACT_##a)
        static const struct { Action a; u16 bit; } B[] = {
            {ACT_WM_A, 0x0800}, {ACT_WM_B, 0x0400}, {ACT_WM_1, 0x0200}, {ACT_WM_2, 0x0100}, {ACT_WM_PLUS, 0x0010},
            {ACT_WM_MINUS, 0x1000}, {ACT_WM_HOME, 0x8000}, {ACT_WM_UP, 0x0008}, {ACT_WM_DOWN, 0x0004},
            {ACT_WM_LEFT, 0x0001}, {ACT_WM_RIGHT, 0x0002}};
        for (unsigned i = 0; i < sizeof B / sizeof *B; i++) if (input_pressed_p(pl, B[i].a)) btn |= B[i].bit;
        /* "Rotate the d-pad" (as Dolphin's Toggle Sideways): each press switches between upright and the
         * remote held sideways (top to the left), where the d-pad you press up is the remote's Right,
         * right its Down, down its Left, left its Up. Starts upright. */
        static u8 sideways[4], rot_was[4];
        int rot = input_pressed_p(pl, ACT_WM_ROTATE);
        if (rot && !rot_was[pl]) {
            sideways[pl] ^= 1;
            char msg[48];
            snprintf(msg, sizeof msg, "Player %d D-Pad: %s", ch + 1, sideways[pl] ? "Sideways" : "Upright");   /* the game's player (netplay: yours) */
            fprintf(stderr, "input: %s\n", msg);
            void window_osd(const char *text);
            window_osd(msg);
        }
        rot_was[pl] = (u8)rot;
        if (sideways[pl]) {
            u16 d = btn & 0x000F;   /* left 1, right 2, down 4, up 8 */
            btn = (u16)((btn & ~0x000F) | (d & 0x0008 ? 0x0002 : 0) | (d & 0x0002 ? 0x0004 : 0) | (d & 0x0004 ? 0x0001 : 0) | (d & 0x0001 ? 0x0008 : 0));
        }
        nc = H(NC_C); nz = H(NC_Z);
        nx = V(NC_RIGHT) - V(NC_LEFT);
        ny = V(NC_DOWN) - V(NC_UP);
        pdx = V(WM_POINT_RIGHT) - V(WM_POINT_LEFT);
        pdy = V(WM_POINT_DOWN) - V(WM_POINT_UP);
        /* motions (as the Super Sluggers Patch does them): swing, pitch up and pitch down play once per
         * press (one pressed while another plays goes next); shake goes on while held */
        static u8 was[4][4];
        static s8 next[4] = {-1, -1, -1, -1};
        int m[4] = {H(WM_SWING), H(WM_SHAKE), H(WM_PITCH_UP), H(WM_THROW)};
        static const int gid[4] = {G_SWING, G_SHAKE, G_PITCH_UP, G_PITCH_DOWN};
        for (int k = 0; k < 4; k++) {
            if (m[k] && (!was[pl][k] || gid[k] == G_SHAKE)) next[pl] = (s8)gid[k];
            was[pl][k] = (u8)m[k];
        }
        if (next[pl] >= 0 && !sw[ch].t) { shake = 1; gesture = next[pl]; next[pl] = -1; }
        /* tilt: gravity turned toward the tilted axis, up to 90 degrees */
        float tx = clamp1(V(WM_TILT_RIGHT) - V(WM_TILT_LEFT)), ty = clamp1(V(WM_TILT_UP) - V(WM_TILT_DOWN));
        rest[0] = sinf(tx * 1.5708f); rest[1] = sinf(ty * 1.5708f);
        float z2 = 1 - rest[0] * rest[0] - rest[1] * rest[1];
        rest[2] = z2 > 0 ? sqrtf(z2) : 0;
        nunchuk = input_player_nunchuk(pl);
#undef V
#undef H
    }
    /* the pointer: the mouse's player moves it with the mouse too */
    float *px, *py;
    int valid = 1;
    if (input_player_mouse(pl) || (pl == 0 && !input_player_mouse(1) && !input_player_mouse(2) && !input_player_mouse(3))) {
        px = &g_pad.ir_x; py = &g_pad.ir_y;
        if (pdx || pdy) g_pad.ir_valid = 1;
        valid = g_pad.ir_valid;
    } else { px = &pptr[pl][0]; py = &pptr[pl][1]; }
    if (pdx || pdy) { *px = clamp1(*px + pdx * 0.035f); *py = clamp1(*py + pdy * 0.035f); }
    /* controller motion (input.c): its accelerometer samples below, its gyro moves the pointer */
    int n = samples_this_retrace();
    float macc[4][3], mptr[2];
    int moving = mode == MODE_WIIMOTE && input_motion(pl, n, macc, mptr);
    if (moving && (mptr[0] || mptr[1])) {
        *px = clamp1(*px + mptr[0]); *py = clamp1(*py + mptr[1]);
        if (px == &g_pad.ir_x) g_pad.ir_valid = 1;
        valid = 1;
    }
    if (valid) { f->flags |= WF_IR; f->ir_x = *px; f->ir_y = *py; }
    if (pl == 0) {   /* scripted input (RT_INPUT), mods and the Linux Wii Remote drive player 1's remote too */
        btn |= g_pad.buttons | g_wm.buttons;
        nx += g_pad.nc_x; ny += g_pad.nc_y; nc |= g_pad.nc_c; nz |= g_pad.nc_z;
        if (g_pad.rest_y || g_pad.rest_z != 1.0f) { rest[0] = 0; rest[1] = g_pad.rest_y; rest[2] = g_pad.rest_z; }
        if (ENV("RT_NUNCHUK") || g_wm.nunchuk) nunchuk = 1;
        if (g_wm.nunchuk) { nx += g_wm.nc_x; ny += g_wm.nc_y; nc |= g_wm.nc_c; nz |= g_wm.nc_z; }
    }
    if (shake && !sw[ch].t) { sw[ch].t = 1; sw[ch].gesture = gesture; }
    /* the accelerometer at 200 Hz, as Dolphin's emulated remote reports it (the motions were recorded at
     * that rate): 3 or 4 samples this retrace, each its own step of the motion */
    float acc[3];
    for (int i = 0; i < n; i++) {
        int t0 = sw[ch].t, g0 = sw[ch].gesture;
        motion(&sw[ch], rest, acc);
        if (ENV("RT_SWLOG") && t0) fprintf(stderr, "swing ch%d t%d g%d acc %.2f %.2f %.2f (tick %llu.%d)\n", ch, t0, g0, acc[0], acc[1], acc[2], (unsigned long long)ticks, i);
        if (moving && !t0) { acc[0] = macc[i][0]; acc[1] = macc[i][1]; acc[2] = macc[i][2]; }
        else if (pl == 0 && g_wm.present && g_wm.have_accel && !t0) { acc[0] = g_wm.acc[0] / 100.0f; acc[1] = g_wm.acc[1] / 100.0f; acc[2] = g_wm.acc[2] / 100.0f; }
        for (int k = 0; k < 3; k++) f->accs[i][k] = (s16)(acc[k] * 100);
    }
    f->nacc = (u8)n;
    if (pl == 0) {   /* mods' input callbacks: player 1's remote as the game will read it (bindings, motion, pointer) */
        int nunchuk_now = nunchuk;
        float was[3] = {acc[0], acc[1], acc[2]};
        mod_input_pad(&btn, acc, f, &nx, &ny, &nc, &nz, &nunchuk_now);
        nunchuk = nunchuk_now;
        if (acc[0] != was[0] || acc[1] != was[1] || acc[2] != was[2])   /* a mod set the motion: all of this retrace */
            for (int i = 0; i < n; i++) for (int k = 0; k < 3; k++) f->accs[i][k] = (s16)(acc[k] * 100);
        g_pad.acc_x = acc[0]; g_pad.acc_y = acc[1]; g_pad.acc_z = acc[2]; g_pad.swing_t = sw[ch].t;
    }
    for (int k = 0; k < 3; k++) f->acc[k] = (s16)(acc[k] * 100);
    if (nunchuk) {
        f->flags |= WF_NUNCHUK;
        if (nz) btn |= 0x2000;   /* WPAD_BUTTON_Z */
        if (nc) btn |= 0x4000;   /* WPAD_BUTTON_C */
        f->nc_x = (s8)(clamp1(nx) * 100);
        f->nc_y = (s8)(-clamp1(ny) * 100);   /* stick up is +y */
    }
    f->buttons = btn;
}

/* called on every VI retrace (interrupt context) */
void watch_tick(u64 ticks);
void mod_frame(void);
void wpad_tick(CPU *c) {
    ticks++;
    mod_frame();
    watch_tick(ticks);
    scripted_input();
    gecko_tick();   /* Gecko codes (gecko.c), as the Wii's code handler runs them at each retrace */
    if (ENV("RT_STYLE"))   /* debug: force every player's control style (0 upright, 1 sideways) in the Controls table */
        for (int p = 0; p < 4; p++) mw8(0x8063B7F0u + 3 * p, (u8)atoi(ENV("RT_STYLE")));
    wiimote_poll();
    if (net_active()) {   /* our player 1's frame goes to everybody; every channel's frame comes back */
        WiiFrame local;
        build_frame(0, net_local_channel(), &local);
        net_tick(ticks, &local, g_wii);
    } else
        for (int pl = 0; pl < 4; pl++) build_frame(pl, wpad_channel_of(pl), &g_wii[wpad_channel_of(pl)]);
    for (int ch = 0; ch < 4; ch++) {
        if (!(g_wii[ch].flags & WF_PRESENT)) continue;
        if (!announced[ch]) {
            announced[ch] = 1;
            if (connect_cb[ch])
                guest_call(c, connect_cb[ch], (u32)ch, 0);   /* connected, WPAD_ERR_NONE */
        } else if (!ext_announced[ch] && (g_wii[ch].flags & WF_NUNCHUK) && ext_cb[ch]) {
            ext_announced[ch] = 1;
            guest_call(c, ext_cb[ch], (u32)ch, WPAD_DEV_FREESTYLE);   /* Nunchuk plugged in */
        }
    }
    for (int ch = 0; ch < 4; ch++)
        if (sampling_cb[ch] && (g_wii[ch].flags & WF_PRESENT)) {
            /* KPAD's callback takes one sample per call into its own ring (16 deep); one call per sample */
            int n = g_wii[ch].nacc ? g_wii[ch].nacc : 1;
            for (int i = 0; i < n; i++) { cur_sample[ch] = (u8)i; guest_call(c, sampling_cb[ch], (u32)ch, 0); }
        }
    for (int ch = 0; ch < 4; ch++) cur_sample[ch] = g_wii[ch].nacc ? (u8)(g_wii[ch].nacc - 1) : 0;   /* direct reads: the latest */
}

HLE(WPADInit) { (void)c; }
STUB(WUDGetStatus, 3)                      /* WPAD_LIB_STATUS_3: ready */
STUB(WUDInit, 1)
STUB(WUDIsBusy, 0)
HLE(WPADProbe) {
    s32 chan = (s32)c->r[3];
    u32 type = c->r[4];
    if (chan < 0 || chan > 3 || !(g_wii[chan].flags & WF_PRESENT)) { c->r[3] = (u32)-1; return; }   /* WPAD_ERR_NO_CONTROLLER */
    if (type) mw32(type, g_wii[chan].flags & WF_NUNCHUK ? WPAD_DEV_FREESTYLE : 0);   /* WPAD_DEV_CORE / FREESTYLE */
    c->r[3] = 0;
}
HLE(WPADSetConnectCallback) {
    s32 ch = (s32)c->r[3] & 3;
    u32 old = connect_cb[ch];
    connect_cb[ch] = c->r[4];
    announced[ch] = 0;
    c->r[3] = old;
}
HLE(WPADSetExtensionCallback) { s32 ch = (s32)c->r[3] & 3; u32 old = ext_cb[ch]; ext_cb[ch] = c->r[4]; c->r[3] = old; ext_announced[ch] = 0; }
HLE(WPADSetSamplingCallback) { s32 ch = (s32)c->r[3] & 3; u32 old = sampling_cb[ch]; sampling_cb[ch] = c->r[4]; c->r[3] = old; }
HLE(WPADSetDataFormat) { fmt[c->r[3] & 3] = c->r[4]; c->r[3] = 0; }
/* WPADGetDataFormat: KPAD only computes acceleration and pointer data for formats that carry them */
HLE(fn_806022D0) { c->r[3] = fmt[c->r[3] & 3]; }
STUB(WPADSetAutoSamplingBuf, 0)
/* WPADIsMotorEnabled: the console's "rumble" setting, which the skipped WPADInit would have read */
HLE(fn_80602740) { c->r[3] = 1; }
/* the rumble motor: on (1) / off (0); input.c rumbles the player's controllers while it's on */
volatile int g_motor[4];
HLE(WPADControlMotor) {
    int ch = c->r[3] & 3, on = c->r[4] != 0;
    if (ENV("RT_PADLOG") && on != g_motor[ch]) fprintf(stderr, "pad: rumble %s (channel %d, retrace %llu)\n", on ? "on" : "off", ch, (unsigned long long)ticks);
    g_motor[ch] = on;
    c->r[3] = 0;
}
STUB(WPADControlLed, 0)
STUB(WPADControlSpeaker, 0)
STUB(WPADSetSpeakerVolume, 0)
STUB(WPADIsSpeakerEnabled, 0)
STUB(WPADCanSendStreamData, 0)
STUB(WPADSendStreamData, 0)
STUB(WPADIsDpdEnabled, 1)
STUB(WPADDisconnect, 0)
STUB(WPADSaveConfig, 0)
static u32 dpd_cmd[4];
/* current DPD (pointer camera) mode, compared by KPAD against the mode it wants */
HLE(fn_80604A64) { c->r[3] = dpd_cmd[c->r[3] & 3]; }
HLE(WPADControlDpd) {
    u32 cb = c->r[5];
    s32 ch = (s32)c->r[3];
    dpd_cmd[ch & 3] = c->r[4];
    guest_call(c, cb, (u32)ch, 0);
    c->r[3] = 0;
}
HLE(WPADGetInfoAsync) {
    s32 ch = (s32)c->r[3];
    u32 info = c->r[4], cb = c->r[5];
    memset(MEM + info, 0, 0x18);
    mw32(info + 0x00, 1);   /* dpd */
    mw32(info + 0x04, 1);   /* speaker */
    mw8(info + 0x14, 4);    /* battery level */
    mw8(info + 0x15, (u8)(1 << (ch & 3)));   /* led */
    guest_call(c, cb, (u32)ch, 0);
    c->r[3] = 0;
}
HLE(WPADGetAccGravityUnit) {
    u32 acc = c->r[5];
    mw16(acc + 0, 100); mw16(acc + 2, 100); mw16(acc + 4, 100);
}

/* WPADStatus: button, acc xyz (~100 per g), four IR objects (x 0..1023, y 0..767, size, id); with a
 * Nunchuk (WPADFSStatus) its acc xyz and stick at +0x2A */
HLE(WPADRead) {
    s32 ch = (s32)c->r[3];
    u32 st = c->r[4];
    memset(MEM + st, 0, 0x2A);
    if (ch < 0 || ch > 3 || !(g_wii[ch].flags & WF_PRESENT)) { mw8(st + 0x29, (u8)-1); return; }
    const WiiFrame *f = &g_wii[ch];
    mw16(st + 0x0, f->buttons);
    const s16 *acc = f->nacc ? f->accs[cur_sample[ch] < f->nacc ? cur_sample[ch] : f->nacc - 1] : f->acc;
    mw16(st + 0x2, (u16)acc[0]);
    mw16(st + 0x4, (u16)acc[1]);
    mw16(st + 0x6, (u16)acc[2]);
    if (f->flags & WF_RAWIR) {   /* a real remote's camera */
        for (int k = 0; k < 4; k++) {
            if (f->dot[k][0] >= 1023) continue;
            u32 o = st + 0x8 + 8 * k;
            mw16(o + 0, f->dot[k][0]);
            mw16(o + 2, f->dot[k][1]);
            mw16(o + 4, 4);
            mw8(o + 6, (u8)k);
        }
    } else if (f->flags & WF_IR) {
        /* two sensor-bar dots 360 px apart around the pointed-at position (dots move opposite the pointer);
         * KPAD only accepts dot pairs that put the remote within this game's distance limit (~1 m);
         * the y offset cancels KPAD's correction for the sensor bar sitting below the TV */
        float cx = 512 - f->ir_x * 225, cy = 486 - f->ir_y * 225;
        for (int k = 0; k < 2; k++) {
            u32 o = st + 0x8 + 8 * k;
            mw16(o + 0, (u16)(s16)(cx + (k ? 180 : -180)));
            mw16(o + 2, (u16)(s16)cy);
            mw16(o + 4, 4);    /* size */
            mw8(o + 6, (u8)k); /* traceID */
        }
    }
    if (ENV("RT_PADLOG") && c->lr == 0x8050B6E0) {   /* debug: the game's KPADStatus (read just before) */
        u32 k = st - 1056;
        static int shown; if (!shown++) fprintf(stderr, "pad: game KPADStatus buffer for channel 0 at %08X\n", k);
        float fl[8];
        for (int i = 0; i < 8; i++) { u32 v = mr32(k + 0xC + 4 * i); memcpy(&fl[i], &v, 4); }
        float sx, sy;
        { u32 v = mr32(k + 0x60); memcpy(&sx, &v, 4); v = mr32(k + 0x64); memcpy(&sy, &v, 4); }
        fprintf(stderr, "pad t%llu hold %04X acc %.2f %.2f %.2f pos %.3f %.3f dpd_valid %d dev %d stick %.2f %.2f\n", (unsigned long long)ticks,
                mr32(k), fl[0], fl[1], fl[2], fl[5], fl[6], (s8)mr8(k + 0x5E), mr8(k + 0x5C), sx, sy);
    }
    if (f->flags & WF_NUNCHUK) {
        if (f->flags & WF_NCACC) { mw16(st + 0x2A, (u16)f->nc_acc[0]); mw16(st + 0x2C, (u16)f->nc_acc[1]); mw16(st + 0x2E, (u16)f->nc_acc[2]); }
        else { mw16(st + 0x2A, 0); mw16(st + 0x2C, 0); mw16(st + 0x2E, 100); }   /* Nunchuk at rest, 1 g */
        mw8(st + 0x30, (u8)f->nc_x);
        mw8(st + 0x31, (u8)f->nc_y);
        mw8(st + 0x28, WPAD_DEV_FREESTYLE);
    } else
        mw8(st + 0x28, 0);   /* dev: core */
    mw8(st + 0x29, 0);   /* err: none */
}
