/* Input bindings: every game action is bound to any number of host inputs (keys, mouse buttons,
 * controller buttons / sticks / triggers / hats). Controllers are read through SDL: XInput pads and
 * other known pads by name (pad:a, pad:lx+ ...), any DirectInput device raw (joy:b3, joy:a1-, joy:h0up).
 *
 * Bindings live in %APPDATA%\mss-recomp\controls.ini (Linux: ~/.local/share/mss-recomp/controls.ini),
 * one line per action: `bat_swing = pad:a, key:Space`. The file is written with the defaults on first
 * run; the launcher edits it. controls.c turns the actions into what the game reads in each part of a
 * match. */
#pragma once

#define ACTIONS(X)                                                                                  \
    /* id                label                        group */                                     \
    X(MENU_CONFIRM,      "Confirm",                   "Menus")                                      \
    X(MENU_BACK,         "Back",                      "Menus")                                      \
    X(MENU_UP,           "Up",                        "Menus")                                      \
    X(MENU_DOWN,         "Down",                      "Menus")                                      \
    X(MENU_LEFT,         "Left",                      "Menus")                                      \
    X(MENU_RIGHT,        "Right",                     "Menus")                                      \
    X(MENU_STAR,         "Star player (character select)", "Menus")                                 \
    X(MENU_ABILITY,      "Special ability preview (character select)", "Menus")                     \
    X(POINTER_UP,        "Pointer up",                "Menus")                                      \
    X(POINTER_DOWN,      "Pointer down",              "Menus")                                      \
    X(POINTER_LEFT,      "Pointer left",              "Menus")                                      \
    X(POINTER_RIGHT,     "Pointer right",             "Menus")                                      \
    X(PAUSE,             "Pause (+)",                 "General")                                    \
    X(MINUS,             "Minus (-)",                 "General")                                    \
    X(HOME,              "HOME menu",                 "General")                                    \
    X(BAT_SWING,         "Swing (tap: slap, hold: wind up, release: swing)", "Batting")             \
    X(BAT_BUNT,          "Bunt (hold)",               "Batting")                                    \
    X(BAT_STAR,          "Star swing (hold with Swing)", "Batting")                                    \
    X(BAT_LEFT,          "Move left",                 "Batting")                                    \
    X(BAT_RIGHT,         "Move right",                "Batting")                                    \
    X(BAT_CENTER,        "Move to center",            "Batting")                                    \
    X(BAT_STEAL,         "Steal (mash; hold the direction of the base)", "Batting")                 \
    X(BAT_STEAL_2ND,     "Steal: toward 2nd (hold)",  "Batting")                                    \
    X(BAT_STEAL_3RD,     "Steal: toward 3rd (hold)",  "Batting")                                    \
    X(BAT_STEAL_HOME,    "Steal: toward home (hold)", "Batting")                                    \
    X(BAT_CHEER,         "Cheer (RBI Chance, as the batter's co-op teammate)", "Batting")         \
    X(PITCH_THROW,       "Pitch (tap: throw, hold: wind up / charge, release: throw)", "Pitching")  \
    X(PITCH_STAR,        "Star pitch (hold with Pitch)", "Pitching")                               \
    X(PITCH_CURVE_LEFT,  "Curve left (after the throw)", "Pitching")                                \
    X(PITCH_CURVE_RIGHT, "Curve right (after the throw)", "Pitching")                               \
    X(PITCH_CHANGEUP,    "Changeup (hold during the throw)", "Pitching")                            \
    X(PITCH_LEFT,        "Move left",                 "Pitching")                                   \
    X(PITCH_RIGHT,       "Move right",                "Pitching")                                   \
    X(PITCH_CENTER,      "Move to center",            "Pitching")                                   \
    X(FIELD_UP,          "Move up / throw to 2nd",    "Fielding")                                   \
    X(FIELD_DOWN,        "Move down / throw home",    "Fielding")                                   \
    X(FIELD_LEFT,        "Move left / throw to 3rd",  "Fielding")                                   \
    X(FIELD_RIGHT,       "Move right / throw to 1st", "Fielding")                                   \
    X(FIELD_THROW,       "Throw",                     "Fielding")                                   \
    X(FIELD_DASH,        "Dash (mash)",               "Fielding")                                   \
    X(FIELD_JUMP,        "Jump",                      "Fielding")                                   \
    X(FIELD_ATTACK,      "Attack",                    "Fielding")                                   \
    X(FIELD_SWAP,        "Swap fielder",              "Fielding")                                   \
    X(RUN_ADVANCE,       "Advance all",               "Baserunning")                                \
    X(RUN_RETURN,        "Return all",                "Baserunning")                                \
    X(RUN_DASH,          "Dash (mash)",               "Baserunning")                                \
    X(RUN_UP,            "Choose 2nd base",           "Baserunning")                                \
    X(RUN_DOWN,          "Choose home",               "Baserunning")                                \
    X(RUN_LEFT,          "Choose 3rd base",           "Baserunning")                                \
    X(RUN_RIGHT,         "Choose 1st base",           "Baserunning")                                \
    X(ITEM_AIM_UP,       "Aim up",                    "Items")                                      \
    X(ITEM_AIM_DOWN,     "Aim down",                  "Items")                                      \
    X(ITEM_AIM_LEFT,     "Aim left",                  "Items")                                      \
    X(ITEM_AIM_RIGHT,    "Aim right",                 "Items")                                      \
    X(ITEM_FIRE,         "Fire",                      "Items")                                      \
    X(WII_A,             "Wii Remote A",              "Wii buttons (close plays, anything else)")   \
    X(WII_B,             "Wii Remote B",              "Wii buttons (close plays, anything else)")   \
    X(WII_1,             "Wii Remote 1",              "Wii buttons (close plays, anything else)")   \
    X(WII_2,             "Wii Remote 2",              "Wii buttons (close plays, anything else)")   \
    X(WII_C,             "Nunchuk C",                 "Wii buttons (close plays, anything else)")   \
    X(WII_Z,             "Nunchuk Z",                 "Wii buttons (close plays, anything else)")   \
    X(WII_SHAKE,         "Shake the Wii Remote",      "Wii buttons (close plays, anything else)")   \
    /* control mode 2: the Wii Remote and Nunchuk themselves, as in an emulator */                  \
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

