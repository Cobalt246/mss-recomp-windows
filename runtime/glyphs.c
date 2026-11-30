/* Button glyphs: the game draws its Wii Remote button icons (A, B, 1, 2, +, -, C, Z, d-pad, HOME, the
 * shake hand) from one 128x128 font texture, in a big and a small size. When the renderer loads that
 * texture it asks here for a replacement: a 4x copy with each icon redrawn as the input bound to what
 * the icon stands for in the current part of the game (controls_glyph_actions), drawn for the kind of
 * device the player last used (keyboard / mouse, Xbox, PlayStation, Nintendo). The replacement is
 * rebuilt whenever glyphs_signature() changes (another part of the game, another device, new bindings).
 *
 * Drawn like the originals: white shapes with a dark outline, dark symbols inside. Shapes are signed
 * distance functions (smooth edges at any size); text comes from Windows GDI. RT_GLYPHS=off keeps the
 * game's own icons; RT_GLYPHS=keyboard|xbox|ps|nintendo forces a style. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "gpu.h"
#include "input.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define SC 4                        /* replacement scale */
#define FONT_HASH 0x373663DAu             /* tex_hash of the button font's texture data (see glyphs_is_button_font) */

/* where each icon sits in the 128x128 texture (bounding box of the original, 1x pixels) */
static const struct { u8 icon; u8 x0, y0, x1, y1; } CELLS[] = {
    /* big */
    {GI_A, 3, 3, 20, 20}, {GI_B, 24, 3, 41, 20}, {GI_1, 45, 3, 62, 20}, {GI_2, 66, 3, 83, 20},
    {GI_PLUS, 3, 24, 20, 41}, {GI_MINUS, 24, 24, 41, 41}, {GI_C, 45, 24, 62, 41}, {GI_Z, 66, 23, 84, 42},
    {GI_SHAKE, 88, 22, 107, 39}, {GI_DPAD, 2, 44, 21, 63}, {GI_HOME, 23, 45, 41, 63},
    /* small */
    {GI_A, 3, 71, 18, 86}, {GI_B, 22, 71, 37, 86}, {GI_1, 41, 71, 56, 86}, {GI_2, 60, 71, 75, 86},
    {GI_PLUS, 3, 90, 18, 105}, {GI_MINUS, 22, 90, 37, 105}, {GI_C, 41, 90, 56, 105}, {GI_Z, 60, 90, 75, 105},
    {GI_DPAD, 2, 108, 19, 125}, {GI_HOME, 22, 109, 37, 124},
};
#define NCELLS (int)(sizeof CELLS / sizeof *CELLS)

static int glyphs_off(void) { const char *g = ENV("RT_GLYPHS"); return g && !strcmp(g, "off"); }

int glyphs_is_button_font(int fmt, int w, int h, unsigned hash) {
    if (fmt != 8 || w != 128 || h != 128 || glyphs_off()) return 0;
    if (input_player_mode(0) != MODE_GAMEPAD) return 0;   /* a Wii Remote (emulated or real): the game's own icons */
    if (ENV("RT_GLYPHLOG")) fprintf(stderr, "glyphs: C4 128x128 texture, hash %08X\n", hash);
    return hash == FONT_HASH;
}

/* ---------------------------------------------------------------- what each icon shows */

typedef struct { char bind[4][48]; int n; } IconBind;   /* n = 0: keep the game's icon */

static void icon_bindings(int icon, int style, IconBind *ib) {
    int acts[4];
    memset(ib, 0, sizeof *ib);
    int n = controls_glyph_actions(icon, acts);
    for (int i = 0; i < n; i++)
        if (!input_binding_for((Action)acts[i], style, ib->bind[i], sizeof ib->bind[i])) {
            if (icon == GI_DPAD) return;   /* a direction without a binding: keep the d-pad */
            n = 0;
            break;
        }
    if (!n) {   /* the plain Wii button's own action */
        static const int WII[GI_COUNT] = {[GI_A] = ACT_WII_A + 1, [GI_B] = ACT_WII_B + 1, [GI_1] = ACT_WII_1 + 1,
                                          [GI_2] = ACT_WII_2 + 1, [GI_C] = ACT_WII_C + 1, [GI_Z] = ACT_WII_Z + 1,
                                          [GI_SHAKE] = ACT_WII_SHAKE + 1};
        if (!WII[icon] || !input_binding_for((Action)(WII[icon] - 1), style, ib->bind[0], sizeof ib->bind[0])) return;
        n = 1;
    }
    ib->n = n;
}

