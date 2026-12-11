/* Input bindings (see input.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>
#include "runtime.h"
#include "gpu.h"
#include "input.h"
#include "platform.h"

static const struct { const char *id, *label, *group; } ACT[ACT_COUNT] = {
#define X(id, label, group) {#id, label, group},
    ACTIONS(X)
#undef X
};
const char *input_action_id(Action a) { return ACT[a].id; }

/* default bindings: none, every player binds their own (the launcher warns about an unbound remote) */
static const char *DEFAULTS[ACT_COUNT];

/* ---------------------------------------------------------------- bindings */

enum { B_KEY, B_MOUSE, B_PAD_BUTTON, B_PAD_AXIS, B_JOY_BUTTON, B_JOY_AXIS, B_JOY_HAT };
typedef struct { u8 kind, index; s8 dir; u8 hat; } Binding;   /* dir: +1 / -1 half of an axis */
#define MAXB 8
#define NPL 4
static Binding binds[NPL][ACT_COUNT][MAXB];
static int nbinds[NPL][ACT_COUNT];
/* per player: control mode, device (DEV_*), Nunchuk plugged in (emulated remote) */
enum { DEV_ANY, DEV_KEYBOARD, DEV_PAD1, DEV_WIIMOTE1 = DEV_PAD1 + 4, DEV_NONE = DEV_WIIMOTE1 + 4 };
static int pmode[NPL] = {MODE_WIIMOTE, MODE_OFF, MODE_OFF, MODE_OFF};
static int pdev[NPL] = {DEV_ANY, DEV_PAD1 + 1, DEV_PAD1 + 2, DEV_PAD1 + 3};
static int pnunchuk[NPL];          /* off by default: the sideways scheme */
static const char *MODE_NAMES[] = {"off", "wiimote", "wiimote", "real"};   /* by MODE_*; 1 was "context" / "gamepad" (removed) */
int input_player_mode(int pl) { return pl >= 0 && pl < NPL ? pmode[pl] : MODE_OFF; }
int input_player_nunchuk(int pl) { return pl >= 0 && pl < NPL && pnunchuk[pl]; }
int input_player_wiimote(int pl) { return pl >= 0 && pl < NPL && pdev[pl] >= DEV_WIIMOTE1 && pdev[pl] < DEV_NONE ? pdev[pl] - DEV_WIIMOTE1 : pl; }
int input_player_mouse(int pl) {   /* the first player whose device takes in the keyboard and mouse */
    for (int i = 0; i < NPL; i++)
        if (pmode[i] == MODE_WIIMOTE)
            if (pdev[i] == DEV_ANY || pdev[i] == DEV_KEYBOARD) return i == pl;
    return 0;
}
static void dev_name(int d, char *out, size_t n) {
    if (d == DEV_ANY) snprintf(out, n, "any");
    else if (d == DEV_KEYBOARD) snprintf(out, n, "keyboard");
    else if (d < DEV_WIIMOTE1) snprintf(out, n, "controller%d", d - DEV_PAD1 + 1);
    else if (d < DEV_NONE) snprintf(out, n, "wiimote%d", d - DEV_WIIMOTE1 + 1);
    else snprintf(out, n, "none");
}
static int dev_parse(const char *s) {
    if (!strcasecmp(s, "any")) return DEV_ANY;
    if (!strcasecmp(s, "keyboard")) return DEV_KEYBOARD;
    if (!strncasecmp(s, "controller", 10) && s[10] >= '1' && s[10] <= '4') return DEV_PAD1 + s[10] - '1';
    if (!strncasecmp(s, "wiimote", 7) && s[7] >= '1' && s[7] <= '4') return DEV_WIIMOTE1 + s[7] - '1';
    return DEV_NONE;
}

static const char *PAD_BUTTONS[] = {"a", "b", "x", "y", "back", "guide", "start", "ls", "rs", "lb", "rb", "up", "down", "left", "right"};
static const char *PAD_AXES[] = {"lx", "ly", "rx", "ry", "lt", "rt"};
static const char *MOUSE[] = {"left", "middle", "right", "x1", "x2"};
static const char *HATS[] = {"up", "right", "down", "left"};

