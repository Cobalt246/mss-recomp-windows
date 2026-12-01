/* Netplay: lockstep on inputs (design notes: docs/NETPLAY.md).
 *
 * Every machine runs the whole game in deterministic mode (virtual time, see threads.c), paced to the
 * wall clock. At each retrace the local player's remote (a WiiFrame, wpad.c) is scheduled for retrace
 * t + delay and sent to the others; retrace t starts only once every player's frame for t is there, so
 * all machines feed the game the same inputs at the same retraces and compute the same game. The delay
 * is the smallest that covers the measured network latency (usually 1-3 retraces, 17-50 ms).
 *
 * One UDP socket, host in the middle (a star): players send their frames to the host, the host sends
 * everyone everyone else's. Every packet repeats all frames the receiver hasn't acknowledged yet, so a
 * lost packet costs nothing but the next one. Before the game boots, the host checks that everybody
 * runs the same game and runtime and sends its save data (each machine plays from a temporary copy, so
 * nobody's own save changes) and its settings. Every two seconds the machines compare a hash of the
 * game's memory; a difference (a desync) stops the session with a message.
 *
 *   RT_NET_HOST=<port>       host (player 1) on this UDP port; RT_NET_PLAYERS=<2-4> (default 2)
 *   RT_NET_JOIN=<host:port>  join
 *   RT_NET_DELAY=<retraces>  fixed input delay instead of the measured one
 *   RT_NETLOG=1              log the session (latency, stalls, packets)
 *   RT_NET_LOSS=<percent>    drop that share of input packets (testing) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include "runtime.h"
#include "gpu.h"
#include "platform.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define CLOSESOCK closesocket
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <sys/stat.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define CLOSESOCK close
#endif

#define NET_VERSION 3   /* 2: WiiFrames carry the control mode, raw IR points and Nunchuk motion; 3: Gecko codes */
#define MAGIC 0x4E53534Du   /* "MSSN" */
#define MAXP 4
#define RING 512            /* retraces of frames kept per player */
#define MAXSEND 40          /* frames per player per packet at most */
#define HASH_EVERY 120      /* retraces between memory hash checks */
#define FRAME_NS 16683333ll /* one retrace at 59.94 Hz */

enum { T_HELLO = 1, T_WELCOME, T_REJECT, T_FILE, T_FILEACK, T_START, T_READY, T_INPUT, T_PING, T_PONG, T_BYE };

#pragma pack(push, 1)
typedef struct { u32 magic; u8 type, from; u16 len; } Hdr;
typedef struct { Hdr h; u32 version; u64 source, game, codes; u8 codes_ready; } Hello;   /* codes: gecko_fingerprint() */
typedef struct { Hdr h; u8 slot, players, gecko; u64 source, game; } Welcome;           /* gecko: codes on this session */
typedef struct { Hdr h; char why[300]; } Reject;
typedef struct { Hdr h; u16 file, nfiles; u32 size, offset; u16 n; char path[96]; u8 data[1024]; } FileChunk;
typedef struct { Hdr h; u16 file; u32 offset; } FileAck;
typedef struct { Hdr h; u8 players, delay, aspect43, pad_; } Start;
typedef struct { Hdr h; u64 t0; u32 seq; } Ping;
typedef struct { Hdr h; u32 have[MAXP]; u32 hash_tick; u64 hash; u32 waiting; } InputHdr;   /* then blocks; waiting: the
                                                                                          * sender is stalled at that retrace */
typedef struct { u8 slot, count; u32 first; } Block;                            /* then count WiiFrames */
#pragma pack(pop)

static int active, me, players, delay, gecko_on;
static SOCKET sock = INVALID_SOCKET;
static struct sockaddr_in addr_of[MAXP];   /* host: each client; client: [0] = the host */
static int known[MAXP];
static WiiFrame ring[MAXP][RING];
static u32 have[MAXP];             /* frames for retraces < have[s] are here */
static u32 acked[MAXP][MAXP];      /* acked[peer][s]: what that peer has of player s */
static u32 hash_tick_seen[MAXP];   /* the latest hash each machine reported */
static u64 hash_seen[MAXP];
static u64 my_hash[RING / HASH_EVERY + 2];
static u32 my_hash_tick[RING / HASH_EVERY + 2];
static u64 my_last_hash; static u32 my_last_hash_tick;

static int logon(void) { return ENV("RT_NETLOG") != NULL; }
int net_active(void) { return active; }
/* Gecko codes in this session: hosted with "Host with Gecko Codes", every player has the same codes */
int net_gecko(void) { return active && gecko_on; }
u64 gecko_fingerprint(int *ready);
int net_local_channel(void) { return active ? me : 0; }

static long long mono_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000000ll + ts.tv_nsec;
}
static void sleep_ms(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts = {ms / 1000, (ms % 1000) * 1000000l};
    nanosleep(&ts, NULL);
#endif
}

