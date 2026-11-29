/* Host runtime interfaces shared by the runtime and HLE modules. */
#pragma once
#include <signal.h>
#include "cpu.h"

#define MEM1_SIZE 0x01800000u
#define MEM2_SIZE 0x04000000u
#define CPU_CLOCK 729000000u
#define BUS_CLOCK 243000000u
#define TB_CLOCK (BUS_CLOCK / 4)
#ifndef NAMES_PATH
#define NAMES_PATH "build/gen/names.txt"
#endif

extern CPU g_cpu;
const char *fn_name(u32 addr);
#include <stdio.h>
FILE *rt_open_names(void);   /* the address -> name list written by the recompiler */
void rt_backtrace(void);
void hle_init(const char *disc_root);
int disc_init(const char *root);
u32 disc_load_fst(void);
u32 disc_fst_size(void);
u32 disc_read(u64 off, u32 dst, u32 len);
void guest_call(CPU *c, u32 fn, u32 a0, u32 a1);
void rt_set_dec(u32 v);
u32 rt_get_dec(void);

/* host input state for the Wii Remote on channel 0 (filled by the frontend) */
typedef struct {
    u16 buttons;            /* WPAD_BUTTON_* bits */
    float acc_x, acc_y, acc_z; /* g */
    float ir_x, ir_y;       /* pointer, -1..1 */
    int ir_valid;
    int swing_t;            /* >0 while a swing gesture plays */
    float nc_x, nc_y;       /* Nunchuk stick, -1..1 (RT_NUNCHUK=1 attaches one) */
    int nc_c, nc_z;         /* Nunchuk buttons */
    int gesture;            /* 0 swing, 1 / 2 overhand throw (either sign) */
    float rest_y, rest_z;   /* resting gravity (flat: 0,1; pointing up: 1,0) */
} HostPad;
/* what one Wii Remote (+ Nunchuk) gives the game for one retrace: WPADRead's data, one per channel,
 * built each retrace from that player's input (control modes: input.h). In netplay these are what the
 * machines exchange (so fixed-size fields only, and floats travel as their bits). */
typedef struct {
    u16 buttons;            /* WPAD_BUTTON_* including Nunchuk Z (0x2000) / C (0x4000) */
    s16 acc[3];             /* WPAD units, ~100 per g */
    s8 nc_x, nc_y;          /* Nunchuk stick, about -100..100 (+y up, as WPAD has it) */
    u8 flags;               /* WF_* */
    u8 mode;                /* the player's control mode (MODE_*): how the game's scheme questions are answered */
    float ir_x, ir_y;       /* WF_IR: the pointer, -1..1 (emulated) */
    s16 nc_acc[3];          /* WF_NCACC: Nunchuk accelerometer, WPAD units */
    u16 dot[4][2];          /* WF_RAWIR: the IR camera's points (x 0..1023, y 0..767; x 1023 = none) */
} WiiFrame;
enum { WF_NUNCHUK = 1, WF_IR = 2, WF_PRESENT = 4, WF_RAWIR = 8, WF_NCACC = 16 };
extern WiiFrame g_wii[4];
int wpad_channel_of(int pl);         /* the Wii Remote channel player pl's input drives (netplay: player 1's is ours) */
/* a real Wii Remote paired with Windows (wiimote_hid.c) */
int wiimote_hid_frame(int idx, WiiFrame *f);   /* this retrace's state; 0 if that remote isn't connected */
void wiimote_hid_set(int idx, int rumble, int player);   /* motor and player LED */
/* net.c: netplay (lockstep on WiiFrames) */
int net_init(const char *dol_path);  /* RT_NET_HOST / RT_NET_JOIN: set up the session before boot; 0 = offline */
int net_active(void);
int net_local_channel(void);         /* the local player's remote (0 offline) */
void net_tick(u64 tick, const WiiFrame *local, WiiFrame out[4]);   /* every channel's frame for this retrace */
/* controls.c: what the bound actions make the game read this tick */
typedef struct {
    u16 buttons;            /* Wii Remote buttons */
    float nc_x, nc_y;       /* Nunchuk stick, -1..1 (+y down) */
    int nc_c, nc_z;
    float ptr_dx, ptr_dy;   /* pointer movement, -1..1 per tick (scaled by the caller) */
    int shake;              /* start a swing / shake */
} ControlsOut;
int controls_own(void);             /* our control scheme (default) or the game's own (RT_CONTROLS=wii) */
int controls_nunchuk(void);         /* a Nunchuk is attached */
void controls_init(void);
void gecko_tick(void);
/* unlock.c */
int unlock_on(void);
int unlock_is_save(const char *nand_path);
int unlock_save_bytes(u8 *d, size_t len);
void unlock_save_file(const char *path);
void unlock_memory(void);
void unlock_nand_root(char *root, size_t n);              /* gecko.c: run the enabled Gecko codes */
void controls_begin_tick(void);     /* once per retrace, before the players' remotes */
int controls_in_menu(int ch);       /* that player is outside a match */
void controls_tick(int pl, int ch, ControlsOut *out);   /* mode 1: player pl's actions for the remote on channel ch */
/* the game's Wii button icons, which glyphs.c redraws with the bound inputs */
enum { GI_A, GI_B, GI_1, GI_2, GI_PLUS, GI_MINUS, GI_C, GI_Z, GI_DPAD, GI_HOME, GI_SHAKE, GI_COUNT };
int controls_glyph_actions(int icon, int out[4]);   /* the actions an icon stands for now (Action ids) */
/* glyphs.c: the button font texture redrawn with the bound inputs (render thread) */
int glyphs_is_button_font(int fmt, int w, int h, unsigned hash);
unsigned glyphs_signature(void);    /* changes when the icons should look different */
unsigned char *glyphs_build(const unsigned char *rgba, int w, int h, int *ow, int *oh);   /* malloc'd */
/* texpack.c: texture packs (Dolphin-style names) and texture dumps */
int texpack_active(void);
int texpack_dumping(void);
void texpack_name(char *out, size_t n, int fmt, int w, int h, int mips, const u8 *data, u32 bytes, const u8 *pal);
u8 *texpack_find(const char *name, int *w, int *h);
void texpack_dump(const char *name, const u8 *rgba, int w, int h);
void rt_quit(int code);              /* flush recordings, exit immediately */
extern volatile sig_atomic_t g_quit_req;
/* a real Wii Remote through Linux hid-wiimote (wiimote.c) */
typedef struct {
    int present, have_accel, nunchuk;
    u16 buttons;
    s16 acc[3];              /* raw accelerometer minus 0x200, ~100 per g (WPAD units) */
    float nc_x, nc_y;
    int nc_c, nc_z;
} WiimoteState;
extern WiimoteState g_wm;
void wiimote_poll(void);
extern int g_widescreen;
extern float g_aspect_k;               /* surface aspect / game reference aspect */
void aspect_set_surface(int w, int h);   /* SYSCONF aspect is 16:9 (default; RT_43=1 for 4:3) */
void wpad_start_swing(void);
void wpad_start_gesture(int g);   /* 0 swing, 1 / 2 throw */
extern HostPad g_pad;
extern volatile int g_motor[4];   /* Wii Remote rumble motors (wpad.c) */
void wpad_tick(CPU *c);
void rt_timer_start(void);
void ios_init(void);
int ios_deliver(CPU *c);
int ios_pending(void);
void audio_frame_done(void);
int dvd_pending(void);
int dvd_deliver(CPU *c);
