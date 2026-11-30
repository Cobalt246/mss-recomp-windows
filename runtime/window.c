/* Window and presentation through SDL2, loaded at run time (no SDL headers needed). Without a display
 * (or without libSDL2) the renderer runs headless instead. Input: window events, Esc (quit) and
 * Alt+Enter / F11 (fullscreen) here, the mouse pointer, and every bound action through input.c. */
#include "glapi.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "runtime.h"
#include "platform.h"
#include "gpu.h"

static void *sdl, *win;
static int (*SDL_Init_)(u32);
static void *(*SDL_CreateWindow_)(const char *, int, int, int, int, u32);
static void *(*SDL_GL_CreateContext_)(void *);
static int (*SDL_GL_SetAttribute_)(int, int);
static int (*SDL_GL_SetSwapInterval_)(int);
static void (*SDL_GL_SwapWindow_)(void *);
static int (*SDL_PollEvent_)(void *);
static const u8 *(*SDL_GetKeyboardState_)(int *);
static u32 (*SDL_GetMouseState_)(int *, int *);
static void (*SDL_GetWindowSize_)(void *, int *, int *);
static const char *(*SDL_GetError_)(void);
static void *(*SDL_GL_GetProcAddress_)(const char *);
static int (*SDL_SetWindowFullscreen_)(void *, u32);
static int (*SDL_ShowCursor_)(int);
#define SYM(n) (*(void **)&n##_ = plat_dlsym(sdl, #n))

/* SDL's global init isn't safe to run concurrently: video (GPU thread) and audio (game thread)
 * initialise under this lock */
pthread_mutex_t g_sdl_lock = PTHREAD_MUTEX_INITIALIZER;
static int window_init_locked(int w, int h);
void window_size(int *w, int *h) { *w = *h = 0; if (win) SDL_GetWindowSize_(win, w, h); }
int gfx_window_init(int w, int h) {
    pthread_mutex_lock(&g_sdl_lock);
    int r = window_init_locked(w, h);
    pthread_mutex_unlock(&g_sdl_lock);
    return r;
}
static int window_init_locked(int w, int h) {
    if (ENV("RT_HEADLESS") || !plat_has_display())
        return 0;
    sdl = plat_dlopen(PLAT_SDL2_LIB);
    if (!sdl) { fprintf(stderr, "window: libSDL2 not found, running headless\n"); return 0; }
    if (!SYM(SDL_Init) || !SYM(SDL_CreateWindow) || !SYM(SDL_GL_CreateContext) || !SYM(SDL_GL_SetAttribute) ||
        !SYM(SDL_GL_SetSwapInterval) || !SYM(SDL_GL_SwapWindow) || !SYM(SDL_PollEvent) || !SYM(SDL_GetKeyboardState) ||
        !SYM(SDL_GetMouseState) || !SYM(SDL_GetWindowSize) || !SYM(SDL_GetError) ||
        !SYM(SDL_GL_GetProcAddress))
        return 0;
    if (SDL_Init_(0x20 | 0x2000) != 0) { fprintf(stderr, "window: %s\n", SDL_GetError_()); return 0; }
    SYM(SDL_SetWindowFullscreen);   /* optional */
    SYM(SDL_ShowCursor);
    SDL_GL_SetAttribute_(17, 3);   /* SDL_GL_CONTEXT_MAJOR_VERSION */
    SDL_GL_SetAttribute_(18, 3);   /* MINOR */
    SDL_GL_SetAttribute_(21, 1);   /* PROFILE_MASK: core */
    SDL_GL_SetAttribute_(5, 1);    /* DOUBLEBUFFER */
    u32 flags = 0x2 | 0x20;   /* OPENGL | RESIZABLE */
    if (ENV("RT_FULLSCREEN")) flags |= 0x1001;   /* FULLSCREEN_DESKTOP: the monitor's own resolution and shape */
    if (ENV("RT_WINDOW_HIDDEN")) flags |= 0x8;   /* testing: a window that is never shown (with RT_WINSHOT) */
    win = SDL_CreateWindow_("Mario Super Sluggers", 0x2FFF0000, 0x2FFF0000, ENV("RT_43") ? 960 : 1280, 720, flags);
    if (!win || !SDL_GL_CreateContext_(win)) { fprintf(stderr, "window: %s\n", SDL_GetError_()); win = NULL; return 0; }
    if (SDL_ShowCursor_) SDL_ShowCursor_(0);   /* over the window the game draws its own pointer */
    if (!gl_load(SDL_GL_GetProcAddress_)) { win = NULL; return 0; }
    SDL_GL_SetSwapInterval_(0);   /* pacing comes from the emulated VI */
    return 1;
}