static void fatal(const char *msg) {
    fprintf(stderr, "netplay: %s\n", msg);
#ifdef _WIN32
    MessageBoxA(NULL, msg, "Mario Super Sluggers netplay", MB_OK | MB_ICONWARNING);
#endif
    exit(3);
}

/* ---------------------------------------------------------------- hashes (FNV-1a 64) */

static u64 fnv(u64 h, const void *p, size_t n) {
    const u8 *b = p;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ull;
    return h;
}
static u64 file_hash(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    u64 h = 0xCBF29CE484222325ull;
    static u8 buf[1 << 16];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) h = fnv(h, buf, n);
    fclose(f);
    return h;
}
/* an eighth of the game's memory (MEM1), a different eighth each time: a desync spreads, so it shows
 * up within a few checks, and each check stays well under a millisecond */
static u64 mem_hash(u32 t) {
    u64 h = 0x9E3779B97F4A7C15ull ^ t;
    const u64 *p = (const u64 *)MEM + (t / HASH_EVERY % 8) * (0x01800000u / 8 / 8);
    for (size_t i = 0; i < 0x01800000u / 8 / 8; i++) h = (h ^ p[i]) * 0x100000001B3ull + (h >> 29);
    return h;
}

/* ---------------------------------------------------------------- sockets */

static int net_up(void) {
#ifdef _WIN32
    static int done;
    if (!done) { WSADATA w; if (WSAStartup(MAKEWORD(2, 2), &w)) return 0; done = 1; }
#endif
    return 1;
}
static void nonblocking(SOCKET s) {
#ifdef _WIN32
    u_long one = 1;
    ioctlsocket(s, FIONBIO, &one);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL) | O_NONBLOCK);
#endif
}
static SOCKET open_udp(int port) {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return s;
    struct sockaddr_in a;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons((u16)port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (struct sockaddr *)&a, sizeof a)) { CLOSESOCK(s); return INVALID_SOCKET; }
    int buf = 1 << 20;
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, (const char *)&buf, sizeof buf);
    nonblocking(s);
    return s;
}
static void send_to(const struct sockaddr_in *a, void *pkt, int len, int type) {
    Hdr *h = pkt;
    h->magic = MAGIC; h->type = (u8)type; h->from = (u8)me; h->len = (u16)len;
    static int loss = -1;   /* RT_NET_LOSS=<percent>: drop that share of packets (testing) */
    if (loss < 0) loss = ENV("RT_NET_LOSS") ? atoi(ENV("RT_NET_LOSS")) : 0;
    if (loss && type == T_INPUT && rand() % 100 < loss) return;
    sendto(sock, (const char *)pkt, len, 0, (const struct sockaddr *)a, sizeof *a);
}
/* the next packet, if any: its length (0: none), sender address in *from */
static int recv_raw(void *buf, int cap, struct sockaddr_in *from, int wait_ms);
/* testing: a bad connection, on the receiving side. RT_NET_LAG=<ms> one way, RT_NET_JITTER=<ms> random
 * extra (packets can arrive out of order), RT_NET_LOSS=<percent> dropped */