unsigned glyphs_signature(void) {
    static u64 at = ~0ull;
    static unsigned sig;
    if (at == g_gpu.frames) return sig;
    at = g_gpu.frames;
    int style = input_glyph_style();
    unsigned h = 2166136261u ^ (unsigned)style;
    for (int icon = 0; icon < GI_COUNT; icon++) {
        IconBind ib;
        icon_bindings(icon, style, &ib);
        h = (h ^ (unsigned)ib.n) * 16777619u;
        for (int i = 0; i < ib.n; i++)
            for (const char *p = ib.bind[i]; *p; p++) h = (h ^ (u8)*p) * 16777619u;
    }
    return sig = h;
}

/* ---------------------------------------------------------------- drawing */

typedef struct { float *px; int w, h; } Canvas;   /* premultiplied RGBA, 0..1 */
typedef float (*Sdf)(float x, float y, const float *p);

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static void blend(Canvas *c, int x, int y, float g, float a) {   /* gray g with coverage a, over */
    if (x < 0 || y < 0 || x >= c->w || y >= c->h || a <= 0) return;
    float *d = c->px + 4 * (y * c->w + x);
    for (int k = 0; k < 3; k++) d[k] = g * a + d[k] * (1 - a);
    d[3] = a + d[3] * (1 - a);
}

static float sd_circle(float x, float y, const float *p) { return hypotf(x - p[0], y - p[1]) - p[2]; }
static float sd_ring(float x, float y, const float *p) { return fabsf(hypotf(x - p[0], y - p[1]) - p[2]) - p[3]; }
static float sd_rbox(float x, float y, const float *p) {   /* cx cy hw hh radius */
    float qx = fabsf(x - p[0]) - p[2] + p[4], qy = fabsf(y - p[1]) - p[3] + p[4];
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    return hypotf(ox, oy) + fminf(fmaxf(qx, qy), 0) - p[4];
}
static float sd_capsule(float x, float y, const float *p) {   /* ax ay bx by r */
    float px = x - p[0], py = y - p[1], bx = p[2] - p[0], by = p[3] - p[1];
    float t = clamp01((px * bx + py * by) / (bx * bx + by * by + 1e-6f));
    return hypotf(px - bx * t, py - by * t) - p[4];
}
static float sd_tri(float x, float y, const float *p) {   /* filled triangle p0 p1 p2 (clockwise or not) */
    float d = -1e9f;
    float s = (p[2] - p[0]) * (p[5] - p[1]) - (p[3] - p[1]) * (p[4] - p[0]) > 0 ? 1 : -1;
    for (int i = 0; i < 3; i++) {
        float ax = p[2 * i], ay = p[2 * i + 1], bx = p[2 * ((i + 1) % 3)], by = p[2 * ((i + 1) % 3) + 1];
        float ex = bx - ax, ey = by - ay, l = hypotf(ex, ey) + 1e-6f;
        float e = s * ((x - ax) * ey - (y - ay) * ex) / l;
        if (e > d) d = e;
    }
    return d;
}
static float sd_dpad(float x, float y, const float *p) {   /* cx cy arm (half length) half-width radius */
    float a[5] = {p[0], p[1], p[2], p[3], p[4]}, b[5] = {p[0], p[1], p[3], p[2], p[4]};
    return fminf(sd_rbox(x, y, a), sd_rbox(x, y, b));
}