/* SDL (loaded by window.c; the capture mode loads its own) */
static void *sdl;
static const u8 *(*SDL_GetKeyboardState_)(int *);
static u32 (*SDL_GetMouseState_)(int *, int *);
static int (*SDL_GetScancodeFromName_)(const char *);
static const char *(*SDL_GetScancodeName_)(int);
static int (*SDL_NumJoysticks_)(void);
static int (*SDL_IsGameController_)(int);
static void *(*SDL_GameControllerOpen_)(int);
static u8 (*SDL_GameControllerGetButton_)(void *, int);
static short (*SDL_GameControllerGetAxis_)(void *, int);
static void *(*SDL_JoystickOpen_)(int);
static u8 (*SDL_JoystickGetButton_)(void *, int);
static short (*SDL_JoystickGetAxis_)(void *, int);
static u8 (*SDL_JoystickGetHat_)(void *, int);
static int (*SDL_JoystickNumButtons_)(void *);
static int (*SDL_JoystickNumAxes_)(void *);
static int (*SDL_JoystickNumHats_)(void *);
static u8 (*SDL_JoystickGetAttached_)(void *);
static void (*SDL_JoystickUpdate_)(void);
static void (*SDL_GameControllerUpdate_)(void);
static const char *(*SDL_JoystickName_)(void *);
static int (*SDL_GameControllerRumble_)(void *, u16, u16, u32);   /* optional (SDL 2.0.9+) */
static int (*SDL_JoystickRumble_)(void *, u16, u16, u32);
#define SYM(n) (*(void **)&n##_ = plat_dlsym(sdl, #n))
static int sdl_syms(void) {
    return SYM(SDL_GetKeyboardState) && SYM(SDL_GetMouseState) && SYM(SDL_GetScancodeFromName) && SYM(SDL_GetScancodeName) &&
           SYM(SDL_NumJoysticks) && SYM(SDL_IsGameController) && SYM(SDL_GameControllerOpen) && SYM(SDL_GameControllerGetButton) &&
           SYM(SDL_GameControllerGetAxis) && SYM(SDL_JoystickOpen) && SYM(SDL_JoystickGetButton) && SYM(SDL_JoystickGetAxis) &&
           SYM(SDL_JoystickGetHat) && SYM(SDL_JoystickNumButtons) && SYM(SDL_JoystickNumAxes) && SYM(SDL_JoystickNumHats) &&
           SYM(SDL_JoystickGetAttached) && SYM(SDL_JoystickUpdate) && SYM(SDL_GameControllerUpdate) && SYM(SDL_JoystickName) &&
           (SYM(SDL_GameControllerRumble), SYM(SDL_JoystickRumble), 1);
}

static int find(const char *const *names, int n, const char *s) {
    for (int i = 0; i < n; i++) if (!strcmp(names[i], s)) return i;
    return -1;
}

/* "pad:a", "pad:lx-", "key:Space", "mouse:left", "joy:b3", "joy:a1+", "joy:h0up" */
static int parse(const char *s, Binding *b) {
    memset(b, 0, sizeof *b);
    if (!strncmp(s, "key:", 4)) {
        if (!SDL_GetScancodeFromName_) return 0;
        int sc = SDL_GetScancodeFromName_(s + 4);
        if (sc <= 0) return 0;
        b->kind = B_KEY; b->index = (u8)sc;
        return 1;
    }
    if (!strncmp(s, "mouse:", 6)) {
        int i = find(MOUSE, 5, s + 6);
        if (i < 0) return 0;
        b->kind = B_MOUSE; b->index = (u8)i;
        return 1;
    }
    if (!strncmp(s, "pad:", 4)) {
        char name[16];
        snprintf(name, sizeof name, "%s", s + 4);
        size_t l = strlen(name);
        int i = find(PAD_BUTTONS, 15, name);
        if (i >= 0) { b->kind = B_PAD_BUTTON; b->index = (u8)i; return 1; }
        if (l && (name[l - 1] == '+' || name[l - 1] == '-')) { b->dir = name[l - 1] == '+' ? 1 : -1; name[l - 1] = 0; }
        i = find(PAD_AXES, 6, name);
        if (i < 0) return 0;
        if (i >= 4) b->dir = 1;   /* triggers only go one way */
        if (!b->dir) return 0;
        b->kind = B_PAD_AXIS; b->index = (u8)i;
        return 1;
    }
    if (!strncmp(s, "joy:", 4)) {
        const char *p = s + 4;
        if (*p == 'b') { b->kind = B_JOY_BUTTON; b->index = (u8)atoi(p + 1); return 1; }
        if (*p == 'a') {
            b->kind = B_JOY_AXIS; b->index = (u8)atoi(p + 1);
            b->dir = strchr(p, '-') ? -1 : 1;
            return 1;
        }
        if (*p == 'h') {
            char *e;
            b->kind = B_JOY_HAT; b->index = (u8)strtol(p + 1, &e, 10);
            int d = find(HATS, 4, e);
            if (d < 0) return 0;
            b->hat = (u8)(1 << d);
            return 1;
        }
    }
    return 0;
}

