/* Input bindings (see input.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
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

/* default bindings (placeholders until the real defaults are settled from play-testing) */
static const char *DEFAULTS[ACT_COUNT] = {
    [ACT_MENU_CONFIRM] = "pad:a, key:Space, mouse:left",
    [ACT_MENU_BACK] = "pad:b, key:Backspace, mouse:right",
    [ACT_MENU_UP] = "pad:up, pad:ly-, key:Up",
    [ACT_MENU_DOWN] = "pad:down, pad:ly+, key:Down",
    [ACT_MENU_LEFT] = "pad:left, pad:lx-, key:Left",
    [ACT_MENU_RIGHT] = "pad:right, pad:lx+, key:Right",
    [ACT_MENU_STAR] = "pad:y, key:1",
    [ACT_MENU_ABILITY] = "pad:x, key:2",
    [ACT_POINTER_UP] = "pad:ry-",
    [ACT_POINTER_DOWN] = "pad:ry+",
    [ACT_POINTER_LEFT] = "pad:rx-",
    [ACT_POINTER_RIGHT] = "pad:rx+",
    [ACT_PAUSE] = "pad:start, key:Return",
    [ACT_MINUS] = "pad:back, key:Tab",
    [ACT_HOME] = "pad:guide, key:H",
    [ACT_BAT_SWING] = "pad:a, key:Space",
    [ACT_BAT_BUNT] = "pad:x, key:B",
    [ACT_BAT_STAR] = "pad:y, key:S",
    [ACT_BAT_LEFT] = "pad:left, pad:lx-, key:Left",
    [ACT_BAT_RIGHT] = "pad:right, pad:lx+, key:Right",
    [ACT_BAT_CENTER] = "pad:down, pad:ly+, key:Down",
    [ACT_BAT_STEAL] = "pad:x, key:B",
    [ACT_BAT_STEAL_2ND] = "pad:up, pad:ly-, key:Up",
    [ACT_BAT_STEAL_3RD] = "pad:left, pad:lx-, key:Left",
    [ACT_BAT_STEAL_HOME] = "pad:down, pad:ly+, key:Down",
    [ACT_BAT_CHEER] = "pad:rb, key:C",
    [ACT_PITCH_THROW] = "pad:a, key:Space",
    [ACT_PITCH_STAR] = "pad:y, key:S",
    [ACT_PITCH_CURVE_LEFT] = "pad:left, pad:lx-, key:Left",
    [ACT_PITCH_CURVE_RIGHT] = "pad:right, pad:lx+, key:Right",
    [ACT_PITCH_CHANGEUP] = "pad:up, pad:ly-, key:Up",
    [ACT_PITCH_LEFT] = "pad:left, pad:lx-, key:Left",
    [ACT_PITCH_RIGHT] = "pad:right, pad:lx+, key:Right",
    [ACT_PITCH_CENTER] = "pad:down, pad:ly+, key:Down",
    [ACT_FIELD_UP] = "pad:ly-, pad:up, key:Up, key:W",
    [ACT_FIELD_DOWN] = "pad:ly+, pad:down, key:Down, key:S",
    [ACT_FIELD_LEFT] = "pad:lx-, pad:left, key:Left, key:A",
    [ACT_FIELD_RIGHT] = "pad:lx+, pad:right, key:Right, key:D",
    [ACT_FIELD_THROW] = "pad:a, key:Space",
    [ACT_FIELD_DASH] = "pad:x, key:Z",
    [ACT_FIELD_JUMP] = "pad:y, key:J",
    [ACT_FIELD_ATTACK] = "pad:b, key:K",
    [ACT_FIELD_SWAP] = "pad:lb, key:Q",
    [ACT_RUN_ADVANCE] = "pad:a, key:Space",
    [ACT_RUN_RETURN] = "pad:b, key:Backspace",
    [ACT_RUN_DASH] = "pad:x, key:Z",
    [ACT_RUN_UP] = "pad:ly-, pad:up, key:Up, key:W",
    [ACT_RUN_DOWN] = "pad:ly+, pad:down, key:Down, key:S",
    [ACT_RUN_LEFT] = "pad:lx-, pad:left, key:Left, key:A",
    [ACT_RUN_RIGHT] = "pad:lx+, pad:right, key:Right, key:D",
    [ACT_ITEM_AIM_UP] = "pad:ly-",
    [ACT_ITEM_AIM_DOWN] = "pad:ly+",
    [ACT_ITEM_AIM_LEFT] = "pad:lx-",
    [ACT_ITEM_AIM_RIGHT] = "pad:lx+",
    [ACT_ITEM_FIRE] = "pad:lb, key:F",   /* Z on the Nunchuk */
    /* mode 2: a Wii Remote held sideways (d-pad under the left thumb, 1 and 2 under the right), as most
     * people play this game; the d-pad / left stick as the player sees them: up = the remote's Right,
     * down = Left, left = Up, right = Down. Motions and tilt unbound (the sideways scheme doesn't use them);
     * the right stick / mouse point. Nunchuk: C / Z on LB / LT, its stick on the keyboard (unplugged by default). */
    [ACT_WM_2] = "pad:a, key:Space",
    [ACT_WM_1] = "pad:x, key:X",
    [ACT_WM_A] = "pad:y, key:E, mouse:left",
    [ACT_WM_B] = "pad:rt, key:Left Shift, mouse:right",
    [ACT_WM_PLUS] = "pad:start, key:Return",
    [ACT_WM_MINUS] = "pad:back, key:Tab",
    [ACT_WM_HOME] = "pad:guide, key:H",
    [ACT_WM_RIGHT] = "pad:up, pad:ly-, key:Up",
    [ACT_WM_LEFT] = "pad:down, pad:ly+, key:Down",
    [ACT_WM_UP] = "pad:left, pad:lx-, key:Left",
    [ACT_WM_DOWN] = "pad:right, pad:lx+, key:Right",
    [ACT_WM_POINT_UP] = "pad:ry-",
    [ACT_WM_POINT_DOWN] = "pad:ry+",
    [ACT_WM_POINT_LEFT] = "pad:rx-",
    [ACT_WM_POINT_RIGHT] = "pad:rx+",
    [ACT_NC_C] = "pad:lb, key:C",
    [ACT_NC_Z] = "pad:lt, key:Z",
    [ACT_NC_UP] = "key:W",
    [ACT_NC_DOWN] = "key:S",
    [ACT_NC_LEFT] = "key:A",
    [ACT_NC_RIGHT] = "key:D",
};