/* a shape: white (or gray g) fill with a dark outline of width ow; ow 0 = plain fill */
static void shape(Canvas *c, Sdf f, const float *p, float reach, float cx, float cy, float g, float ow) {
    int x0 = (int)(cx - reach - ow - 2), x1 = (int)(cx + reach + ow + 2), y0 = (int)(cy - reach - ow - 2), y1 = (int)(cy + reach + ow + 2);
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            float d = f(x + 0.5f, y + 0.5f, p);
            if (ow > 0) blend(c, x, y, 0.08f, clamp01(0.5f - (d - ow)));
            blend(c, x, y, g, clamp01(0.5f - d));
        }
}
#define INK 0.08f

/* text (UTF-8), dark, centred on cx,cy, shrunk to fit maxw x maxh */
static void text(Canvas *c, float cx, float cy, float maxw, float maxh, const char *utf8, float g) {
#ifdef _WIN32
    wchar_t ws[32];
    int len = MultiByteToWideChar(CP_UTF8, 0, utf8, -1, ws, 32) - 1;
    if (len <= 0) return;
    int W = (int)maxw + 16, H = (int)maxh + 16;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi = {{sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0}, {{0, 0, 0, 0}}};
    u8 *bits = NULL;
    HBITMAP bm = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bm) { DeleteDC(dc); return; }
    HGDIOBJ oldbm = SelectObject(dc, bm);
    int fh = (int)(maxh * 1.3f);
    HFONT f = NULL;
    SIZE sz = {0, 0};
    for (;;) {
        f = CreateFontW(-fh, 0, 0, 0, FW_BLACK, 0, 0, 0, DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                        ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
        SelectObject(dc, f);
        GetTextExtentPoint32W(dc, ws, len, &sz);
        if (fh <= 6) break;
        /* the visible height of capitals is ~0.72 of the em size */
        if (sz.cx <= maxw * 1.05f && fh * 0.72f <= maxh) break;
        DeleteObject(f);
        fh--;
    }
    memset(bits, 0, (size_t)W * H * 4);
    SetTextColor(dc, RGB(255, 255, 255));
    SetBkMode(dc, TRANSPARENT);
    TextOutW(dc, (W - sz.cx) / 2, (H - sz.cy) / 2, ws, len);
    GdiFlush();
    int bx0 = W, by0 = H, bx1 = -1, by1 = -1;   /* the ink's bounding box, to centre what is visible */
    for (int y = 0; y < H; y++)
        for (int x = 0; x < W; x++)
            if (bits[4 * (y * W + x) + 1] > 8) { if (x < bx0) bx0 = x; if (x > bx1) bx1 = x; if (y < by0) by0 = y; if (y > by1) by1 = y; }
    if (bx1 >= 0) {
        int ox = (int)lrintf(cx - (bx0 + bx1 + 1) / 2.0f), oy = (int)lrintf(cy - (by0 + by1 + 1) / 2.0f);
        for (int y = by0; y <= by1; y++)
            for (int x = bx0; x <= bx1; x++) blend(c, x + ox, y + oy, g, bits[4 * (y * W + x) + 1] / 255.0f);
    }
    SelectObject(dc, oldbm);
    DeleteObject(f);
    DeleteObject(bm);
    DeleteDC(dc);
#else
    (void)c; (void)cx; (void)cy; (void)maxw; (void)maxh; (void)utf8; (void)g;
#endif
}

/* ---- the pieces */

static void disc(Canvas *c, float cx, float cy, float r) {
    float p[3] = {cx, cy, r * 0.88f};
    shape(c, sd_circle, p, r, cx, cy, 1, r * 0.12f);
}
static void pill(Canvas *c, float cx, float cy, float hw, float hh, float rad) {
    float o = hh * 0.2f, p[5] = {cx, cy, hw - o, hh - o, rad};
    shape(c, sd_rbox, p, hw > hh ? hw : hh, cx, cy, 1, o);
}
static void label_disc(Canvas *c, float cx, float cy, float r, const char *s) {
    disc(c, cx, cy, r);
    text(c, cx, cy, r * 1.25f, r * 0.95f, s, INK);
}
static void arrow(Canvas *c, float cx, float cy, float s, int dir) {   /* small filled triangle, 0 up 1 down 2 left 3 right */
    static const float dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
    float fx = dx[dir], fy = dy[dir], nx = -fy, ny = fx;
    float p[6] = {cx + fx * s, cy + fy * s, cx - fx * s * 0.5f + nx * s, cy - fy * s * 0.5f + ny * s,
                  cx - fx * s * 0.5f - nx * s, cy - fy * s * 0.5f - ny * s};
    shape(c, sd_tri, p, s * 1.2f, cx, cy, INK, 0);
}