static void set_bindings(int pl, Action a, const char *list) {
    nbinds[pl][a] = 0;
    char buf[512];
    snprintf(buf, sizeof buf, "%s", list);
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
        while (isspace((unsigned char)*t)) t++;
        char *e = t + strlen(t);
        while (e > t && isspace((unsigned char)e[-1])) *--e = 0;
        if (!*t) continue;
        Binding b;
        if (!strncmp(t, "key:", 4) && !sdl) continue;   /* key names need SDL (no window: scripted input only) */
        if (nbinds[pl][a] < MAXB && parse(t, &b)) binds[pl][a][nbinds[pl][a]++] = b;
        else fprintf(stderr, "input: %s: can't use binding '%s'\n", ACT[a].id, t);
    }
}

static void config_path(char *out, size_t n) { snprintf(out, n, "%s/controls.ini", plat_data_dir()); }

static void write_defaults(const char *path) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "# Mario Super Sluggers controls: action = bindings, separated by commas.\n"
               "# key:<name> (SDL key names: A, Space, Return, Left Shift, Up ...), mouse:left/right/middle/x1/x2,\n"
               "# pad:<a b x y back guide start ls rs lb rb up down left right lx+ lx- ly+ ly- rx+ rx- ry+ ry- lt rt>\n"
               "#   (Xbox / XInput and other known controllers; a = bottom face button),\n"
               "# joy:b<n> joy:a<n>+ joy:a<n>- joy:h<n>up/down/left/right (any DirectInput device, raw).\n"
               "# The launcher edits this file; delete it to get the defaults back.\n"
               "# Each player: mode = off / wiimote (emulated) / real (a real Wii Remote),\n"
               "# device = any / keyboard / controller1-4 / wiimote1-4, nunchuk = 1 / 0 (emulated remote).\n");
    for (int pl = 0; pl < NPL; pl++) {
        char dn[16];
        dev_name(pdev[pl], dn, sizeof dn);
        fprintf(f, "\n[Player %d]\nmode = %s\ndevice = %s\nnunchuk = %d\n", pl + 1, MODE_NAMES[pmode[pl]], dn, pnunchuk[pl]);
        const char *group = "";
        for (int a = 0; a < ACT_COUNT; a++) {
            if (strcmp(group, ACT[a].group)) { group = ACT[a].group; fprintf(f, "\n# %s\n", group); }
            char id[64];
            int k = 0;
            for (const char *p = ACT[a].id; *p && k < 63; p++) id[k++] = (char)tolower((unsigned char)*p);
            id[k] = 0;
            fprintf(f, "%s = %s\n", id, DEFAULTS[a] ? DEFAULTS[a] : "");
        }
    }
    fclose(f);
}

static int inited, with_sdl;
/* (re)load the bindings: first at startup, again once the window (and SDL) exists */
void input_init(void) {
    void *window_sdl_lib(void);
    void *lib = window_sdl_lib();
    if (inited && (with_sdl || !lib)) return;
    sdl = lib;
    if (sdl && !sdl_syms()) sdl = NULL;
    inited = 1;
    with_sdl = sdl != NULL;
    char path[600];
    config_path(path, sizeof path);
    FILE *f = fopen(path, "r");
    if (!f) {
        mkdir(plat_data_dir(), 0755);
        write_defaults(path);
        f = fopen(path, "r");
    }
    for (int pl = 0; pl < NPL; pl++)
        for (int a = 0; a < ACT_COUNT; a++) set_bindings(pl, (Action)a, DEFAULTS[a] ? DEFAULTS[a] : "");
    char line[600];
    int pl = 0;   /* lines before any [Player n] section (older files) are player 1's */
    while (f && fgets(line, sizeof line, f)) {
        if (line[0] == '[') {
            int n;
            if (sscanf(line, "[Player %d]", &n) == 1 && n >= 1 && n <= NPL) pl = n - 1;
            continue;
        }
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq) continue;
        *eq = 0;
        char *k = line, *e = eq, *v = eq + 1;
        while (isspace((unsigned char)*k)) k++;
        while (e > k && isspace((unsigned char)e[-1])) *--e = 0;
        v[strcspn(v, "\r\n")] = 0;
        while (isspace((unsigned char)*v)) v++;
        if (!strcasecmp(k, "mode")) {
            /* "context" / "gamepad" (the removed context sensitive mode): an emulated remote */
            pmode[pl] = !strcasecmp(v, "off") ? MODE_OFF : !strcasecmp(v, "real") ? MODE_REAL : MODE_WIIMOTE;
            continue;
        }
        if (!strcasecmp(k, "device")) { pdev[pl] = dev_parse(v); continue; }
        if (!strcasecmp(k, "nunchuk")) { pnunchuk[pl] = atoi(v) != 0; continue; }
        for (int a = 0; a < ACT_COUNT; a++)
            if (!strcasecmp(k, ACT[a].id)) set_bindings(pl, (Action)a, v);
    }
    if (f) fclose(f);
    if (sdl) fprintf(stderr, "input: bindings from %s\n", path);
    static int told;
    if (!told++)
        for (int i = 0; i < NPL; i++)
            if (pmode[i] != MODE_OFF) {
                char dn[16];
                dev_name(pdev[i], dn, sizeof dn);
                fprintf(stderr, "input: player %d: %s, %s\n", i + 1, MODE_NAMES[pmode[i]], dn);
            }
}