/* on-screen button glyphs: which kind of device the player last used, and what to show for an action */
enum { GS_KEYBOARD, GS_XBOX, GS_PLAYSTATION, GS_NINTENDO, GS_GENERIC };
int input_glyph_style(void);        /* GS_*: the device last used (RT_GLYPHS=keyboard|xbox|ps|nintendo forces one) */
/* the action's first binding on that kind of device ("pad:a", "key:Space", ...); 0 if it has none */
int input_binding_for(Action a, int style, char *out, int n);

/* players 1-4 (index 0-3): each has a control mode, a device and their own bindings ([Player n] in
 * controls.ini). In netplay every machine uses its player 1 settings for its own remote. */
enum { MODE_OFF, MODE_GAMEPAD, MODE_WIIMOTE, MODE_REAL };   /* 1 context sensitive (our schemes), 2 an emulated remote, 3 a real one */
int input_player_mode(int pl);
int input_player_nunchuk(int pl);    /* mode 2: a Nunchuk is plugged in */
int input_player_flipmenu(int pl);   /* mode 2: the (sideways) d-pad turned back upright in menus */
int input_player_wiimote(int pl);    /* mode 3: which paired Wii Remote (0-3) */
int input_player_mouse(int pl);      /* the keyboard and mouse belong to this player */
float input_value_p(int pl, Action a);
int input_pressed_p(int pl, Action a);
int input_list_pads_main(void);      /* `mss --list-pads`: the connected controllers, in order */