static void face_button(Canvas *c, float cx, float cy, float r, int idx, int style) {   /* idx: a b x y */
    if (style == GS_PLAYSTATION) {
        disc(c, cx, cy, r);
        float t = r * 0.1f, s = r * 0.42f;
        if (idx == 0) {   /* cross */
            float p1[5] = {cx - s, cy - s, cx + s, cy + s, t}, p2[5] = {cx - s, cy + s, cx + s, cy - s, t};
            shape(c, sd_capsule, p1, r, cx, cy, INK, 0);
            shape(c, sd_capsule, p2, r, cx, cy, INK, 0);
        } else if (idx == 1) {   /* circle */
            float p[4] = {cx, cy, s, t};
            shape(c, sd_ring, p, r, cx, cy, INK, 0);
        } else if (idx == 2) {   /* square */
            float q = s * 0.85f, e[4][4] = {{-q, -q, q, -q}, {q, -q, q, q}, {q, q, -q, q}, {-q, q, -q, -q}};
            for (int i = 0; i < 4; i++) { float p[5] = {cx + e[i][0], cy + e[i][1], cx + e[i][2], cy + e[i][3], t}; shape(c, sd_capsule, p, r, cx, cy, INK, 0); }
        } else {   /* triangle */
            float v[3][2] = {{0, -s}, {s * 0.95f, s * 0.68f}, {-s * 0.95f, s * 0.68f}};
            for (int i = 0; i < 3; i++) {
                float p[5] = {cx + v[i][0], cy + v[i][1], cx + v[(i + 1) % 3][0], cy + v[(i + 1) % 3][1], t};
                shape(c, sd_capsule, p, r, cx, cy, INK, 0);
            }
        }
        return;
    }
    static const char *XB[4] = {"A", "B", "X", "Y"}, *NIN[4] = {"B", "A", "Y", "X"};   /* by position */
    label_disc(c, cx, cy, r, style == GS_NINTENDO ? NIN[idx] : XB[idx]);
}

static void wide_label(Canvas *c, float cx, float cy, float r, float maxhw, const char *s, int keycap) {
    size_t n = strlen(s);
    int short_ = n <= 2 || (n <= 3 && (u8)s[0] >= 0xE0);   /* 1-2 letters, or one arrow */
    float hw = short_ ? r * 0.92f : fminf(r * 1.3f, maxhw), hh = keycap ? r * 0.88f : r * 0.62f;
    if (!short_ && keycap) hh = r * 0.7f;
    pill(c, cx, cy, hw, hh, keycap ? r * 0.28f : hh * 0.9f);
    text(c, cx, cy, hw * 1.55f, hh * 1.05f, s, INK);
}

static void dpad(Canvas *c, float cx, float cy, float r, int dir) {   /* dir -1: none highlighted */
    float o = r * 0.12f, p[5] = {cx, cy, r * 0.9f - o, r * 0.33f - o, r * 0.08f};
    shape(c, sd_dpad, p, r, cx, cy, 1, o);
    if (dir >= 0) {
        static const float dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
        arrow(c, cx + dx[dir] * r * 0.52f, cy + dy[dir] * r * 0.52f, r * 0.2f, dir);
    }
}

static void stick(Canvas *c, float cx, float cy, float r, const char *name, int dir) {
    disc(c, cx, cy, r);
    float p[4] = {cx, cy, r * 0.56f, r * 0.05f};
    shape(c, sd_ring, p, r, cx, cy, INK, 0);
    text(c, cx, cy, r * 0.8f, r * 0.55f, name, INK);
    if (dir >= 0) {
        static const float dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
        arrow(c, cx + dx[dir] * r * 0.72f, cy + dy[dir] * r * 0.72f, r * 0.13f, dir);
    }
}