/* ---------------------------------------------------------------- devices */

#define MAXPAD 8
static void *joys[MAXPAD], *gcs[MAXPAD];
static float value[NPL][ACT_COUNT];   /* written on the window thread, read on the game thread */

static float axis01(short v, int dir) {
    float f = v / 32767.0f * dir;
    const float dead = 0.25f;
    return f <= dead ? 0 : f >= 1 ? 1 : (f - dead) / (1 - dead);
}

/* ---------------------------------------------------------------- motion (RT_MOTION=1, the launcher's "Controller motion")
 *
 * DualShock 4, DualSense, Switch Pro Controller and Joy-Cons, through SDL's sensors: the accelerometer becomes the
 * player's Wii Remote accelerometer, every sample (SDL sends each one as an event: 200 Hz Switch, 250 / 1000 Hz
 * PlayStation), and the gyro moves the pointer. SDL's axes (SDL_sensor.h), the pad held in front of you: x right,
 * y out of the face, z toward you. The remote's (WPAD): x left, y toward its tip, z out of its face. So the pad's
 * far edge is the remote's tip: a Joy-Con held upright like a remote (buttons up, top end forward) is the same.
 * A Joy-Con pair reports the right Joy-Con's sensors as the pad's (SDL_hidapi_switch.c). */
#define MRING 256   /* power of two; a second of 250 Hz samples */
typedef struct { float acc[3], ang[2]; } MSample;
static struct {
    MSample ring[MRING];
    volatile u32 head;   /* samples written (window thread) */
    u32 tail;            /* samples taken (game thread) */
    float ang[2];        /* gyro integrated: turned left, tilted up (radians) */
    float seen[2];       /* ang when the pointer last moved (game thread) */
    u64 gyro_us;
    int id;              /* SDL joystick instance id, -1: none */
    int unswap;          /* a single Joy-Con in SDL's sideways layout: 1 left, 2 right */
} mot[MAXPAD];
static int motion_on;
static int dev_has_pad(int d, int i);
static int (*SDL_GameControllerHasSensor_)(void *, int);
static int (*SDL_GameControllerSetSensorEnabled_)(void *, int, int);
static int (*SDL_GameControllerGetType_)(void *);
static int (*SDL_JoystickInstanceID_)(void *);
enum { SENSOR_ACCEL = 1, SENSOR_GYRO = 2, EV_CONTROLLERSENSORUPDATE = 0x659 };

/* SDL_ControllerSensorEvent: u32 type, u32 timestamp, s32 which, s32 sensor, float data[3], u64 timestamp_us.
 * Event watches run on the thread that pumps the controllers (the window thread, input_poll / SDL_PollEvent). */