/* ---------------------------------------------------------------- bindings */

enum { B_KEY, B_MOUSE, B_PAD_BUTTON, B_PAD_AXIS, B_JOY_BUTTON, B_JOY_AXIS, B_JOY_HAT };
typedef struct { u8 kind, index; s8 dir; u8 hat; } Binding;   /* dir: +1 / -1 half of an axis */
#define MAXB 8
#define NPL 4
static Binding binds[NPL][ACT_COUNT][MAXB];
static int nbinds[NPL][ACT_COUNT];
/* per player: control mode, device (DEV_*), Nunchuk plugged in (mode 2) */
enum { DEV_ANY, DEV_KEYBOARD, DEV_PAD1, DEV_WIIMOTE1 = DEV_PAD1 + 4, DEV_NONE = DEV_WIIMOTE1 + 4 };
static int pmode[NPL] = {MODE_GAMEPAD, MODE_OFF, MODE_OFF, MODE_OFF};
static int pdev[NPL] = {DEV_ANY, DEV_PAD1 + 1, DEV_PAD1 + 2, DEV_PAD1 + 3};
static int pnunchuk[NPL];          /* off by default: the sideways scheme */
static int pflip[NPL] = {1, 1, 1, 1};
static const char *MODE_NAMES[] = {"off", "context", "wiimote", "real"};   /* "gamepad": the old name of "context" */
int input_player_mode(int pl) { return pl >= 0 && pl < NPL ? pmode[pl] : MODE_OFF; }
int input_player_nunchuk(int pl) { return pl >= 0 && pl < NPL && pnunchuk[pl]; }
int input_player_flipmenu(int pl) { return pl >= 0 && pl < NPL && pflip[pl]; }
int input_player_wiimote(int pl) { return pl >= 0 && pl < NPL && pdev[pl] >= DEV_WIIMOTE1 && pdev[pl] < DEV_NONE ? pdev[pl] - DEV_WIIMOTE1 : pl; }
int input_player_mouse(int pl) {   /* the first player whose device takes in the keyboard and mouse */
    for (int i = 0; i < NPL; i++)
        if (pmode[i] == MODE_GAMEPAD || pmode[i] == MODE_WIIMOTE)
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
static int (*SDL_GameControllerGetType_)(void *);   /* optional (SDL 2.0.12+) */
static int (*SDL_GameControllerRumble_)(void *, u16, u16, u32);   /* optional (SDL 2.0.9+) */
static int (*SDL_JoystickRumble_)(void *, u16, u16, u32);
#define SYM(n) (*(void **)&n##_ = plat_dlsym(sdl, #n))
static int sdl_syms(void) {
    return SYM(SDL_GetKeyboardState) && SYM(SDL_GetMouseState) && SYM(SDL_GetScancodeFromName) && SYM(SDL_GetScancodeName) &&
           SYM(SDL_NumJoysticks) && SYM(SDL_IsGameController) && SYM(SDL_GameControllerOpen) && SYM(SDL_GameControllerGetButton) &&
           SYM(SDL_GameControllerGetAxis) && SYM(SDL_JoystickOpen) && SYM(SDL_JoystickGetButton) && SYM(SDL_JoystickGetAxis) &&
           SYM(SDL_JoystickGetHat) && SYM(SDL_JoystickNumButtons) && SYM(SDL_JoystickNumAxes) && SYM(SDL_JoystickNumHats) &&
           SYM(SDL_JoystickGetAttached) && SYM(SDL_JoystickUpdate) && SYM(SDL_GameControllerUpdate) && SYM(SDL_JoystickName) &&
           (SYM(SDL_GameControllerGetType), SYM(SDL_GameControllerRumble), SYM(SDL_JoystickRumble), 1);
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
               "# Each player: mode = off / context (context sensitive) / wiimote (emulated) / real (a real Wii Remote),\n"
               "# device = any / keyboard / controller1-4 / wiimote1-4, nunchuk = 1 / 0 (emulated remote).\n");
    for (int pl = 0; pl < NPL; pl++) {
        char dn[16];
        dev_name(pdev[pl], dn, sizeof dn);
        fprintf(f, "\n[Player %d]\nmode = %s\ndevice = %s\nnunchuk = %d\nflipmenu = %d\n", pl + 1, MODE_NAMES[pmode[pl]], dn, pnunchuk[pl], pflip[pl]);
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

/* defaults that changed: a saved config that still has the old default gets the new one */
static const struct { Action a; const char *old; } CHANGED[] = {
    {ACT_ITEM_FIRE, "pad:rb, key:F"},
};

static void update_old_defaults(const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    static char buf[64 * 1024];
    size_t n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    static char out[64 * 1024 + 4096];
    size_t o = 0;
    int changed = 0;
    for (char *line = buf; *line; ) {
        char *end = line + strcspn(line, "\n");
        int len = (int)(end - line), done = 0;
        for (size_t i = 0; i < sizeof CHANGED / sizeof *CHANGED && !done; i++) {
            char want[200];
            const char *id = ACT[CHANGED[i].a].id;
            int k = 0;
            for (const char *p = id; *p && k < 60; p++) want[k++] = (char)tolower((unsigned char)*p);
            snprintf(want + k, sizeof want - k, " = %s", CHANGED[i].old);
            int wl = (int)strlen(want);
            if ((len == wl || (len == wl + 1 && line[wl] == '\r')) && !strncmp(line, want, (size_t)wl)) {
                o += (size_t)snprintf(out + o, sizeof out - o, "%.*s = %s\n", k, want, DEFAULTS[CHANGED[i].a]);
                changed = done = 1;
            }
        }
        if (!done) o += (size_t)snprintf(out + o, sizeof out - o, "%.*s\n", len, line);
        line = *end ? end + 1 : end;
        if (o >= sizeof out - 512) return;
    }
    if (!changed) return;
    f = fopen(path, "w");
    if (!f) return;
    fwrite(out, 1, o, f);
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
    update_old_defaults(path);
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
            for (int m = 0; m < 4; m++) if (!strcasecmp(v, MODE_NAMES[m])) pmode[pl] = m;
            if (!strcasecmp(v, "gamepad")) pmode[pl] = MODE_GAMEPAD;
            continue;
        }
        if (!strcasecmp(k, "device")) { pdev[pl] = dev_parse(v); continue; }
        if (!strcasecmp(k, "nunchuk")) { pnunchuk[pl] = atoi(v) != 0; continue; }
        if (!strcasecmp(k, "flipmenu")) { pflip[pl] = atoi(v) != 0; continue; }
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

static void open_devices(void) {
    static int tick;
    if (tick++ % 60) return;   /* hot-plug: look about once a second */
    for (int i = 0; i < MAXPAD; i++)
        if (joys[i] && !SDL_JoystickGetAttached_(joys[i])) joys[i] = gcs[i] = NULL;
    int n = SDL_NumJoysticks_();
    for (int i = 0; i < n && i < MAXPAD; i++) {
        if (joys[i]) continue;
        if (SDL_IsGameController_(i)) gcs[i] = SDL_GameControllerOpen_(i);
        joys[i] = SDL_JoystickOpen_(i);
        if (joys[i]) fprintf(stderr, "input: controller %s%s\n", SDL_JoystickName_(joys[i]), gcs[i] ? "" : " (raw / DirectInput)");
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

/* ---------------------------------------------------------------- the device last used (for glyphs) */

static volatile int last_style = -1;
static int pad_style(int i) {
    if (!gcs[i]) return GS_GENERIC;
    int t = SDL_GameControllerGetType_ ? SDL_GameControllerGetType_(gcs[i]) : 0;
    /* SDL_GameControllerType: 1/2 Xbox 360/One, 3/4/7 PS3/4/5, 5/9/10/11 Switch Pro / Joy-Cons, 6 virtual */
    if (t == 3 || t == 4 || t == 7) return GS_PLAYSTATION;
    if (t == 5 || t == 9 || t == 10 || t == 11) return GS_NINTENDO;
    if (t == 1 || t == 2) return GS_XBOX;
    const char *n = SDL_JoystickName_(joys[i]);
    if (n && (strstr(n, "PS") || strstr(n, "DualSense") || strstr(n, "DualShock") || strstr(n, "Sony"))) return GS_PLAYSTATION;
    if (n && (strstr(n, "Nintendo") || strstr(n, "Switch") || strstr(n, "Joy-Con"))) return GS_NINTENDO;
    return GS_XBOX;   /* XInput and the rest SDL knows: Xbox layout */
}
static void track_device(const u8 *keys, u32 mouse) {
    for (int i = 0; i < MAXPAD; i++) {
        if (!joys[i] || !dev_has_pad(pdev[0], i)) continue;
        int active = 0;
        if (gcs[i]) {
            for (int b = 0; b < 15 && !active; b++) active = SDL_GameControllerGetButton_(gcs[i], b);
            for (int a = 0; a < 6 && !active; a++) { int v = SDL_GameControllerGetAxis_(gcs[i], a); active = v > 16000 || v < -16000; }
        } else
            for (int b = 0; b < SDL_JoystickNumButtons_(joys[i]) && !active; b++) active = SDL_JoystickGetButton_(joys[i], b);
        if (active) { last_style = pad_style(i); return; }
    }
    if (dev_has_keys(pdev[0])) {
        if (mouse & 7) { last_style = GS_KEYBOARD; return; }
        for (int k = 4; k < 232; k++) if (keys[k]) { last_style = GS_KEYBOARD; return; }
    }
    if (last_style < 0)   /* nothing pressed yet: a controller if one is plugged in */
        for (int i = 0; i < MAXPAD; i++) if (joys[i] && dev_has_pad(pdev[0], i)) { last_style = pad_style(i); return; }
}

/* the game's rumble (each player's Wii Remote motor) on that player's controllers; RT_RUMBLE=0 turns it off.
 * Real Wii Remotes (mode 3) rumble themselves (wiimote_hid.c). */
static void rumble(void) {
    static int was[NPL], tick;
    const char *e = ENV("RT_RUMBLE");
    tick++;
    for (int pl = 0; pl < NPL; pl++) {
        if (pmode[pl] != MODE_GAMEPAD && pmode[pl] != MODE_WIIMOTE) continue;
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

int input_glyph_style(void) {
    const char *f = ENV("RT_GLYPHS");
    if (f) {
        if (!strcmp(f, "keyboard")) return GS_KEYBOARD;
        if (!strcmp(f, "xbox")) return GS_XBOX;
        if (!strcmp(f, "ps")) return GS_PLAYSTATION;
        if (!strcmp(f, "nintendo")) return GS_NINTENDO;
    }
    return last_style < 0 ? (sdl ? GS_KEYBOARD : GS_XBOX) : last_style;
}

static int binding_name(const Binding *b, char *out, int n) {
    switch (b->kind) {
    case B_KEY: {
        const char *k = SDL_GetScancodeName_ ? SDL_GetScancodeName_(b->index) : NULL;
        return k && *k ? snprintf(out, n, "key:%s", k) : 0;
    }
    case B_MOUSE: return snprintf(out, n, "mouse:%s", MOUSE[b->index]);
    case B_PAD_BUTTON: return snprintf(out, n, "pad:%s", PAD_BUTTONS[b->index]);
    case B_PAD_AXIS: return snprintf(out, n, "pad:%s%s", PAD_AXES[b->index], b->index >= 4 ? "" : b->dir > 0 ? "+" : "-");
    case B_JOY_BUTTON: return snprintf(out, n, "joy:b%d", b->index);
    case B_JOY_AXIS: return snprintf(out, n, "joy:a%d%c", b->index, b->dir > 0 ? '+' : '-');
    case B_JOY_HAT: for (int d = 0; d < 4; d++) if (b->hat == 1 << d) return snprintf(out, n, "joy:h%d%s", b->index, HATS[d]);
    }
    return 0;
}

int input_binding_for(Action a, int style, char *out, int n) {
    int want_pad = style != GS_KEYBOARD;
    for (int pass = 0; pass < 2; pass++)   /* raw DirectInput bindings only when the pad has no named one */
        for (int k = 0; k < nbinds[0][a]; k++) {
            const Binding *b = &binds[0][a][k];
            int pad = b->kind >= B_PAD_BUTTON, raw = b->kind >= B_JOY_BUTTON;
            if (pad != want_pad || (want_pad && raw != pass)) continue;
            if (binding_name(b, out, n) > 0) return 1;
        }
    return 0;
}

void input_poll(void) {
    input_init();
    if (!sdl) return;
    open_devices();
    SDL_GameControllerUpdate_();
    SDL_JoystickUpdate_();
    const u8 *keys = SDL_GetKeyboardState_(NULL);
    u32 mouse = SDL_GetMouseState_(NULL, NULL);
    track_device(keys, mouse);
    rumble();
    for (int pl = 0; pl < NPL; pl++) {
        int on = pmode[pl] == MODE_GAMEPAD || pmode[pl] == MODE_WIIMOTE;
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
