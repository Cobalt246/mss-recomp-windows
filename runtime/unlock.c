/* "Unlock everything" (RT_UNLOCK_ALL=1, launcher: Unlock everything): play with a completed save
 * without touching your own.
 *
 * The save file (title 00010000/524d4245, file "gamedata", 0x6020 bytes: data, then at 0x6000 a
 * checksum = the sum of the big-endian 32-bit words before it) holds the three save files ("File 1-3")
 * as 0x16C0-byte slots from 0x1BA0: at +0x20 the time the file was made (u64), at +0x28 1 if the file
 * exists, at +0x37 its progress block. The game keeps its unlocks (characters, star players, stadiums,
 * night games, movies, extras) in that block; in memory the playing file's block is pointed to by the
 * word at 0x80795EC0 (r13 - 0x300). The table below is what a 100% save has there and a new save
 * doesn't; the first 0x1E bytes (the player's settings) are left alone, and so is everything else
 * (records, Challenge-mode slots, drawings).
 *
 * With the option on, the game runs on its own NAND folder (nand-unlocked, a copy of your nand
 * folder the first time). Whenever the save is loaded or saved, a file that doesn't exist becomes a
 * copy of the first one that does (as the game's own Copy data does), and every file gets the table:
 * three 100% files.
 *
 * The files' pictures (the drawings on the file select screen, oekaki_0-2) are replaced by built-in
 * ones, unlock_picture.h (made with tools/unlock_picture.py). A picture file: a 0x60-byte header, the
 * drawing palette (16 x RGB565) at 0x40, a 256 x 256 C4 image (8 x 8 tiles) at 0x60, the sum of the
 * big-endian 32-bit words before it at 0x8060, zeros to 0x8080. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "runtime.h"
#include "platform.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#define SAVE_SIZE 0x6020
#define SUM_AT 0x6000
#define SLOT_AT 0x1BA0          /* File 1's slot; File 2 and 3 follow */
#define SLOT_SIZE 0x16C0
#define SLOT_EXISTS 0x28        /* in a slot: 1 if the file exists */
#define SLOT_BLOCK 0x37         /* in a slot: the progress block */
#define BLOCK_PTR 0x80795EC0u   /* where the game keeps its address in memory */
#define PIC_SIZE 0x8080
#include "unlock_picture.h"

static const struct { u16 off; u8 n, v; } TABLE[] = {
    {0x01E, 19, 0x01},
    {0x061, 1, 0x01}, {0x073, 1, 0x01}, {0x085, 1, 0x01}, {0x097, 1, 0x02}, {0x098, 1, 0x01}, {0x099, 1, 0x01},
    {0x0A0, 2, 0x01}, {0x0A4, 1, 0x01}, {0x0A9, 2, 0x01}, {0x0B3, 1, 0x01}, {0x0B5, 1, 0x01}, {0x0BA, 2, 0x01},
    {0x0C1, 1, 0x02}, {0x0C3, 1, 0x01}, {0x0C6, 1, 0x01}, {0x0CC, 1, 0x01}, {0x0D5, 1, 0x01}, {0x0D7, 1, 0x01},
    {0x0DD, 1, 0x01}, {0x0E3, 1, 0x02}, {0x0E6, 1, 0x01}, {0x0E8, 1, 0x01}, {0x0EE, 1, 0x01}, {0x0F4, 1, 0x02},
    {0x0F7, 1, 0x01}, {0x0F9, 1, 0x01}, {0x0FE, 1, 0x01}, {0x101, 1, 0x02}, {0x106, 1, 0x01}, {0x10F, 1, 0x01},
    {0x113, 1, 0x03}, {0x118, 1, 0x01}, {0x125, 1, 0x02}, {0x12A, 1, 0x01}, {0x12C, 1, 0x01}, {0x136, 1, 0x02},
    {0x13B, 1, 0x01}, {0x13D, 1, 0x01}, {0x147, 1, 0x02}, {0x14C, 1, 0x01}, {0x14E, 1, 0x01}, {0x159, 1, 0x01},
    {0x15F, 1, 0x01}, {0x164, 2, 0x01}, {0x16D, 1, 0x01}, {0x175, 1, 0x01},
    {0x197, 41, 0x01},                     /* MVP marks */
    {0x1C2, 63, 0x01},                     /* star players, stadium repairs ... */
    {0x203, 1, 0x01}, {0x205, 1, 0x01}, {0x207, 1, 0x01},
    {0x209, 71, 0x02},                     /* characters */
    {0x256, 3, 0x01}, {0x25A, 10, 0x01}, {0x265, 2, 0x01}, {0x269, 5, 0x01}, {0x26F, 3, 0x01}, {0x273, 1, 0x01},
    {0x275, 5, 0x01}, {0x27D, 5, 0x01}, {0x283, 2, 0x01}, {0x28C, 1, 0x01}, {0x28F, 1, 0x01}, {0x293, 1, 0x01},
    {0x299, 3, 0x01}, {0x29D, 2, 0x01}, {0x2A0, 2, 0x01}, {0x2A3, 2, 0x01}, {0x2A6, 2, 0x01}, {0x2A9, 2, 0x01},
    {0x2AC, 2, 0x01}, {0x2AF, 2, 0x01}, {0x2B2, 2, 0x01},
};