static int motion_watch(void *ud, void *ev) {
    (void)ud;
    const u8 *e = ev;
    u32 type; s32 which, sensor; float d[3]; u64 us;
    memcpy(&type, e, 4);
    if (type != EV_CONTROLLERSENSORUPDATE) return 1;
    memcpy(&which, e + 8, 4); memcpy(&sensor, e + 12, 4); memcpy(d, e + 16, 12); memcpy(&us, e + 32, 8);
    for (int i = 0; i < MAXPAD; i++) {
        if (!gcs[i] || mot[i].id != which) continue;
        float t;   /* undo SDL's sideways single Joy-Con axes (SendSensorUpdate's "mini-gamepad mode" swap) */
        if (mot[i].unswap == 1) { t = d[0]; d[0] = -d[2]; d[2] = t; }
        else if (mot[i].unswap == 2) { t = d[0]; d[0] = d[2]; d[2] = -t; }
        if (sensor == SENSOR_GYRO) {
            float dt = mot[i].gyro_us && us > mot[i].gyro_us ? (float)(us - mot[i].gyro_us) * 1e-6f : 0.004f;
            if (dt > 0.05f) dt = 0.05f;   /* a gap (reconnect): don't jump */
            mot[i].ang[0] += d[1] * dt;   /* yaw, counter-clockwise from above: turning left */
            mot[i].ang[1] += d[0] * dt;   /* pitch about x: far edge up */
            mot[i].gyro_us = us;
        } else if (sensor == SENSOR_ACCEL) {
            u32 h = mot[i].head;
            MSample *m = &mot[i].ring[h & (MRING - 1)];
            const float G = 9.80665f;
            m->acc[0] = -d[0] / G; m->acc[1] = -d[2] / G; m->acc[2] = d[1] / G;
            m->ang[0] = mot[i].ang[0]; m->ang[1] = mot[i].ang[1];
            __atomic_store_n(&mot[i].head, h + 1, __ATOMIC_RELEASE);
        }
        break;
    }
    return 1;
}

static void motion_init(void) {
    static int done;
    for (int i = 0; i < MAXPAD && !done; i++) mot[i].id = -1;
    if (done++ || !sdl) return;
    const char *e = ENV("RT_MOTION");
    int (*SDL_SetHint_)(const char *, const char *) = (int (*)(const char *, const char *))plat_dlsym(sdl, "SDL_SetHint");
    void (*SDL_AddEventWatch_)(int (*)(void *, void *), void *) = (void (*)(int (*)(void *, void *), void *))plat_dlsym(sdl, "SDL_AddEventWatch");
    if (!e || strcmp(e, "1") || !SDL_SetHint_ || !SDL_AddEventWatch_ || !SYM(SDL_GameControllerHasSensor) ||
        !SYM(SDL_GameControllerSetSensorEnabled) || !SYM(SDL_GameControllerGetType) || !SYM(SDL_JoystickInstanceID))
        return;
    /* PlayStation pads on Bluetooth only send motion in their full report mode (SDL's PS4 / PS5 "rumble" hints) */
    SDL_SetHint_("SDL_JOYSTICK_HIDAPI_PS4_RUMBLE", "1");
    SDL_SetHint_("SDL_JOYSTICK_HIDAPI_PS5_RUMBLE", "1");
    SDL_AddEventWatch_(motion_watch, NULL);
    motion_on = 1;
    fprintf(stderr, "input: controller motion on\n");
}

/* a newly opened controller i: turn its sensors on */
static void motion_open(int i) {
    if (!motion_on || !gcs[i] || !joys[i]) return;
    if (!SDL_GameControllerHasSensor_(gcs[i], SENSOR_ACCEL)) return;
    int (*SDL_GetHintBoolean_)(const char *, int) = (int (*)(const char *, int))plat_dlsym(sdl, "SDL_GetHintBoolean");
    int vertical = SDL_GetHintBoolean_ && SDL_GetHintBoolean_("SDL_JOYSTICK_HIDAPI_VERTICAL_JOY_CONS", 0);
    int type = SDL_GameControllerGetType_(gcs[i]);
    mot[i].unswap = vertical ? 0 : type == 11 ? 1 : type == 12 ? 2 : 0;   /* SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT / _RIGHT */
    mot[i].gyro_us = 0;
    mot[i].id = SDL_JoystickInstanceID_(joys[i]);
    SDL_GameControllerSetSensorEnabled_(gcs[i], SENSOR_ACCEL, 1);
    if (SDL_GameControllerHasSensor_(gcs[i], SENSOR_GYRO)) SDL_GameControllerSetSensorEnabled_(gcs[i], SENSOR_GYRO, 1);
    fprintf(stderr, "input: controller %d motion%s\n", i + 1, SDL_GameControllerHasSensor_(gcs[i], SENSOR_GYRO) ? " and gyro" : "");
}

/* player pl's controller motion this retrace (game thread): n accelerometer samples (g, the remote's axes) from
 * everything since the last call, and the pointer's move (-1..1 is the screen); 0: none */