#ifdef _WIN32
/* headless rendering on Windows (no EGL surfaceless there): a GL context on a window that is never
 * shown. `win` stays NULL, so nothing is presented and no input is read. */
int window_hidden_context(void) {
    pthread_mutex_lock(&g_sdl_lock);
    int ok = 0;
    if (!sdl) sdl = plat_dlopen(PLAT_SDL2_LIB);
    if (sdl && SYM(SDL_Init) && SYM(SDL_CreateWindow) && SYM(SDL_GL_CreateContext) && SYM(SDL_GL_SetAttribute) &&
        SYM(SDL_GetError) && SYM(SDL_GL_GetProcAddress) && SDL_Init_(0x20) == 0) {
        SDL_GL_SetAttribute_(17, 3);   /* GL 3.3 core, as for the window */
        SDL_GL_SetAttribute_(18, 3);
        SDL_GL_SetAttribute_(21, 1);
        void *w = SDL_CreateWindow_("mss (headless)", 0, 0, 64, 64, 0x2 | 0x8);   /* OPENGL | HIDDEN */
        ok = w && SDL_GL_CreateContext_(w) && gl_load(SDL_GL_GetProcAddress_);
        if (!ok) fprintf(stderr, "window: headless GL context: %s\n", SDL_GetError_());
    }
    pthread_mutex_unlock(&g_sdl_lock);
    return ok;
}
#endif


/* the SDL library for input.c (NULL without a window) */
void *window_sdl_lib(void) { return win ? sdl : NULL; }

/* window events, then every bound input (input.c); the mouse moves the pointer when it moves */
void window_poll(void) {
    if (!win) return;
    u8 ev[64];
    while (SDL_PollEvent_(ev)) {
        u32 type = *(u32 *)ev;
        if (type == 0x100) rt_quit(0);   /* SDL_QUIT */
        if (type == 0x300 && !ev[13]) {   /* SDL_KEYDOWN, not a repeat: Alt+Enter or F11 toggles fullscreen */
            s32 sc = *(s32 *)(ev + 16);
            u16 mod = *(u16 *)(ev + 24);
            if ((sc == 68 || (sc == 40 && (mod & 0x0300))) && SDL_SetWindowFullscreen_) {
                static int fs = -1;
                if (fs < 0) fs = ENV("RT_FULLSCREEN") != NULL;
                fs = !fs;
                SDL_SetWindowFullscreen_(win, fs ? 0x1001 : 0);   /* FULLSCREEN_DESKTOP */
            }
        }
    }
    const u8 *k = SDL_GetKeyboardState_(NULL);
    if (k[41]) rt_quit(0);   /* Esc */
    void input_poll(void);
    input_poll();
    int mx, my, ww, wh;
    SDL_GetMouseState_(&mx, &my);
    SDL_GetWindowSize_(win, &ww, &wh);
    static int lmx = -1, lmy = -1;
    if ((mx != lmx || my != lmy) && ww && wh) {
        g_pad.ir_x = 2.0f * mx / ww - 1.0f;
        g_pad.ir_y = 2.0f * my / wh - 1.0f;
        lmx = mx;
        lmy = my;
    }
    g_pad.ir_valid = 1;
}

/* ---------------------------------------------------------------- on-screen messages
 * A short message in the top-left corner ("Player 1 D-Pad: Sideways"), drawn like the fpsbar mod: each
 * pixel of a small 5 x 7 font is a scissored glClear on the window framebuffer, so no GL state of the
 * renderer changes. It stays 1.2 s, then dissolves over 0.6 s (pixels drop out in an ordered pattern:
 * a clear can't be see-through). Set from any thread. */