typedef struct { long long at; int n; struct sockaddr_in from; u8 data[1500]; } Lagged;
static Lagged lagq[256];
static int lagn;
static int recv_pkt(void *buf, int cap, struct sockaddr_in *from, int wait_ms) {
    static int lag = -1, jitter, loss;
    static u32 seed = 12345;
    if (lag < 0) {
        lag = ENV("RT_NET_LAG") ? atoi(ENV("RT_NET_LAG")) : 0;
        jitter = ENV("RT_NET_JITTER") ? atoi(ENV("RT_NET_JITTER")) : 0;
        loss = ENV("RT_NET_LOSS") ? atoi(ENV("RT_NET_LOSS")) : 0;
    }
    if (!lag && !jitter && !loss) return recv_raw(buf, cap, from, wait_ms);
    long long end = mono_ns() + (long long)wait_ms * 1000000;
    for (;;) {
        Lagged in;
        while (lagn < 256 && (in.n = recv_raw(in.data, sizeof in.data, &in.from, 0)) > 0) {
            seed = seed * 1103515245u + 12345u;
            if ((int)((seed >> 16) % 100) < loss) continue;
            seed = seed * 1103515245u + 12345u;
            in.at = mono_ns() + (long long)(lag + (jitter ? (int)((seed >> 16) % (u32)(jitter + 1)) : 0)) * 1000000;
            lagq[lagn++] = in;
        }
        long long now = mono_ns(), next = end;
        int best = -1;
        for (int i = 0; i < lagn; i++) {
            if (lagq[i].at <= now && (best < 0 || lagq[i].at < lagq[best].at)) best = i;
            if (lagq[i].at < next) next = lagq[i].at;
        }
        if (best >= 0) {
            int n = lagq[best].n < cap ? lagq[best].n : cap;
            memcpy(buf, lagq[best].data, n);
            *from = lagq[best].from;
            lagq[best] = lagq[--lagn];
            return n;
        }
        if (now >= end) return 0;
        int ms = (int)((next - now) / 1000000) + 1;
        recv_raw(NULL, 0, NULL, -ms);   /* wait for a packet or the next due one */
    }
}
static int recv_raw(void *buf, int cap, struct sockaddr_in *from, int wait_ms) {
    if (wait_ms < 0) {   /* only wait until the socket has something */
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(sock, &rs);
        struct timeval tv = {-wait_ms / 1000, (-wait_ms % 1000) * 1000};
        select((int)sock + 1, &rs, NULL, NULL, &tv);
        return 0;
    }
    if (wait_ms == 0) {   /* nothing waiting: don't block */
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(sock, &rs);
        struct timeval tv = {0, 0};
        if (select((int)sock + 1, &rs, NULL, NULL, &tv) <= 0) return 0;
    }
    if (wait_ms > 0) {
        fd_set rs;
        FD_ZERO(&rs);
        FD_SET(sock, &rs);
        struct timeval tv = {wait_ms / 1000, (wait_ms % 1000) * 1000};
        if (select((int)sock + 1, &rs, NULL, NULL, &tv) <= 0) return 0;
    }
    socklen_t fl = sizeof *from;
    int n = (int)recvfrom(sock, (char *)buf, cap, 0, (struct sockaddr *)from, &fl);
    if (n < (int)sizeof(Hdr) || ((Hdr *)buf)->magic != MAGIC) return 0;
    return n;
}
static int same_addr(const struct sockaddr_in *a, const struct sockaddr_in *b) {
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}
static int resolve(const char *hostport, struct sockaddr_in *out) {
    char host[256];
    snprintf(host, sizeof host, "%s", hostport);
    char *colon = strrchr(host, ':');
    if (!colon) return 0;
    *colon = 0;
    struct addrinfo hints, *res = NULL;
    memset(&hints, 0, sizeof hints);
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, colon + 1, &hints, &res) || !res) return 0;
    memcpy(out, res->ai_addr, sizeof *out);
    freeaddrinfo(res);
    return 1;
}

/* ---------------------------------------------------------------- save data */

typedef struct { char path[96]; u8 *data; u32 size; } NFile;
static NFile files[64];
static int nfiles;

static void list_files(const char *root, const char *rel) {
    char dir[700];
    snprintf(dir, sizeof dir, "%s%s%s", root, *rel ? "/" : "", rel);
#ifdef _WIN32
    char pat[720];
    snprintf(pat, sizeof pat, "%s/*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const char *n = fd.cFileName;
        if (!strcmp(n, ".") || !strcmp(n, "..")) continue;
        char r[200];
        snprintf(r, sizeof r, "%s%s%s", rel, *rel ? "/" : "", n);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) list_files(root, r);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        const char *n = de->d_name;
        if (!strcmp(n, ".") || !strcmp(n, "..")) continue;
        char r[200], full[900];
        snprintf(r, sizeof r, "%s%s%s", rel, *rel ? "/" : "", n);
        snprintf(full, sizeof full, "%s/%s", root, r);
        struct stat st;
        if (!stat(full, &st) && S_ISDIR(st.st_mode)) list_files(root, r);
#endif
        else if (nfiles < 64 && strlen(r) < sizeof files[0].path) {
            char full2[900];
            snprintf(full2, sizeof full2, "%s/%s", root, r);
            FILE *f = fopen(full2, "rb");
            if (!f) continue;
            fseek(f, 0, SEEK_END);
            long sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            NFile *nf = &files[nfiles];
            nf->data = malloc(sz > 0 ? (size_t)sz : 1);
            nf->size = (u32)(sz > 0 ? sz : 0);
            if (nf->data && fread(nf->data, 1, nf->size, f) == nf->size) { snprintf(nf->path, sizeof nf->path, "%s", r); nfiles++; }
            fclose(f);
        }
#ifdef _WIN32
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    }
    closedir(d);
#endif
}

