/* The game disc, served from an extracted filesystem (dtk disc extract): disc offsets are mapped
 * to files through the partition's FST, exactly as the drive would see them. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "runtime.h"
#include "platform.h"

/* fd: opened on first read, kept; ov: an overlay (part of a file patched in, Riivolution offset=), which
 * wins over the file it lies in; path NULL: zeros (a file made longer by an overlay past its end) */
typedef struct { u64 off, size; char *path; intptr_t fd; int ov; } Region;
static Region *regions;
static int nregions, cap;
static u8 *fst;
static u32 fst_size;

static void add(u64 off, u64 size, const char *path) {
    if (nregions == cap) {
        cap = cap ? cap * 2 : 1024;
        regions = realloc(regions, cap * sizeof *regions);
    }
    regions[nregions++] = (Region){off, size, path ? strdup(path) : NULL, -1, 0};
}
static void add_ov(u64 off, u64 size, const char *path) {
    add(off, size, path);
    regions[nregions - 1].ov = 1;
}

static u8 *slurp(const char *path, u32 *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *b = malloc(n);
    if (fread(b, 1, n, f) != (size_t)n) { fclose(f); free(b); return NULL; }
    fclose(f);
    *size = (u32)n;
    return b;
}

#define BE(p) ((u32)(p)[0] << 24 | (u32)(p)[1] << 16 | (u32)(p)[2] << 8 | (p)[3])

/* walk FST directory entries [first, end) under host directory `dir` */
static u32 walk(const char *root, const char *dir, u32 i, u32 end, const char *strtab) {
    while (i < end) {
        const u8 *e = fst + 12 * i;
        const char *name = strtab + (BE(e) & 0xFFFFFF);
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, name);
        if (e[0]) {
            i = walk(root, path, i + 1, BE(e + 8), strtab);
        } else {
            char host[1200];
            snprintf(host, sizeof host, "%s/files%s", root, path);
            add((u64)BE(e + 4) << 2, BE(e + 8), host);   /* Wii FST offsets are stored >> 2 */
            i++;
        }
    }
    return i;
}

/* ---------------------------------------------------------------- Riivolution: the FST rebuilt with
 * replaced and added files (riivo.c). The table becomes a tree, the file patches apply to it, and it is
 * written out again; replaced and added files live past the end of the disc (from 4 GB up), where the
 * drive reads them from the patch's files on this PC. */