static const struct { char c; unsigned char rows[7]; } FONT[] = {
    {' ', {0, 0, 0, 0, 0, 0, 0}},
    {'-', {0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00}}, {':', {0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00}},
    {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'2', {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F}},
    {'3', {0x1F, 0x02, 0x04, 0x02, 0x01, 0x11, 0x0E}}, {'4', {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02}},
    {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}}, {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
    {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}}, {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
    {'a', {0x00, 0x00, 0x0E, 0x01, 0x0F, 0x11, 0x0F}}, {'d', {0x01, 0x01, 0x0D, 0x13, 0x11, 0x11, 0x0F}},
    {'e', {0x00, 0x00, 0x0E, 0x11, 0x1F, 0x10, 0x0E}}, {'g', {0x00, 0x00, 0x0F, 0x11, 0x0F, 0x01, 0x0E}},
    {'h', {0x10, 0x10, 0x16, 0x19, 0x11, 0x11, 0x11}}, {'i', {0x04, 0x00, 0x0C, 0x04, 0x04, 0x04, 0x0E}},
    {'l', {0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}}, {'p', {0x00, 0x00, 0x1E, 0x11, 0x1E, 0x10, 0x10}},
    {'r', {0x00, 0x00, 0x16, 0x19, 0x10, 0x10, 0x10}}, {'s', {0x00, 0x00, 0x0E, 0x10, 0x0E, 0x01, 0x1E}},
    {'t', {0x08, 0x08, 0x1C, 0x08, 0x08, 0x09, 0x06}}, {'w', {0x00, 0x00, 0x11, 0x11, 0x15, 0x15, 0x0A}},
    {'y', {0x00, 0x00, 0x11, 0x11, 0x0F, 0x01, 0x0E}},
};
static char osd_text[64];
static volatile unsigned osd_seq;
static volatile double osd_at;
static double osd_now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}
void window_osd(const char *text) {
    snprintf(osd_text, sizeof osd_text, "%s", text);
    osd_at = osd_now();
    osd_seq++;
}
static void osd_draw(int ww, int wh) {
    if (!osd_seq) return;
    double age = osd_now() - osd_at;
    if (age > 1.8) return;
    float alpha = age < 1.2 ? 1.0f : (float)((1.8 - age) / 0.6);
    static const unsigned char BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    char text[64];
    memcpy(text, osd_text, sizeof text);
    text[63] = 0;
    int s = wh / 220 > 2 ? wh / 220 : 2;   /* font pixel size (3 at 720p, 4 at 1080p) */
    int x0 = 3 * s, top = wh - 3 * s;      /* GL: y up from the bottom */
    glEnable(GL_SCISSOR_TEST);
    for (int pass = 0; pass < 2; pass++) {   /* a dark shadow, then the white text */
        int off = pass ? 0 : (s + 1) / 2 + 1;
        if (pass) glClearColor(1, 1, 1, 1); else glClearColor(0.05f, 0.05f, 0.1f, 1);
        int x = x0;
        for (const char *p = text; *p; p++, x += 6 * s) {
            const unsigned char *rows = NULL;
            for (size_t i = 0; i < sizeof FONT / sizeof *FONT; i++) if (FONT[i].c == *p) rows = FONT[i].rows;
            if (!rows) continue;
            for (int r = 0; r < 7; r++)
                for (int c = 0; c < 5; c++) {
                    if (!(rows[r] >> (4 - c) & 1)) continue;
                    int cx = (x - x0) / s + c, cy = r;   /* the dissolve: the same pixels drop out of text and shadow */
                    if (BAYER[cy & 3][cx & 3] >= alpha * 16) continue;
                    glScissor(x + c * s + off, top - (r + 1) * s - off, s, s);
                    glClear(GL_COLOR_BUFFER_BIT);
                }
        }
    }
    glDisable(GL_SCISSOR_TEST);
}

void window_present(unsigned efb_tex, int sx, int sy, int sw, int sh, int efb_w, int efb_h) {
    if (!win) return;
    static GLuint rfbo;
    if (!rfbo) glGenFramebuffers(1, &rfbo);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, rfbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, efb_tex, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    int ww, wh;
    SDL_GetWindowSize_(win, &ww, &wh);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    /* the frame is rendered for this window's shape (dynamic aspect): fill it, no bars */
    int dw = ww, dh = wh, dx = 0, dy = 0;
    glBlitFramebuffer(sx, efb_h - sy, sx + sw, efb_h - (sy + sh), dx, dy + dh, dx + dw, dy, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    (void)efb_w;
    /* mods draw overlays here: window framebuffer bound, viewport = whole window */
    void mod_present(unsigned long long frame, int w, int h);
    extern GPUState g_gpu;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, ww, wh);
    osd_draw(ww, wh);
    mod_present(g_gpu.frames, ww, wh);
    const char *shot = ENV("RT_WINSHOT");   /* debugging: RT_WINSHOT=<frame>:<file.ppm> saves the window's picture */
    if (shot && (unsigned long long)atoll(shot) == g_gpu.frames && strchr(shot, ':')) {
        unsigned char *px = malloc((size_t)ww * wh * 4);
        FILE *f = px ? fopen(strchr(shot, ':') + 1, "wb") : NULL;
        if (f) {
            glReadPixels(0, 0, ww, wh, GL_RGBA, GL_UNSIGNED_BYTE, px);
            fprintf(f, "P6\n%d %d\n255\n", ww, wh);
            for (int y = wh - 1; y >= 0; y--)
                for (int x = 0; x < ww; x++) fwrite(px + 4 * ((size_t)y * ww + x), 1, 3, f);
            fclose(f);
        }
        free(px);
    }
    SDL_GL_SwapWindow_(win);
}