static void make_dirs_for(const char *path) {
    char p[900];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s; s++)
        if (*s == '/' || *s == '\\') { char c = *s; *s = 0; mkdir(p, 0755); *s = c; }
}
static void write_files(const char *root) {
    for (int i = 0; i < nfiles; i++) {
        char full[900];
        snprintf(full, sizeof full, "%s/%s", root, files[i].path);
        make_dirs_for(full);
        FILE *f = fopen(full, "wb");
        if (f) { fwrite(files[i].data, 1, files[i].size, f); fclose(f); }
    }
}
/* empties a folder (what an earlier session left in our temporary save folder) */
static void empty_dir(const char *dir) {
#ifdef _WIN32
    char pat[720];
    snprintf(pat, sizeof pat, "%s/*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        char p[900];
        snprintf(p, sizeof p, "%s/%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { empty_dir(p); RemoveDirectoryA(p); }
        else { SetFileAttributesA(p, FILE_ATTRIBUTE_NORMAL); DeleteFileA(p); }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir);
    if (!d) return;
    struct dirent *de;
    while ((de = readdir(d))) {
        if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
        char p[900];
        snprintf(p, sizeof p, "%s/%s", dir, de->d_name);
        struct stat st;
        if (!lstat(p, &st) && S_ISDIR(st.st_mode)) { empty_dir(p); rmdir(p); }
        else unlink(p);
    }
    closedir(d);
#endif
}
/* a fresh temporary save folder for this session, holding exactly the host's save: anything an earlier
 * session left there would make this machine's game differ from the others' */
static void use_session_nand(void) {
    static char dir[700];
    const char *tmp = getenv("TEMP");
    if (!tmp) tmp = getenv("TMPDIR");
    if (!tmp) tmp = "/tmp";
    snprintf(dir, sizeof dir, "%s/mss-netplay-%d", tmp, me);
    mkdir(dir, 0755);
    empty_dir(dir);
    write_files(dir);
    char env[760];
    snprintf(env, sizeof env, "RT_NAND=%s", dir);
    putenv(strdup(env));
}

/* ---------------------------------------------------------------- session setup */

static u64 source_hash(void) {
#ifdef RT_SOURCE_HASH
    return (u64)RT_SOURCE_HASH ^ NET_VERSION;
#else
    return NET_VERSION;
#endif
}

static int measure_delay(double rtt_ms) {
    if (ENV("RT_NET_DELAY")) return atoi(ENV("RT_NET_DELAY")) < 1 ? 1 : atoi(ENV("RT_NET_DELAY"));
    /* a frame for retrace t is sent at the sender's retrace t - delay: it must cross the network (half
     * the round trip) plus some margin for jitter in less than delay retraces. With 3-4 players the
     * others' frames come through the host: one player to the host and on to another, up to a whole
     * (worst) round trip */
    double need = (players > 2 ? rtt_ms : rtt_ms / 2) + 4.0;
    int d = (int)(need / 16.683) + 1;
    return d < 1 ? 1 : d > 12 ? 12 : d;
}

static const char *dol;   /* main.dol: everybody must have the same game */

static int chunks_of(const NFile *f) { return f->size ? (int)((f->size + 1023) / 1024) : 1; }

static void host_session(int port) {
    sock = open_udp(port);
    if (sock == INVALID_SOCKET) fatal("couldn't open the netplay port (is another program using it?)");
    players = ENV("RT_NET_PLAYERS") ? atoi(ENV("RT_NET_PLAYERS")) : 2;
    if (players < 2) players = 2;
    if (players > MAXP) players = MAXP;
    me = 0;
    known[0] = 1;
    int codes_ready = 1;
    u64 codes = 0;
    gecko_on = ENV("RT_NET_GECKO") && !strcmp(ENV("RT_NET_GECKO"), "1");   /* the launcher's "Host with Gecko Codes" */
    if (gecko_on) {
        codes = gecko_fingerprint(&codes_ready);
        if (!codes_ready) fatal("some of your Gecko codes change the game's instructions and aren't built in yet: press "
                                "\"Rebuild with codes\" on the launcher's Cheats tab, then host again.");
    }
    fprintf(stderr, "netplay: hosting on UDP port %d, waiting for %d player%s%s\n", port, players - 1, players > 2 ? "s" : "",
            gecko_on ? (codes ? ", with Gecko codes" : ", with Gecko codes (none ticked)") : "");
    const char *nand = getenv("RT_NAND");
    char nd[700];
    if (nand) snprintf(nd, sizeof nd, "%s", nand); else snprintf(nd, sizeof nd, "%s/nand", plat_data_dir());
    list_files(nd, "");
    if (ENV("RT_UNLOCK_ALL") && !strcmp(ENV("RT_UNLOCK_ALL"), "1"))   /* "Unlock everything": everybody gets the unlocked save */
        for (int i = 0; i < nfiles; i++)
            if (!strcmp(files[i].path, "title/00010000/524d4245/data/gamedata") || !strcmp(files[i].path, "/title/00010000/524d4245/data/gamedata"))
                if (unlock_save_bytes(files[i].data, files[i].size)) fprintf(stderr, "netplay: everything unlocked for this session\n");
    if (ENV("RT_UNLOCK_ALL") && !strcmp(ENV("RT_UNLOCK_ALL"), "1"))   /* ... with the built-in picture */
        for (int i = 0; i < nfiles; i++)
            if (unlock_is_picture(files[i].path)) unlock_picture_bytes(unlock_is_picture(files[i].path), files[i].data, files[i].size);
    u64 game = file_hash(dol);
    static u8 buf[2048], got[MAXP][64][256];
    int joined = 1, pongs[MAXP] = {0}, ready[MAXP] = {0};
    double rtt[MAXP] = {0};
    long long last_send = 0;
    struct sockaddr_in from;
    for (;;) {
        int n = recv_pkt(buf, sizeof buf, &from, 5);
        if (n) {
            Hdr *h = (Hdr *)buf;
            int slot = -1;
            for (int s = 1; s < MAXP; s++) if (known[s] && same_addr(&addr_of[s], &from)) slot = s;
            if (h->type == T_HELLO && n >= (int)sizeof(Hello)) {
                Hello *he = (Hello *)buf;
                if (slot < 0) {
                    Reject r;
                    memset(&r, 0, sizeof r);
                    if (he->version != NET_VERSION || he->source != source_hash())
                        snprintf(r.why, sizeof r.why, "The host has a different version of the game's runtime. Both players need the same version.");
                    else if (he->game != game)
                        snprintf(r.why, sizeof r.why, "The host's game files are different (both need the USA disc, RMBE01).");
                    else if (gecko_on && he->codes != codes)
                        snprintf(r.why, sizeof r.why, "The host is playing with Gecko codes, and yours don't match: you have "
                                 "mismatching Gecko codes. Tick exactly the same codes as the host on the launcher's Cheats tab "
                                 "(the same lines, with nothing extra), then join again.");
                    else if (gecko_on && !he->codes_ready)
                        snprintf(r.why, sizeof r.why, "The host is playing with Gecko codes, and some of yours aren't built into "
                                 "your copy yet: press \"Rebuild with codes\" on the launcher's Cheats tab, then join again.");
                    else if (joined >= players)
                        snprintf(r.why, sizeof r.why, "The session is full.");
                    if (r.why[0]) {
                        static struct sockaddr_in told;   /* once per address, not at every retry */
                        if (!same_addr(&told, &from)) {
                            told = from;
                            fprintf(stderr, "netplay: refused %s:%d: %s\n", inet_ntoa(from.sin_addr), ntohs(from.sin_port), r.why);
                        }
                        send_to(&from, &r, sizeof r, T_REJECT);
                        continue;
                    }
                    slot = joined++;
                    known[slot] = 1;
                    addr_of[slot] = from;
                    fprintf(stderr, "netplay: player %d joined from %s:%d\n", slot + 1, inet_ntoa(from.sin_addr), ntohs(from.sin_port));
                }
                Welcome w;
                memset(&w, 0, sizeof w);
                w.slot = (u8)slot; w.players = (u8)players; w.source = source_hash(); w.game = game; w.gecko = (u8)gecko_on;
                send_to(&from, &w, sizeof w, T_WELCOME);
            } else if (slot > 0 && h->type == T_FILEACK) {
                FileAck *a = (FileAck *)buf;
                if (a->file < 64 && a->offset / 1024 < 256) got[slot][a->file][a->offset / 1024] = 1;
            } else if (slot > 0 && h->type == T_PONG) {
                double ms = (mono_ns() - (long long)((Ping *)buf)->t0) / 1e6;
                if (ms > rtt[slot]) rtt[slot] = ms;   /* the worst sample */
                pongs[slot]++;
            } else if (slot > 0 && h->type == T_READY) {
                ready[slot] = 1;
            }
        }
        long long t = mono_ns();
        if (t - last_send < 25000000ll) continue;
        last_send = t;
        int everyone = joined == players;
        for (int s = 1; s < joined; s++) {
            /* 1. the save files (whatever isn't acknowledged yet, a window at a time) */
            int pending = 0, sent = 0;
            for (int f = 0; f < nfiles; f++)
                for (int k = 0; k < chunks_of(&files[f]); k++) {
                    if (got[s][f][k]) continue;
                    pending = 1;
                    if (sent++ >= 48) continue;
                    FileChunk c;
                    memset(&c, 0, sizeof c);
                    u32 off = (u32)k * 1024;
                    c.file = (u16)f; c.nfiles = (u16)nfiles; c.size = files[f].size; c.offset = off;
                    c.n = (u16)(files[f].size - off < 1024 ? files[f].size - off : 1024);
                    snprintf(c.path, sizeof c.path, "%s", files[f].path);
                    if (c.n) memcpy(c.data, files[f].data + off, c.n);
                    send_to(&addr_of[s], &c, (int)(sizeof c - sizeof c.data + c.n), T_FILE);
                }
            if (pending) { everyone = 0; continue; }
            /* 2. latency: a few round trips */
            if (pongs[s] < 16) {
                Ping p;
                memset(&p, 0, sizeof p);
                p.t0 = (u64)t;
                send_to(&addr_of[s], &p, sizeof p, T_PING);
                everyone = 0;
            }
        }
        if (!everyone) continue;
        /* 3. start: everybody has the save and is measured */
        if (!delay) {
            double worst = 0;
            for (int s = 1; s < joined; s++) if (rtt[s] > worst) worst = rtt[s];
            delay = measure_delay(worst);
            fprintf(stderr, "netplay: round trip %.1f ms\n", worst);
        }
        int all_ready = 1;
        for (int s = 1; s < joined; s++) {
            if (ready[s]) continue;
            all_ready = 0;
            Start st;
            memset(&st, 0, sizeof st);
            st.players = (u8)players; st.delay = (u8)delay; st.aspect43 = ENV("RT_43") != NULL;
            send_to(&addr_of[s], &st, sizeof st, T_START);
        }
        if (all_ready) break;
    }
    fprintf(stderr, "netplay: starting, %d players, input delay %d retraces (%.0f ms)\n", players, delay, delay * 16.683);
}

static void join_session(const char *hostport) {
    if (!resolve(hostport, &addr_of[0])) fatal("couldn't find the host (use address:port, e.g. 192.168.1.20:7700)");
    known[0] = 1;
    sock = open_udp(0);
    if (sock == INVALID_SOCKET) fatal("couldn't open a network socket");
    u64 game = file_hash(dol);
    fprintf(stderr, "netplay: joining %s\n", hostport);
    static u8 buf[2048];
    struct sockaddr_in from;
    int welcomed = 0;
    long long last = 0, began = mono_ns();
    static u8 have_chunk[64][256];
    int total_files = -1;
    int codes_ready;
    u64 codes = gecko_fingerprint(&codes_ready);   /* the codes ticked here, for a host with codes to compare */
    for (;;) {
        long long t = mono_ns();
        if (!welcomed && t - last > 250000000ll) {
            Hello he;
            memset(&he, 0, sizeof he);
            he.version = NET_VERSION; he.source = source_hash(); he.game = game;
            he.codes = codes; he.codes_ready = (u8)codes_ready;
            me = 0xFF;
            send_to(&addr_of[0], &he, sizeof he, T_HELLO);
            last = t;
        }
        /* the host's game can take a while to start on some PCs: up to a minute */
        if (!welcomed && t - began > 60000000000ll) fatal("the host didn't answer in 60 seconds. Check that the host pressed Host first, that you typed the host's public "
                                                                 "address (or its local address on the same network) and port, and that the host's router forwards "
                                                                 "that UDP port to the host's PC. Some internet providers share one public address between "
                                                                 "customers, which makes port forwarding impossible: then use a virtual LAN such as Tailscale or ZeroTier.");
        int n = recv_pkt(buf, sizeof buf, &from, 10);
        if (!n || !same_addr(&from, &addr_of[0])) continue;
        Hdr *h = (Hdr *)buf;
        if (h->type == T_REJECT) fatal(((Reject *)buf)->why);
        if (h->type == T_WELCOME && !welcomed) {
            Welcome *w = (Welcome *)buf;
            me = w->slot; players = w->players; gecko_on = w->gecko;
            welcomed = 1;
            fprintf(stderr, "netplay: joined as player %d of %d%s\n", me + 1, players, gecko_on ? ", with Gecko codes" : "");
        } else if (h->type == T_FILE && welcomed) {
            FileChunk *c = (FileChunk *)buf;
            if (c->file < 64 && c->nfiles <= 64 && c->offset / 1024 < 256 && c->size <= 256 * 1024) {
                total_files = c->nfiles;
                if (c->file >= nfiles) nfiles = c->file + 1;
                NFile *f = &files[c->file];
                if (!f->data) { f->data = calloc(1, c->size ? c->size : 1); f->size = c->size; snprintf(f->path, sizeof f->path, "%s", c->path); }
                if (c->offset + c->n <= f->size) memcpy(f->data + c->offset, c->data, c->n);
                have_chunk[c->file][c->offset / 1024] = 1;
                FileAck a;
                memset(&a, 0, sizeof a);
                a.file = c->file; a.offset = c->offset;
                send_to(&addr_of[0], &a, sizeof a, T_FILEACK);
            }
        } else if (h->type == T_PING) {
            send_to(&addr_of[0], buf, sizeof(Ping), T_PONG);
        } else if (h->type == T_START && welcomed) {
            Start *st = (Start *)buf;
            players = st->players; delay = st->delay;
            if (st->aspect43) putenv("RT_43=1");
            int complete = total_files >= 0 && nfiles == total_files;
            for (int f = 0; f < nfiles && complete; f++)
                for (u32 off = 0; off < files[f].size; off += 1024) if (!have_chunk[f][off / 1024]) complete = 0;
            if (total_files < 0) complete = 1;   /* the host has no save */
            if (!complete) continue;
            Hdr r;
            for (int k = 0; k < 3; k++) send_to(&addr_of[0], &r, sizeof r, T_READY);
            break;
        }
    }
    fprintf(stderr, "netplay: starting, %d players, input delay %d retraces (%.0f ms)\n", players, delay, delay * 16.683);
}

/* neutral input for the first `delay` retraces (no frames can have arrived for them yet) */
static void neutral(WiiFrame *f) {
    memset(f, 0, sizeof *f);
    f->flags = WF_PRESENT | WF_NUNCHUK | WF_IR;
    f->acc[2] = 100;
    f->mode = 2;   /* MODE_WIIMOTE, the same on every machine */
}

static void *net_thread(void *arg);

/* leaving: tell the others right away (instead of them timing out) */
static void say_bye(void) {
    if (!active) return;
    Hdr h;
    for (int k = 0; k < 3; k++)
        for (int d = 0; d < MAXP; d++)
            if (d != me && known[d] && (me == 0 || d == 0)) send_to(&addr_of[d], &h, sizeof h, T_BYE);
}

int net_init(const char *dol_path) {
    dol = dol_path;
    const char *host = ENV("RT_NET_HOST"), *join = ENV("RT_NET_JOIN");
    if (!host && !join) return 0;
    if (!net_up()) fatal("networking is unavailable");
    if (host) host_session(atoi(host)); else join_session(join);
    use_session_nand();
    putenv("RT_DETERMINISTIC=1");   /* the game must compute the same on every machine */
    putenv("RT_REALTIME=1");        /* ... at the console's speed */
    for (int s = 0; s < players; s++) {
        for (u32 t = 0; t <= (u32)delay; t++) neutral(&ring[s][t % RING]);
        have[s] = (u32)delay + 1;
    }
    active = 1;
    atexit(say_bye);
    pthread_t th;
    pthread_create(&th, NULL, net_thread, NULL);
    if (ENV("RT_NET_TEST_SLOWBOOT")) {   /* testing: this PC's game starts that many seconds late */
        fprintf(stderr, "netplay: (test) starting %s s late\n", ENV("RT_NET_TEST_SLOWBOOT"));
        sleep_ms(atoi(ENV("RT_NET_TEST_SLOWBOOT")) * 1000);
    }
    return 1;
}

/* ---------------------------------------------------------------- the exchange */

static u32 waiting_at;          /* the retrace we're stalled at (0: not stalled) */
static long long last_sent_ns;
static void send_inputs(void) {
    static u8 pkt[1400];
    last_sent_ns = mono_ns();
    for (int d = 0; d < MAXP; d++) {
        if (d == me || !known[d]) continue;
        if (me != 0 && d != 0) continue;   /* players only talk to the host */
        InputHdr *ih = (InputHdr *)pkt;
        memset(ih, 0, sizeof *ih);
        for (int s = 0; s < MAXP; s++) ih->have[s] = have[s];
        ih->hash_tick = my_last_hash_tick; ih->hash = my_last_hash;
        ih->waiting = waiting_at;
        int len = sizeof *ih;
        for (int s = 0; s < players; s++) {
            if (s == d) continue;                 /* they have their own */
            if (me != 0 && s != me) continue;     /* a player sends only their own frames */
            u32 from = acked[d][s] > have[s] - (have[s] > MAXSEND ? MAXSEND : have[s]) ? acked[d][s] : have[s] - (have[s] > MAXSEND ? MAXSEND : have[s]);
            if (from >= have[s]) continue;
            u32 count = have[s] - from;
            if (len + sizeof(Block) + count * sizeof(WiiFrame) > sizeof pkt) count = (u32)((sizeof pkt - len - sizeof(Block)) / sizeof(WiiFrame));
            Block b = {(u8)s, (u8)count, from};
            memcpy(pkt + len, &b, sizeof b);
            len += sizeof b;
            for (u32 k = 0; k < count; k++) { memcpy(pkt + len, &ring[s][(from + k) % RING], sizeof(WiiFrame)); len += sizeof(WiiFrame); }
        }
        send_to(&addr_of[d], pkt, len, T_INPUT);
    }
}

static void check_hash(int peer) {
    u32 t = hash_tick_seen[peer];
    for (size_t i = 0; i < sizeof my_hash / sizeof *my_hash; i++)
        if (my_hash_tick[i] == t && t && my_hash[i] != hash_seen[peer]) {
            char msg[200];
            snprintf(msg, sizeof msg, "The game went out of sync between the players (retrace %u). The session has to stop.", t);
            fatal(msg);
        }
}

/* frames, acknowledgements and hashes are shared by the game thread and the network thread */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t arrived = PTHREAD_COND_INITIALIZER;

static void handle(u8 *buf, int n, const struct sockaddr_in *from) {
    Hdr *h = (Hdr *)buf;
    int peer = h->from;
    if (peer >= MAXP || !known[peer] || !same_addr(from, &addr_of[peer])) return;
    if (h->type == T_PING) { send_to(from, buf, sizeof(Ping), T_PONG); return; }
    if (h->type == T_BYE) fatal("another player left the session.");
    if (h->type == T_START) { Hdr r; send_to(from, &r, sizeof r, T_READY); return; }
    if (h->type != T_INPUT || n < (int)sizeof(InputHdr)) return;
    InputHdr *ih = (InputHdr *)buf;
    for (int s = 0; s < MAXP; s++) if (ih->have[s] > acked[peer][s]) acked[peer][s] = ih->have[s];
    if (ih->hash_tick > hash_tick_seen[peer]) { hash_tick_seen[peer] = ih->hash_tick; hash_seen[peer] = ih->hash; check_hash(peer); }
    int off = sizeof *ih, fresh = 0;
    while (off + (int)sizeof(Block) <= n) {
        Block b;
        memcpy(&b, buf + off, sizeof b);
        off += sizeof b;
        if (b.slot >= MAXP || off + (int)(b.count * sizeof(WiiFrame)) > n) break;
        for (u32 k = 0; k < b.count; k++, off += sizeof(WiiFrame))
            if (b.first + k == have[b.slot] && b.slot != me) {
                memcpy(&ring[b.slot][have[b.slot] % RING], buf + off, sizeof(WiiFrame));
                have[b.slot]++;
                fresh = 1;
            }
    }
    if (fresh) pthread_cond_broadcast(&arrived);
    /* the host passes new frames on right away (3-4 players); and whoever is stalled for frames we have
     * (a packet got lost) gets them again now rather than at our next retrace */
    int resend = me == 0 && fresh && players > 2;
    if (ih->waiting && mono_ns() - last_sent_ns > 1500000ll)
        for (int s = 0; s < players; s++)
            if (s != peer && (me == 0 || s == me) && ih->have[s] <= ih->waiting && have[s] > ih->have[s]) resend = 1;
    if (resend) send_inputs();
}

static void *net_thread(void *arg) {
    (void)arg;
    static u8 buf[2048];
    struct sockaddr_in from;
    for (;;) {
        int n = recv_pkt(buf, sizeof buf, &from, 20);
        if (n <= 0) continue;
        pthread_mutex_lock(&mu);
        handle(buf, n, &from);
        pthread_mutex_unlock(&mu);
    }
    return NULL;
}

void net_tick(u64 tick, const WiiFrame *local, WiiFrame out[4]) {
    if (!active) {
        memset(out, 0, 4 * sizeof *out);
        out[0] = *local;
        return;
    }
    u32 t = (u32)tick;
    pthread_mutex_lock(&mu);
    if (t + delay >= have[me]) {   /* (not over the neutral start frames the others have too) */
        ring[me][(t + delay) % RING] = *local;
        have[me] = t + delay + 1;
    }
    if (t % HASH_EVERY == 0) {   /* the game's state at this retrace, for the desync check */
        my_last_hash = mem_hash(t); my_last_hash_tick = t;
        my_hash[(t / HASH_EVERY) % (sizeof my_hash / sizeof *my_hash)] = my_last_hash;
        my_hash_tick[(t / HASH_EVERY) % (sizeof my_hash / sizeof *my_hash)] = t;
        for (int p = 0; p < MAXP; p++) if (known[p] && p != me) check_hash(p);
    }
    send_inputs();
    long long began = mono_ns(), last_send = began;
    int stalled = 0;
    /* until everybody's game is running (their first own frame is here), wait up to a minute: the game
     * takes a while to start on some PCs; after that, 20 seconds without frames is a lost connection */
    static int all_running;
    if (!all_running) {
        all_running = 1;
        for (int s = 0; s < players; s++) if (have[s] <= (u32)delay + 1) all_running = 0;
    }
    for (;;) {
        int missing = 0;
        for (int s = 0; s < players; s++) if (have[s] <= t) missing = 1;
        if (!missing) break;
        struct timespec until;
        clock_gettime(CLOCK_REALTIME, &until);
        until.tv_nsec += 1000000;   /* 1 ms */
        if (until.tv_nsec >= 1000000000) { until.tv_sec++; until.tv_nsec -= 1000000000; }
        pthread_cond_timedwait(&arrived, &mu, &until);
        long long now = mono_ns();
        if (now - last_send > 3000000ll) { waiting_at = t; send_inputs(); last_send = now; }
        if (!stalled && now - began > 500000000ll) { stalled = 1; fprintf(stderr, "netplay: waiting for the other players...\n"); }
        if (all_running && now - began > 20000000000ll) fatal("lost the connection to the other players.");
        if (!all_running && now - began > 60000000000ll) fatal("the other players' games didn't start within 60 seconds.");
    }
    waiting_at = 0;
    long long waited = mono_ns() - began;
    if (waited > 1000000ll) {   /* we're ahead of the others: settle into their phase */
        void rt_pace_shift(long long ns);
        rt_pace_shift(waited);
    }
    if (stalled || (logon() && waited > 3000000ll))
        fprintf(stderr, "netplay: retrace %u waited %.1f ms\n", t, waited / 1e6);
    memset(out, 0, 4 * sizeof *out);
    for (int s = 0; s < players; s++) out[s] = ring[s][t % RING];
    pthread_mutex_unlock(&mu);
}