/* not during netplay: there the host unlocks the save it sends (net.c), so every player runs the same */
int unlock_on(void) { const char *e = ENV("RT_UNLOCK_ALL"); return e && !strcmp(e, "1") && !net_active(); }

static void apply(u8 *block) {
    for (size_t i = 0; i < sizeof TABLE / sizeof *TABLE; i++) memset(block + TABLE[i].off, TABLE[i].v, TABLE[i].n);
}

static u32 checksum(const u8 *d) {
    u32 s = 0;
    for (int i = 0; i < SUM_AT; i += 4) s += (u32)d[i] << 24 | (u32)d[i + 1] << 16 | (u32)d[i + 2] << 8 | d[i + 3];
    return s;
}

/* a save file's bytes, unlocked (and its checksum redone); 0 if it isn't one */
int unlock_save_bytes(u8 *d, size_t len) {
    if (len != SAVE_SIZE || checksum(d) != ((u32)d[SUM_AT] << 24 | (u32)d[SUM_AT + 1] << 16 | (u32)d[SUM_AT + 2] << 8 | d[SUM_AT + 3]))
        return 0;
    int src = -1;
    for (int k = 0; k < 3 && src < 0; k++) if (d[SLOT_AT + k * SLOT_SIZE + SLOT_EXISTS]) src = k;
    for (int k = 0; k < 3 && src >= 0; k++) {
        u8 *slot = d + SLOT_AT + k * SLOT_SIZE;
        if (!slot[SLOT_EXISTS]) memcpy(slot, d + SLOT_AT + src * SLOT_SIZE, SLOT_SIZE);   /* an empty file: a copy */
        apply(slot + SLOT_BLOCK);
    }
    if (src < 0) apply(d + SLOT_AT + SLOT_BLOCK);   /* no file yet (the game makes File 1's block anyway) */
    u32 s = checksum(d);
    d[SUM_AT] = (u8)(s >> 24); d[SUM_AT + 1] = (u8)(s >> 16); d[SUM_AT + 2] = (u8)(s >> 8); d[SUM_AT + 3] = (u8)s;
    return 1;
}

/* the save file on disk (host path), unlocked in place */
void unlock_save_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return;
    static u8 d[SAVE_SIZE + 1];
    size_t n = fread(d, 1, sizeof d, f);
    fclose(f);
    static u8 old[SAVE_SIZE];
    memcpy(old, d, SAVE_SIZE);
    if (!unlock_save_bytes(d, n) || !memcmp(old, d, SAVE_SIZE)) return;
    f = fopen(path, "wb");
    if (!f) return;
    fwrite(d, 1, SAVE_SIZE, f);
    fclose(f);
    fprintf(stderr, "unlock: save unlocked\n");
}

/* the progress block in memory (after the game made a new save: it doesn't read it back) */
void unlock_memory(void) {
    u32 p = mr32(BLOCK_PTR);
    if (p < 0x80000000u || p + 0x2BC > 0x81800000u) return;
    apply(MEM + p);
}

/* is this NAND path the save file? */
int unlock_is_save(const char *nand_path) {
    return !strcmp(nand_path, "/title/00010000/524d4245/data/gamedata");
}

