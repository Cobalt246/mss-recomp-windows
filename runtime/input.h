/* Input bindings: every game action is bound to any number of host inputs (keys, mouse buttons,
 * controller buttons / sticks / triggers / hats). Controllers are read through SDL: XInput pads and
 * other known pads by name (pad:a, pad:lx+ ...), any DirectInput device raw (joy:b3, joy:a1-, joy:h0up).
 *
 * Bindings live in %APPDATA%\mss-recomp\controls.ini (Linux: ~/.local/share/mss-recomp/controls.ini),
 * one line per action: `bat_swing = pad:a, key:Space`. The file is written with the defaults on first
 * run; the launcher edits it. wpad.c turns them into each player's Wii Remote. */
#pragma once

#define ACTIONS(X)                                                                                  \
    /* id                label                        group */                                     \
    /* the Wii Remote and Nunchuk themselves, as in an emulator */                                  \
    X(WM_A,             "A", "Emulated Wii Remote") \
    X(WM_B,             "B", "Emulated Wii Remote") \
    X(WM_1,             "1", "Emulated Wii Remote") \
    X(WM_2,             "2", "Emulated Wii Remote") \
    X(WM_PLUS,          "Plus (+)", "Emulated Wii Remote") \
    X(WM_MINUS,         "Minus (-)", "Emulated Wii Remote") \
    X(WM_HOME,          "HOME", "Emulated Wii Remote") \
    X(WM_UP,            "D-pad up", "Emulated Wii Remote") \
    X(WM_DOWN,          "D-pad down", "Emulated Wii Remote") \
    X(WM_LEFT,          "D-pad left", "Emulated Wii Remote") \
    X(WM_RIGHT,         "D-pad right", "Emulated Wii Remote") \
    X(WM_SWING,         "Swing sideways (batting)", "Emulated Wii Remote") \
    X(WM_THROW,         "Swing down, overhand (pitching: once to pull up, again to throw; fielders' throws)", "Emulated Wii Remote") \
    X(WM_SHAKE,         "Shake (dash, cheer)", "Emulated Wii Remote") \
    X(WM_POINT_UP,      "Pointer up", "Emulated Wii Remote") \
    X(WM_POINT_DOWN,    "Pointer down", "Emulated Wii Remote") \
    X(WM_POINT_LEFT,    "Pointer left", "Emulated Wii Remote") \
    X(WM_POINT_RIGHT,   "Pointer right", "Emulated Wii Remote") \
    X(WM_TILT_LEFT,     "Tilt left", "Emulated Wii Remote") \
    X(WM_TILT_RIGHT,    "Tilt right", "Emulated Wii Remote") \
    X(WM_TILT_UP,       "Tilt up (point the tip up)", "Emulated Wii Remote") \
    X(WM_TILT_DOWN,     "Tilt down (point the tip down)", "Emulated Wii Remote") \
    X(NC_C,             "Nunchuk C", "Emulated Wii Remote") \
    X(NC_Z,             "Nunchuk Z", "Emulated Wii Remote") \
    X(NC_UP,            "Nunchuk stick up", "Emulated Wii Remote") \
    X(NC_DOWN,          "Nunchuk stick down", "Emulated Wii Remote") \
    X(NC_LEFT,          "Nunchuk stick left", "Emulated Wii Remote") \
    X(NC_RIGHT,         "Nunchuk stick right", "Emulated Wii Remote")

typedef enum {
#define X(id, label, group) ACT_##id,
    ACTIONS(X)
#undef X
    ACT_COUNT
} Action;

void input_init(void);              /* load bindings (writing the defaults file if there is none) */
void input_poll(void);              /* read every device (window / GPU thread, with the window's events) */
float input_value(Action a);        /* 0..1: strongest of the action's bindings (sticks and triggers are analog) */
int input_pressed(Action a);        /* held (value > 0.5) */
const char *input_action_id(Action a);
int input_capture_main(void);       /* `mss --capture-pad`: print the next controller input as a binding */

/* players 1-4 (index 0-3): each has a control mode, a device and their own bindings ([Player n] in
 * controls.ini). In netplay every machine uses its player 1 settings for its own remote. */
enum { MODE_OFF, MODE_WIIMOTE = 2, MODE_REAL = 3 };   /* an emulated remote, a real one (1 was "context sensitive", removed) */
int input_player_mode(int pl);
int input_player_nunchuk(int pl);    /* emulated remote: a Nunchuk is plugged in */
int input_player_flipmenu(int pl);   /* emulated remote: the (sideways) d-pad turned back upright in menus */
int input_player_wiimote(int pl);    /* real remote: which paired Wii Remote (0-3) */
int input_player_mouse(int pl);      /* the keyboard and mouse belong to this player */
float input_value_p(int pl, Action a);
int input_pressed_p(int pl, Action a);
int input_list_pads_main(void);      /* `mss --list-pads`: the connected controllers, in order */
