/* Window and presentation through SDL2, loaded at run time (no SDL headers needed). Without a display
 * (or without libSDL2) the renderer runs headless instead. Input: window events, Esc (quit) and
 * Alt+Enter / F11 (fullscreen) here, the mouse pointer, and every bound action through input.c. */
#include "glapi.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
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
    mod_present(g_gpu.frames, ww, wh);
    SDL_GL_SwapWindow_(win);
}