/* is this NAND path (leading / optional) one of the files' pictures? which: 1-3, 0 if not */
int unlock_is_picture(const char *nand_path) {
    if (*nand_path == '/') nand_path++;
    if (strncmp(nand_path, "title/00010000/524d4245/data/oekaki_", 36) || nand_path[36] < '0' || nand_path[36] > '2' || nand_path[37]) return 0;
    return nand_path[36] - '0' + 1;
}

/* the built-in picture of File n (1-3), NULL if it has none */
static const u8 *builtin_picture(int file) {
    switch (file) {
#if UNLOCK_PICTURE_FILE1
    case 1: return UNLOCK_PICTURE_FILE1_PIXELS;
#endif
#if UNLOCK_PICTURE_FILE2
    case 2: return UNLOCK_PICTURE_FILE2_PIXELS;
#endif
#if UNLOCK_PICTURE_FILE3
    case 3: return UNLOCK_PICTURE_FILE3_PIXELS;
#endif
    }
    return NULL;
}

/* File n's (1-3) picture file bytes replaced by its built-in picture; 0 if it has none or it isn't one */
int unlock_picture_bytes(int file, u8 *d, size_t len) {
    const u8 *px = builtin_picture(file);
    if (!px || len != PIC_SIZE) return 0;
    static const u8 head[32] = {0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x60, 0x00, 0x00, 0x00, 0x40, 0x01, 0x00, 0x01, 0x00,
                                0x01, 0x01, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x10, 0x01, 0x00};
    static const u16 pal[16] = {0x0020, 0x8C71, 0xEDF1, 0x6960, 0xB020, 0xDB21, 0xE700, 0x1CA0,
                                0x12E0, 0x35B1, 0x051B, 0x0234, 0x286E, 0x894F, 0xE435, 0xEF7E};
    memset(d, 0, PIC_SIZE);
    memcpy(d, head, sizeof head);
    for (int i = 0; i < 16; i++) { d[0x40 + 2 * i] = (u8)(pal[i] >> 8); d[0x41 + 2 * i] = (u8)pal[i]; }
    memcpy(d + 0x60, px, 0x8000);
    u32 s = 0;
    for (int i = 0; i < 0x8060; i += 4) s += (u32)d[i] << 24 | (u32)d[i + 1] << 16 | (u32)d[i + 2] << 8 | d[i + 3];
    d[0x8060] = (u8)(s >> 24); d[0x8061] = (u8)(s >> 16); d[0x8062] = (u8)(s >> 8); d[0x8063] = (u8)s;
    return 1;
}

/* File n's (1-3) picture file on disk (host path), replaced in place if it's there and different */
void unlock_picture_file(int file, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return;
    static u8 d[PIC_SIZE + 1], want[PIC_SIZE];
    size_t n = fread(d, 1, sizeof d, f);
    fclose(f);
    if (n != PIC_SIZE || !unlock_picture_bytes(file, want, PIC_SIZE) || !memcmp(d, want, PIC_SIZE)) return;
    f = fopen(path, "wb");
    if (!f) return;
    fwrite(want, 1, PIC_SIZE, f);
    fclose(f);
}

#ifdef _WIN32
static void copy_tree(const char *from, const char *to) {
    CreateDirectoryA(to, NULL);
    char pat[700];
    snprintf(pat, sizeof pat, "%s\\*", from);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char a[700], b[700];
        snprintf(a, sizeof a, "%s\\%s", from, fd.cFileName);
        snprintf(b, sizeof b, "%s\\%s", to, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) copy_tree(a, b);
        else CopyFileA(a, b, TRUE);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
#endif

/* the NAND folder for an unlocked game: nand-unlocked, started as a copy of nand */
void unlock_nand_root(char *root, size_t n) {
    char normal[600];
    snprintf(normal, sizeof normal, "%s/nand", plat_data_dir());
    snprintf(root, n, "%s/nand-unlocked", plat_data_dir());
    struct stat st;
    if (stat(root, &st)) {
#ifdef _WIN32
        if (!stat(normal, &st)) copy_tree(normal, root);
#endif
        fprintf(stderr, "unlock: new save folder %s\n", root);
    }
}