int input_motion(int pl, int n, float acc[][3], float ptr[2]) {
    if (!motion_on || pl < 0 || pl >= NPL || pmode[pl] != MODE_WIIMOTE) return 0;
    for (int i = 0; i < MAXPAD; i++) {
        if (mot[i].id < 0 || !dev_has_pad(pdev[pl], i)) continue;
        u32 h = __atomic_load_n(&mot[i].head, __ATOMIC_ACQUIRE), t = mot[i].tail;
        if (!h) continue;   /* nothing yet */
        if (h - t > MRING / 2) t = h - MRING / 2;   /* first call, or behind: the latest half (the rest may be rewritten) */
        u32 k = h - t;
        for (int j = 0; j < n; j++) {
            /* this sample's share of the new ones; the one farthest from 1 g keeps a swing's peaks */
            u32 a = t + k * (u32)j / (u32)n, b = t + k * (u32)(j + 1) / (u32)n;
            if (b <= a) b = a + 1;
            if (b > h) { a = h - 1; b = h; }   /* none new: hold the last */
            float best = -1;
            for (u32 x = a; x < b; x++) {
                const float *v = mot[i].ring[x & (MRING - 1)].acc;
                float dev = fabsf(sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) - 1);
                if (dev > best) { best = dev; for (int c = 0; c < 3; c++) acc[j][c] = v[c] < -5.12f ? -5.12f : v[c] > 5.11f ? 5.11f : v[c]; }
            }
        }
        const float *ang = mot[i].ring[(h - 1) & (MRING - 1)].ang;
        const float RANGE = 0.35f;   /* radians (20 degrees) per half screen */
        ptr[0] = mot[i].tail ? -(ang[0] - mot[i].seen[0]) / RANGE : 0;
        ptr[1] = mot[i].tail ? -(ang[1] - mot[i].seen[1]) / RANGE : 0;
        mot[i].seen[0] = ang[0]; mot[i].seen[1] = ang[1];
        mot[i].tail = h;
        return 1;
    }
    return 0;
}

static void open_devices(void) {
    static int tick;
    if (tick++ % 60) return;   /* hot-plug: look about once a second */
    for (int i = 0; i < MAXPAD; i++)
        if (joys[i] && !SDL_JoystickGetAttached_(joys[i])) { joys[i] = gcs[i] = NULL; mot[i].id = -1; }
    int n = SDL_NumJoysticks_();
    for (int i = 0; i < n && i < MAXPAD; i++) {
        if (joys[i]) continue;
        if (SDL_IsGameController_(i)) gcs[i] = SDL_GameControllerOpen_(i);
        joys[i] = SDL_JoystickOpen_(i);
        if (joys[i]) fprintf(stderr, "input: controller %s%s\n", SDL_JoystickName_(joys[i]), gcs[i] ? "" : " (raw / DirectInput)");
        motion_open(i);
    }
}

/* does device d (DEV_*) include controller i / the keyboard and mouse? */
static int dev_has_pad(int d, int i) { return d == DEV_ANY || (d >= DEV_PAD1 && d < DEV_WIIMOTE1 && i == d - DEV_PAD1); }
static int dev_has_keys(int d) { return d == DEV_ANY || d == DEV_KEYBOARD; }

static float binding_value(const Binding *b, const u8 *keys, u32 mouse, int dev) {
    float v = 0;
    switch (b->kind) {
    case B_KEY: return dev_has_keys(dev) && keys && keys[b->index] ? 1 : 0;
    case B_MOUSE: return dev_has_keys(dev) && (mouse >> b->index) & 1 ? 1 : 0;   /* SDL: left 1, middle 2, right 4, x1 8, x2 16 */
    case B_PAD_BUTTON:
        for (int i = 0; i < MAXPAD; i++) if (dev_has_pad(dev, i) && gcs[i] && SDL_GameControllerGetButton_(gcs[i], b->index)) return 1;
        return 0;
    case B_PAD_AXIS:
        for (int i = 0; i < MAXPAD; i++)
            if (dev_has_pad(dev, i) && gcs[i]) { float f = axis01(SDL_GameControllerGetAxis_(gcs[i], b->index), b->dir); if (f > v) v = f; }
        return v;
    case B_JOY_BUTTON:
        for (int i = 0; i < MAXPAD; i++)
            if (dev_has_pad(dev, i) && joys[i] && !gcs[i] && b->index < SDL_JoystickNumButtons_(joys[i]) && SDL_JoystickGetButton_(joys[i], b->index)) return 1;
        return 0;
    case B_JOY_AXIS:
        for (int i = 0; i < MAXPAD; i++)
            if (dev_has_pad(dev, i) && joys[i] && !gcs[i] && b->index < SDL_JoystickNumAxes_(joys[i])) { float f = axis01(SDL_JoystickGetAxis_(joys[i], b->index), b->dir); if (f > v) v = f; }
        return v;
    case B_JOY_HAT:
        for (int i = 0; i < MAXPAD; i++)
            if (dev_has_pad(dev, i) && joys[i] && !gcs[i] && b->index < SDL_JoystickNumHats_(joys[i]) && (SDL_JoystickGetHat_(joys[i], b->index) & b->hat)) return 1;
        return 0;
    }
    return 0;
}