static void mouse(Canvas *c, float cx, float cy, float r, int button) {   /* 0 left 1 middle 2 right */
    float o = r * 0.1f, hw = r * 0.62f, hh = r * 0.9f, p[5] = {cx, cy, hw - o, hh - o, hw * 0.85f};
    shape(c, sd_rbox, p, r, cx, cy, 1, o);
    float top = cy - hh + o, split = cy - hh * 0.15f;
    for (int y = (int)top; y < (int)split; y++)   /* the pressed button's area, inside the body */
        for (int x = (int)(cx - hw); x <= (int)(cx + hw); x++) {
            float fx = x + 0.5f - cx, inside = clamp01(0.5f - sd_rbox(x + 0.5f, y + 0.5f, p) - o * 0.6f);
            float cov = button == 0 ? clamp01(-fx - o * 0.3f) : button == 2 ? clamp01(fx - o * 0.3f) : clamp01(r * 0.12f - fabsf(fx));
            blend(c, x, y, INK, inside * cov);
        }
    float l[5] = {cx - hw + o, split, cx + hw - o, split, o * 0.35f}, m[5] = {cx, top, cx, split, o * 0.35f};
    shape(c, sd_capsule, l, r, cx, cy, INK, 0);
    shape(c, sd_capsule, m, r, cx, cy, INK, 0);
}

static const char *key_label(const char *k, char *buf, int n) {
    static const struct { const char *name, *label; } K[] = {
        {"Space", "SPACE"}, {"Return", "ENTER"}, {"Keypad Enter", "ENTER"}, {"Backspace", "BKSP"}, {"Escape", "ESC"},
        {"Left Shift", "SHIFT"}, {"Right Shift", "SHIFT"}, {"Left Ctrl", "CTRL"}, {"Right Ctrl", "CTRL"},
        {"Left Alt", "ALT"}, {"Right Alt", "ALT"}, {"Tab", "TAB"}, {"CapsLock", "CAPS"}, {"Delete", "DEL"},
        {"Insert", "INS"}, {"PageUp", "PGUP"}, {"PageDown", "PGDN"}, {"Home", "HOME"}, {"End", "END"},
        {"Up", "\xE2\x86\x91"}, {"Down", "\xE2\x86\x93"}, {"Left", "\xE2\x86\x90"}, {"Right", "\xE2\x86\x92"}};
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) if (!strcmp(k, K[i].name)) return K[i].label;
    if (!strncmp(k, "Keypad ", 7)) k += 7;
    int j = 0;
    for (; k[j] && j < n - 1; j++) buf[j] = (char)((k[j] >= 'a' && k[j] <= 'z') ? k[j] - 32 : k[j]);
    buf[j] = 0;
    return buf;
}

static int dir_of(const char *s) {   /* "up" "down" "left" "right" / axis "-"/"+" handled by caller */
    return !strcmp(s, "up") ? 0 : !strcmp(s, "down") ? 1 : !strcmp(s, "left") ? 2 : !strcmp(s, "right") ? 3 : -1;
}