typedef struct { u64 at, len; char *host; } Overlay;   /* `len` bytes of `host` at `at` in the file */
typedef struct { char *name; int dir; u64 off, size, base; char *host; int *kids, nk; Overlay *ov; int nov; } Node;   /* base: bytes of host */
static Node *nodes;
static int nnodes;
static int node_new(const char *name, int dir) {
    nodes = realloc(nodes, (nnodes + 1) * sizeof *nodes);
    nodes[nnodes] = (Node){strdup(name), dir, 0, 0, 0, NULL, NULL, 0, NULL, 0};
    return nnodes++;
}
static void node_add(int parent, int kid) {
    Node *p = &nodes[parent];
    p->kids = realloc(p->kids, (p->nk + 1) * sizeof *p->kids);
    p->kids[p->nk++] = kid;
}
static u32 tree_read(const char *root, const char *dir, int parent, u32 i, u32 end, const char *strtab) {
    while (i < end) {
        const u8 *e = fst + 12 * i;
        const char *name = strtab + (BE(e) & 0xFFFFFF);
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", dir, name);
        int k = node_new(name, e[0] != 0);
        node_add(parent, k);
        if (e[0]) {
            i = tree_read(root, path, k, i + 1, BE(e + 8), strtab);
        } else {
            char host[1200];
            snprintf(host, sizeof host, "%s/files%s", root, path);
            nodes[k].off = (u64)BE(e + 4) << 2;
            nodes[k].size = nodes[k].base = BE(e + 8);
            nodes[k].host = strdup(host);
            i++;
        }
    }
    return i;
}
static int kid_named(int dir, const char *name, size_t len) {
    for (int k = 0; k < nodes[dir].nk; k++) {
        const char *n = nodes[nodes[dir].kids[k]].name;
        if (strlen(n) == len && !strncasecmp(n, name, len)) return nodes[dir].kids[k];
    }
    return -1;
}
static u64 virt = 0x100000000ull;   /* where the next replaced / added file goes */
static void node_replace(int k, const char *host, u64 size) {
    free(nodes[k].host);
    nodes[k].host = strdup(host);
    nodes[k].size = nodes[k].base = size;
    nodes[k].off = virt;
    nodes[k].nov = 0;   /* a whole new file: earlier partial patches are gone */
    virt = (virt + size + 0x7FFF) & ~0x7FFFull;
}
/* part of a file: `len` bytes of host at `at` (offset=); a file that grows moves past the end of the disc */
static void node_overlay(int k, const char *host, u64 at, u64 len) {
    Node *n = &nodes[k];
    n->ov = realloc(n->ov, (n->nov + 1) * sizeof *n->ov);
    n->ov[n->nov++] = (Overlay){at, len, strdup(host)};
    if (at + len > n->size) {
        n->size = at + len;
        n->off = virt;
        virt = (virt + n->size + 0x7FFF) & ~0x7FFFull;
    }
}
static void tree_patch(const char *disc, const char *host, int create, long long offset, u64 length) {
    FILE *f = fopen(host, "rb");
    if (!f) { fprintf(stderr, "riivolution: %s: not found (skipped)\n", host); return; }
    fseek(f, 0, SEEK_END);
    u64 size = (u64)ftell(f);
    fclose(f);
    if (offset >= 0 && length && length < size) size = length;   /* offset=: only `length` bytes of it */
#define PATCH(k) (offset >= 0 ? node_overlay(k, host, (u64)offset, size) : node_replace(k, host, size))
    if (disc[0] != '/') {   /* a file name: wherever it is on the disc */
        int any = 0;
        for (int k = 0; k < nnodes; k++)
            if (!nodes[k].dir && !strcasecmp(nodes[k].name, disc)) { PATCH(k); any = 1; }
        if (!any) fprintf(stderr, "riivolution: no file called %s on the disc (skipped)\n", disc);
        return;
    }
    int at = 0;
    const char *s = disc + 1;
    for (;;) {
        const char *slash = strchr(s, '/');
        size_t len = slash ? (size_t)(slash - s) : strlen(s);
        if (!len) { if (!slash) break; s = slash + 1; continue; }
        int k = kid_named(at, s, len);
        if (!slash) {   /* the file itself */
            if (k >= 0 && !nodes[k].dir) PATCH(k);
            else if (k < 0 && create) {
                char name[256];
                snprintf(name, sizeof name, "%.*s", (int)len, s);
                k = node_new(name, 0);
                node_add(at, k);
                node_replace(k, host, offset > 0 ? 0 : size);   /* a new file: from the patch (zeros before an offset) */
                if (offset > 0) node_overlay(k, host, (u64)offset, size);
            } else fprintf(stderr, "riivolution: %s isn't on the disc (skipped; the patch doesn't create it)\n", disc);
            return;
        }
        if (k < 0) {
            if (!create) { fprintf(stderr, "riivolution: %s isn't on the disc (skipped)\n", disc); return; }
            char name[256];
            snprintf(name, sizeof name, "%.*s", (int)len, s);
            k = node_new(name, 1);
            node_add(at, k);
        }
        if (!nodes[k].dir) return;
        at = k;
        s = slash + 1;
    }
#undef PATCH
}
/* the tree as an FST (preorder), and the drive's map of files */
static u8 *out;
static u32 nout, out_cap, str_len, str_cap;
static char *strs;
static u32 tree_count(int k) { u32 n = 1; for (int i = 0; i < nodes[k].nk; i++) n += tree_count(nodes[k].kids[i]); return n; }
static void put32(u8 *p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static u32 str_add(const char *s) {
    u32 at = str_len, n = (u32)strlen(s) + 1;
    if (str_len + n > str_cap) { str_cap = (str_len + n) * 2 + 4096; strs = realloc(strs, str_cap); }
    memcpy(strs + str_len, s, n);
    str_len += n;
    return at;
}
static void tree_write(int k, u32 parent) {
    u32 me = nout++;
    u8 *e = out + 12 * me;
    if (k == 0) { put32(e, 0x01000000u); put32(e + 4, 0); }
    else if (nodes[k].dir) { put32(e, 0x01000000u | str_add(nodes[k].name)); put32(e + 4, parent); }
    else {
        put32(e, str_add(nodes[k].name));
        put32(e + 4, (u32)(nodes[k].off >> 2));
        put32(e + 8, (u32)nodes[k].size);
        Node *n = &nodes[k];
        for (int i = 0; i < n->nov; i++) add_ov(n->off + n->ov[i].at, n->ov[i].len, n->ov[i].host);   /* (found first) */
        if (n->base) add(n->off, n->base < n->size ? n->base : n->size, n->host);
        if (n->size > n->base) add(n->off + n->base, n->size - n->base, NULL);   /* grown: zeros under the overlays */
        return;
    }
    for (int i = 0; i < nodes[k].nk; i++) tree_write(nodes[k].kids[i], me);
    put32(out + 12 * me + 8, nout);   /* a directory: the entry after everything in it */
}
static void fst_with_patches(const char *root) {
    u32 n = BE(fst + 8);
    node_new("", 1);
    tree_read(root, "", 0, 1, n, (const char *)fst + 12 * n);
    const char *disc, *host;
    int create, files = 0;
    long long offset;
    unsigned long long length;
    for (int i = 0; riivo_file(i, &disc, &host, &create, &offset, &length); i++, files++) tree_patch(disc, host, create, offset, length);
    out_cap = tree_count(0);
    out = calloc(out_cap, 12);
    tree_write(0, 0);
    free(fst);
    fst_size = nout * 12 + str_len;
    fst = malloc(fst_size);
    memcpy(fst, out, nout * 12);
    memcpy(fst + nout * 12, strs, str_len);
    fprintf(stderr, "riivolution: %d file patch%s, disc file table rebuilt (%u entries)\n", files, files == 1 ? "" : "es", nout);
}

int disc_init(const char *root) {
    char p[1024];
    u32 bsize;
    snprintf(p, sizeof p, "%s/sys/boot.bin", root);
    u8 *boot = slurp(p, &bsize);
    snprintf(p, sizeof p, "%s/sys/fst.bin", root);
    fst = slurp(p, &fst_size);
    if (!boot || !fst) {
        fprintf(stderr, "disc: %s is not an extracted disc (need sys/boot.bin, sys/fst.bin)\n", root);
        return 0;
    }
    u64 dol = (u64)BE(boot + 0x420) << 2, fsto = (u64)BE(boot + 0x424) << 2;
    snprintf(p, sizeof p, "%s/sys/boot.bin", root); add(0, 0x440, p);
    snprintf(p, sizeof p, "%s/sys/bi2.bin", root); add(0x440, 0x2000, p);
    snprintf(p, sizeof p, "%s/sys/apploader.img", root); add(0x2440, dol > 0x2440 ? dol - 0x2440 : 0, p);
    snprintf(p, sizeof p, "%s/sys/main.dol", root); add(dol, fsto - dol, p);
    snprintf(p, sizeof p, "%s/sys/fst.bin", root); add(fsto, fst_size, p);
    if (riivo_active()) fst_with_patches(root);   /* Riivolution: files replaced / added */
    else {
        u32 n = BE(fst + 8);
        walk(root, "", 1, n, (const char *)fst + 12 * n);
    }
    free(boot);
    fprintf(stderr, "disc: %d files\n", nregions);
    return 1;
}

/* testing: RT_DISCDUMP=<part of a file's path>|<start>|<length>|<out file> saves that part of the file as
 * the drive reads it (Riivolution patches included) */
void disc_debug_dump(void) {
    const char *e = ENV("RT_DISCDUMP");
    if (!e) return;
    char name[300], outp[600];
    unsigned long long start, len;
    if (sscanf(e, "%299[^|]|%llx|%llx|%599[^\n]", name, &start, &len, outp) != 4 || len > 0x100000) return;
    for (int i = 0; i < nregions; i++) {
        if (regions[i].ov || !regions[i].path || !strstr(regions[i].path, name)) continue;
        u64 base = regions[i].off;
        for (int k = 0; k < nregions; k++)   /* a file made longer has moved: its first piece is where it starts */
            if (k != i && regions[k].path == NULL && regions[k].off == regions[i].off + regions[i].size) base = regions[i].off;
        u32 scratch = 0x81000000u;
        u8 *keep = malloc(len);
        memcpy(keep, MEM + scratch, len);
        u32 got = disc_read(base + start, scratch, (u32)len);
        FILE *f = fopen(outp, "wb");
        if (f) { fwrite(MEM + scratch, 1, got, f); fclose(f); }
        memcpy(MEM + scratch, keep, len);
        free(keep);
        fprintf(stderr, "disc: dumped %u bytes of %s at +%llx\n", got, regions[i].path, start);
        return;
    }
}

/* place the FST at the top of MEM1 as the apploader does; returns its guest address */
u32 disc_load_fst(void) {
    u32 at = (0x81800000u - fst_size) & ~31u;
    memcpy(MEM + at, fst, fst_size);
    return at;
}
u32 disc_fst_size(void) { return fst_size; }
/* debug: which file a disc offset belongs to */
const char *disc_file_at(u64 off) {
    static char buf[600];
    for (int i = 0; i < nregions; i++)
        if (regions[i].off <= off && off < regions[i].off + regions[i].size) {
            snprintf(buf, sizeof buf, "%s +%llx", regions[i].path, (unsigned long long)(off - regions[i].off));
            return buf;
        }
    return "?";
}

/* read `len` bytes at disc byte offset `off` into guest memory; returns bytes read */
u32 disc_read(u64 off, u32 dst, u32 len) {
    u32 done = 0;
    while (done < len) {
        u64 o = off + done;
        Region *r = NULL;
        for (int i = 0; i < nregions; i++)
            if (regions[i].off <= o && o < regions[i].off + regions[i].size && (!r || regions[i].ov)) {
                r = &regions[i];
                if (r->ov) break;
            }
        if (!r) {
            fprintf(stderr, "disc: read outside any file at %llx\n", (unsigned long long)o);
            memset(MEM + dst + done, 0, len - done);
            return done;
        }
        u32 n = (u32)((r->off + r->size - o) < (len - done) ? (r->off + r->size - o) : (len - done));
        if (!r->ov)   /* up to the next overlay in this stretch */
            for (int i = 0; i < nregions; i++)
                if (regions[i].ov && regions[i].off > o && regions[i].off < o + n) n = (u32)(regions[i].off - o);
        if (!r->path) { memset(MEM + dst + done, 0, n); done += n; continue; }
        if (r->fd < 0 && (r->fd = plat_open_ro(r->path)) < 0) {
            fprintf(stderr, "disc: cannot open %s\n", r->path);
            return done;
        }
        /* read until complete: a read may come back short */
        u32 got = 0;
        while (got < n) {
            long long k = plat_pread(r->fd, MEM + dst + done + got, n - got, o - r->off + got);
            if (k > 0) got += (u32)k;
            else break;
        }
        if (got < n) memset(MEM + dst + done + got, 0, n - got);
        done += n;
    }
    return done;
}