/* the game's rumble (each player's Wii Remote motor) on that player's controllers; RT_RUMBLE=0 turns it off.
 * Real Wii Remotes (mode 3) rumble themselves (wiimote_hid.c). */
static void rumble(void) {
    static int was[NPL], tick;
    const char *e = ENV("RT_RUMBLE");
    tick++;
    for (int pl = 0; pl < NPL; pl++) {
        if (pmode[pl] != MODE_WIIMOTE) continue;
        int ch = wpad_channel_of(pl);
        if (ch < 0) continue;   /* netplay: only player 1 plays here */
        int on = g_motor[ch] && !(e && !strcmp(e, "0"));
        if (!on && !was[pl]) continue;
        if (on && was[pl] && tick % 4) continue;   /* renew about every 4 polls; each call lasts 150 ms */
        for (int i = 0; i < MAXPAD; i++) {
            if (!dev_has_pad(pdev[pl], i)) continue;
            if (gcs[i] && SDL_GameControllerRumble_) SDL_GameControllerRumble_(gcs[i], on ? 0x6000 : 0, on ? 0xC000 : 0, on ? 150 : 0);
            else if (joys[i] && SDL_JoystickRumble_) SDL_JoystickRumble_(joys[i], on ? 0x6000 : 0, on ? 0xC000 : 0, on ? 150 : 0);
        }
        was[pl] = on;
    }
}

void input_poll(void) {
    input_init();
    if (!sdl) return;
    motion_init();
    open_devices();
    SDL_GameControllerUpdate_();
    SDL_JoystickUpdate_();
    const u8 *keys = SDL_GetKeyboardState_(NULL);
    u32 mouse = SDL_GetMouseState_(NULL, NULL);
    rumble();
    for (int pl = 0; pl < NPL; pl++) {
        int on = pmode[pl] == MODE_WIIMOTE;
        for (int a = 0; a < ACT_COUNT; a++) {
            float v = 0;
            if (on) for (int k = 0; k < nbinds[pl][a]; k++) { float f = binding_value(&binds[pl][a][k], keys, mouse, pdev[pl]); if (f > v) v = f; }
            value[pl][a] = v;
        }
    }
}

/* RT_ACTIONS="from-to:id,id;...": scripted actions by presented frame, for tests without a window */
static float scripted(Action a) {
    const char *s = ENV("RT_ACTIONS");
    if (!s) return 0;
    u64 now = g_gpu.frames;
    while (*s) {
        unsigned long lo = strtoul(s, (char **)&s, 10), hi = lo;
        if (*s == '-') hi = strtoul(s + 1, (char **)&s, 10);
        if (*s == ':') s++;
        size_t len = strcspn(s, ";");
        if (now >= lo && now <= hi) {
            const char *id = ACT[a].id;
            size_t il = strlen(id);
            for (const char *p = s; p < s + len; ) {
                size_t tl = strcspn(p, ",;");
                if (tl > s + len - p) tl = (size_t)(s + len - p);
                if (tl == il && !strncasecmp(p, id, il)) return 1;
                p += tl + (p[tl] == ',');
                if (!tl) break;
            }
        }
        s += len;
        if (*s == ';') s++;
    }
    return 0;
}

float input_value_p(int pl, Action a) {
    if (pl < 0 || pl >= NPL) return 0;
    float v = value[pl][a], s = pl == 0 ? scripted(a) : 0;
    return s > v ? s : v;
}
int input_pressed_p(int pl, Action a) { return input_value_p(pl, a) > 0.5f; }
float input_value(Action a) { return input_value_p(0, a); }
int input_pressed(Action a) { return input_value(a) > 0.5f; }

/* `mss --list-pads`: the controllers SDL sees, in the order "Controller 1-4" refer to */
int input_list_pads_main(void) {
    sdl = plat_dlopen(PLAT_SDL2_LIB);
    if (!sdl || !sdl_syms()) return 2;
    int (*SDL_Init_)(u32) = (int (*)(u32))plat_dlsym(sdl, "SDL_Init");
    if (!SDL_Init_ || SDL_Init_(0x200 | 0x2000) != 0) return 2;
    int n = SDL_NumJoysticks_();
    for (int i = 0; i < n && i < MAXPAD; i++) {
        void *j = SDL_JoystickOpen_(i);
        printf("%d\t%s\n", i + 1, j && SDL_JoystickName_(j) ? SDL_JoystickName_(j) : "?");
    }
    return 0;
}