/* one binding as a glyph */
static void draw_binding(Canvas *c, float cx, float cy, float r, float maxhw, const char *b, int style) {
    char buf[32];
    if (!strncmp(b, "key:", 4)) { wide_label(c, cx, cy, r, maxhw, key_label(b + 4, buf, sizeof buf), 1); return; }
    if (!strncmp(b, "mouse:", 6)) {
        const char *m = b + 6;
        if (!strcmp(m, "left") || !strcmp(m, "middle") || !strcmp(m, "right")) mouse(c, cx, cy, r, !strcmp(m, "left") ? 0 : !strcmp(m, "middle") ? 1 : 2);
        else wide_label(c, cx, cy, r, maxhw, !strcmp(m, "x1") ? "M4" : "M5", 1);
        return;
    }
    if (!strncmp(b, "pad:", 4)) {
        const char *s = b + 4;
        static const char *FACE[4] = {"a", "b", "x", "y"};
        for (int i = 0; i < 4; i++) if (!strcmp(s, FACE[i])) { face_button(c, cx, cy, r, i, style); return; }
        int d = dir_of(s);
        if (d >= 0) { dpad(c, cx, cy, r, d); return; }
        int ps = style == GS_PLAYSTATION, nin = style == GS_NINTENDO;
        const char *l = NULL;
        if (!strcmp(s, "lb")) l = ps ? "L1" : nin ? "L" : "LB";
        else if (!strcmp(s, "rb")) l = ps ? "R1" : nin ? "R" : "RB";
        else if (!strcmp(s, "lt")) l = ps ? "L2" : nin ? "ZL" : "LT";
        else if (!strcmp(s, "rt")) l = ps ? "R2" : nin ? "ZR" : "RT";
        else if (!strcmp(s, "start")) l = ps ? "OPT" : nin ? "+" : "MENU";
        else if (!strcmp(s, "back")) l = ps ? "SHARE" : nin ? "\xE2\x88\x92" : "VIEW";
        else if (!strcmp(s, "guide")) l = "HOME";
        if (l) { if (nin && (!strcmp(s, "start") || !strcmp(s, "back"))) label_disc(c, cx, cy, r, l); else wide_label(c, cx, cy, r, maxhw, l, 0); return; }
        if (!strcmp(s, "ls") || !strcmp(s, "rs")) { label_disc(c, cx, cy, r, ps ? (s[0] == 'l' ? "L3" : "R3") : (s[0] == 'l' ? "LS" : "RS")); return; }
        if (s[1] == 'x' || s[1] == 'y') {   /* stick direction */
            size_t n = strlen(s);
            int neg = n && s[n - 1] == '-', dd = s[1] == 'x' ? (neg ? 2 : 3) : (neg ? 0 : 1);
            stick(c, cx, cy, r, s[0] == 'l' ? "L" : "R", dd);
            return;
        }
    }
    if (!strncmp(b, "joy:", 4)) {
        const char *s = b + 4;
        if (*s == 'b') { snprintf(buf, sizeof buf, "%d", atoi(s + 1) + 1); label_disc(c, cx, cy, r, buf); return; }
        if (*s == 'h') { while (*++s >= '0' && *s <= '9') ; dpad(c, cx, cy, r, dir_of(s)); return; }
        if (*s == 'a') { snprintf(buf, sizeof buf, "A%d", atoi(s + 1)); stick(c, cx, cy, r, buf, strchr(s, '-') ? 2 : 3); return; }
    }
}

/* the d-pad icon: movement, from 2 (left, right) or 4 (up, down, left, right) bindings */
static void draw_movement(Canvas *c, float cx, float cy, float r, float maxhw, const IconBind *ib, int style) {
    int n = ib->n, alldpad = 1, allkeys = 1, stickc = 0;
    for (int i = 0; i < n; i++) {
        const char *b = ib->bind[i];
        if (!(!strncmp(b, "pad:", 4) && dir_of(b + 4) >= 0) && strncmp(b, "joy:h", 5)) alldpad = 0;
        if (strncmp(b, "key:", 4)) allkeys = 0;
        char sc = !strncmp(b, "pad:", 4) && (b[5] == 'x' || b[5] == 'y') ? b[4] : 0;
        if (i == 0) stickc = sc;
        else if (sc != stickc) stickc = 0;
    }
    if (alldpad) { dpad(c, cx, cy, r, -1); return; }
    if (stickc) { stick(c, cx, cy, r, stickc == 'l' ? "L" : "R", -1); return; }
    if (allkeys && n == 4 && !strcmp(ib->bind[0], "key:Up") && !strcmp(ib->bind[1], "key:Down") &&
        !strcmp(ib->bind[2], "key:Left") && !strcmp(ib->bind[3], "key:Right")) {   /* the arrow keys */
        pill(c, cx, cy, r * 0.92f, r * 0.88f, r * 0.28f);
        for (int d = 0; d < 4; d++) {
            static const float dx[4] = {0, 0, -1, 1}, dy[4] = {-1, 1, 0, 0};
            arrow(c, cx + dx[d] * r * 0.42f, cy + dy[d] * r * 0.42f, r * 0.2f, d);
        }
        return;
    }
    if (allkeys) {
        static const int ORDER4[4] = {0, 2, 1, 3};   /* up left down right: "WASD" */
        char lab[48] = "", buf[32];
        for (int i = 0; i < n; i++) {
            const char *k = key_label(ib->bind[n == 4 ? ORDER4[i] : i] + 4, buf, sizeof buf);
            if (strlen(lab) + strlen(k) < sizeof lab - 1) strcat(lab, k);
        }
        wide_label(c, cx, cy, r, maxhw, lab, 1);
        return;
    }
    draw_binding(c, cx, cy, r, maxhw, ib->bind[n == 4 ? 2 : 0], style);
}

