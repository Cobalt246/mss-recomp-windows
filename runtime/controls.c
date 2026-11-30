/* Controls: what the runtime adds on top of the players' remotes (wpad.c builds them from the bindings):
 * the pointer goes exactly where the mouse / stick puts it (no KPAD smoothing). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "gpu.h"
#include "mod_api.h"
#include "input.h"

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
}