/* ---------------------------------------------------------------- for the launcher */

/* `mss --list-actions`: id, group, label and default bindings, tab-separated, one action per line */
int input_list_main(void) {
    for (int a = 0; a < ACT_COUNT; a++) {
        char id[64];
        int k = 0;
        for (const char *p = ACT[a].id; *p && k < 63; p++) id[k++] = (char)tolower((unsigned char)*p);
        id[k] = 0;
        printf("%s\t%s\t%s\t%s\n", id, ACT[a].group, ACT[a].label, DEFAULTS[a] ? DEFAULTS[a] : "");
    }
    return 0;
}

/* ---------------------------------------------------------------- capture (for the launcher) */

/* the first controller input that changes from its resting state, printed as a binding; 1 on timeout */
int input_capture_main(void) {
    sdl = plat_dlopen(PLAT_SDL2_LIB);
    if (!sdl || !sdl_syms()) { fprintf(stderr, "capture: SDL2 not found\n"); return 2; }
    int (*SDL_Init_)(u32) = (int (*)(u32))plat_dlsym(sdl, "SDL_Init");
    int (*SDL_SetHint_)(const char *, const char *) = (int (*)(const char *, const char *))plat_dlsym(sdl, "SDL_SetHint");
    void (*SDL_Delay_)(u32) = (void (*)(u32))plat_dlsym(sdl, "SDL_Delay");
    if (!SDL_Init_ || !SDL_SetHint_ || !SDL_Delay_) return 2;
    SDL_SetHint_("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1");
    if (SDL_Init_(0x200 | 0x2000) != 0) return 2;   /* JOYSTICK | GAMECONTROLLER */
    short rest_axis[MAXPAD][16] = {{0}};
    int opened = 0;
    for (int t = 0; t < 30 * 100; t++) {   /* 30 s */
        SDL_GameControllerUpdate_();
        SDL_JoystickUpdate_();
        int n = SDL_NumJoysticks_();
        for (int i = 0; i < n && i < MAXPAD; i++)
            if (!joys[i]) {
                if (SDL_IsGameController_(i)) gcs[i] = SDL_GameControllerOpen_(i);
                joys[i] = SDL_JoystickOpen_(i);
                if (joys[i]) for (int a = 0; a < SDL_JoystickNumAxes_(joys[i]) && a < 16; a++) rest_axis[i][a] = SDL_JoystickGetAxis_(joys[i], a);
                opened = 1;
                t = t < 20 ? t : 0;   /* let a new device settle */
            }
        if (t < 20) { SDL_Delay_(10); continue; }
        for (int i = 0; i < MAXPAD; i++) {
            if (gcs[i]) {
                for (int b = 0; b < 15; b++)
                    if (SDL_GameControllerGetButton_(gcs[i], b)) { printf("pad:%s\n", PAD_BUTTONS[b]); return 0; }
                for (int a = 0; a < 6; a++) {
                    short v = SDL_GameControllerGetAxis_(gcs[i], a);
                    if (v > 20000) { printf("pad:%s%s\n", PAD_AXES[a], a < 4 ? "+" : ""); return 0; }
                    if (v < -20000 && a < 4) { printf("pad:%s-\n", PAD_AXES[a]); return 0; }
                }
            } else if (joys[i]) {
                for (int b = 0; b < SDL_JoystickNumButtons_(joys[i]); b++)
                    if (SDL_JoystickGetButton_(joys[i], b)) { printf("joy:b%d\n", b); return 0; }
                for (int h = 0; h < SDL_JoystickNumHats_(joys[i]); h++) {
                    u8 v = SDL_JoystickGetHat_(joys[i], h);
                    for (int d = 0; d < 4; d++) if (v & (1 << d)) { printf("joy:h%d%s\n", h, HATS[d]); return 0; }
                }
                for (int a = 0; a < SDL_JoystickNumAxes_(joys[i]) && a < 16; a++) {
                    int d = SDL_JoystickGetAxis_(joys[i], a) - rest_axis[i][a];
                    if (d > 20000 || d < -20000) { printf("joy:a%d%c\n", a, d > 0 ? '+' : '-'); return 0; }
                }
            }
        }
        SDL_Delay_(10);
    }
    (void)opened;
    return 1;
}