unsigned char *glyphs_build(const unsigned char *rgba, int w, int h, int *ow, int *oh) {
    int W = w * SC, H = h * SC, style = input_glyph_style();
    Canvas c = {calloc((size_t)W * H * 4, sizeof(float)), W, H};
    if (!c.px) return NULL;
    for (int y = 0; y < H; y++)   /* the original, scaled up (bilinear), premultiplied */
        for (int x = 0; x < W; x++) {
            float fx = (x + 0.5f) / SC - 0.5f, fy = (y + 0.5f) / SC - 0.5f;
            int x0 = (int)floorf(fx), y0 = (int)floorf(fy);
            float tx = fx - x0, ty = fy - y0, acc[4] = {0, 0, 0, 0};
            for (int k = 0; k < 4; k++) {
                int sx = x0 + (k & 1), sy = y0 + (k >> 1);
                sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
                sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
                float wt = ((k & 1) ? tx : 1 - tx) * ((k >> 1) ? ty : 1 - ty);
                const u8 *s = rgba + 4 * (sy * w + sx);
                float a = s[3] / 255.0f;
                for (int q = 0; q < 3; q++) acc[q] += wt * s[q] / 255.0f * a;
                acc[3] += wt * a;
            }
            memcpy(c.px + 4 * (y * W + x), acc, sizeof acc);
        }
    for (int i = 0; i < NCELLS; i++) {
        IconBind ib;
        icon_bindings(CELLS[i].icon, style, &ib);
        if (!ib.n) continue;
        int x0 = CELLS[i].x0 * SC - SC, y0 = CELLS[i].y0 * SC - SC, x1 = (CELLS[i].x1 + 2) * SC, y1 = (CELLS[i].y1 + 2) * SC;
        for (int y = y0; y < y1; y++)   /* clear the game's icon */
            for (int x = x0; x < x1; x++) if (x >= 0 && y >= 0 && x < W && y < H) memset(c.px + 4 * (y * W + x), 0, 4 * sizeof(float));
        float cx = (CELLS[i].x0 + CELLS[i].x1 + 1) * SC / 2.0f, cy = (CELLS[i].y0 + CELLS[i].y1 + 1) * SC / 2.0f;
        float r = (CELLS[i].y1 - CELLS[i].y0 + 1) * SC / 2.0f, maxhw = (CELLS[i].x1 - CELLS[i].x0 + 3) * SC / 2.0f;
        if (CELLS[i].icon == GI_DPAD && ib.n > 1) draw_movement(&c, cx, cy, r, maxhw, &ib, style);
        else draw_binding(&c, cx, cy, r, maxhw, ib.bind[0], style);
    }
    u8 *out = malloc((size_t)W * H * 4);
    if (out)
        for (int i = 0; i < W * H; i++) {   /* back to straight alpha */
            float *p = c.px + 4 * i, a = p[3];
            for (int q = 0; q < 3; q++) out[4 * i + q] = (u8)lrintf(clamp01(a > 0 ? p[q] / a : 0) * 255);
            out[4 * i + 3] = (u8)lrintf(clamp01(a) * 255);
        }
    free(c.px);
    *ow = W;
    *oh = H;
    return out;
}
