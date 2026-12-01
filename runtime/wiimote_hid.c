/* Real Wii Remotes on Windows (control mode 3), paired in Windows' Bluetooth settings (press the red
 * sync button, or 1+2, and pick "Nintendo RVL-CNT-01"). They show up as HID devices; this talks to them
 * directly, as Dolphin does: the reporting mode with buttons, accelerometer, IR camera points and the
 * extension (0x37), the IR camera's setup, the Nunchuk's (unencrypted) setup, the rumble bit and the
 * player LEDs. A thread per remote reads its reports; wiimote_hid_frame() gives the latest state to
 * wpad.c in the game's units. Remotes are numbered in the order Windows lists them.
 *
 * Reports (Wii Remote side): 0x11 LEDs, 0x12 reporting mode, 0x13 / 0x1A IR camera on, 0x15 status
 * request, 0x16 write memory / registers, 0x17 read; in: 0x20 status, 0x21 read data, 0x22 ack,
 * 0x37 data. The first byte after the report id carries the rumble bit in every output report. */
#include <stdio.h>
#include <string.h>
#include "runtime.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>

/* hid.dll, loaded at run time (no import library needed) */
typedef struct { ULONG Size; USHORT VendorID, ProductID, VersionNumber; } HIDD_ATTRIBUTES_;
typedef struct { USHORT Usage, UsagePage, InputReportByteLength, OutputReportByteLength, FeatureReportByteLength, Reserved[17],
                 NumberLinkCollectionNodes, NumberInputButtonCaps, NumberInputValueCaps, NumberInputDataIndices,
                 NumberOutputButtonCaps, NumberOutputValueCaps, NumberOutputDataIndices, NumberFeatureButtonCaps,
                 NumberFeatureValueCaps, NumberFeatureDataIndices; } HIDP_CAPS_;
static void (WINAPI *HidD_GetHidGuid_)(GUID *);
static BOOLEAN (WINAPI *HidD_GetAttributes_)(HANDLE, HIDD_ATTRIBUTES_ *);
static BOOLEAN (WINAPI *HidD_SetOutputReport_)(HANDLE, void *, ULONG);
static BOOLEAN (WINAPI *HidD_GetPreparsedData_)(HANDLE, void **);
static BOOLEAN (WINAPI *HidD_FreePreparsedData_)(void *);
static LONG (WINAPI *HidP_GetCaps_)(void *, HIDP_CAPS_ *);

#define NWM 4
typedef struct {
    HANDLE h;
    int out_len, in_len, use_setreport;
    volatile int alive;
    CRITICAL_SECTION lock;
    /* state (under lock) */
    u16 buttons;
    u16 acc[3];               /* raw 10-bit */
    u16 q[8][3];              /* every accelerometer sample since the last retrace (the game takes them all) */
    int nq;
    u16 dot[4][2];
    int ext;                  /* 1: Nunchuk */
    u8 ncraw[6];
    u8 cal_zero[3], cal_one[3];   /* accelerometer calibration (EEPROM 0x16), 8-bit values << 2 */
    int have_cal;
    /* what we last sent */
    int rumble, leds;
    int ext_setup;            /* 0 none, 1 init sent */
    int heard;                /* it has sent a report (a DolphinBar slot with a remote in it) */
} Remote;
static Remote rm[NWM];
static int nrm, started;

static int send(Remote *r, const u8 *data, int n) {
    u8 buf[64] = {0};
    if (n > 22) n = 22;
    memcpy(buf, data, n);
    if (n > 1) buf[1] = (u8)((buf[1] & ~1) | (r->rumble & 1));
    int len = r->out_len > n ? r->out_len : n;
    if (!r->use_setreport) {
        OVERLAPPED ov = {0};
        ov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
        DWORD done = 0;
        BOOL ok = WriteFile(r->h, buf, (DWORD)len, &done, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) ok = WaitForSingleObject(ov.hEvent, 200) == WAIT_OBJECT_0 && GetOverlappedResult(r->h, &ov, &done, FALSE);
        if (!ok) CancelIo(r->h);
        CloseHandle(ov.hEvent);
        if (ok) return 1;
        /* some Bluetooth stacks only take reports this way; switch only once it works (a write to an empty
         * DolphinBar slot also fails, and the DolphinBar itself wants WriteFile) */
        if (HidD_SetOutputReport_ && HidD_SetOutputReport_(r->h, buf, (ULONG)len)) { r->use_setreport = 1; return 1; }
        return 0;
    }
    return HidD_SetOutputReport_ && HidD_SetOutputReport_(r->h, buf, (ULONG)len);
}

static void parse(Remote *r, const u8 *d, int n);
/* one input report within `ms` (0: none) */
static int read_report(Remote *r, u8 *buf, DWORD ms) {
    OVERLAPPED ov = {0};
    ov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    DWORD got = 0;
    BOOL ok = ReadFile(r->h, buf, (DWORD)(r->in_len > 0 && r->in_len <= 64 ? r->in_len : 22), &got, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, ms) == WAIT_OBJECT_0) ok = GetOverlappedResult(r->h, &ov, &got, FALSE);
        else CancelIo(r->h);
    }
    CloseHandle(ov.hEvent);
    return ok ? (int)got : 0;
}
/* send an output report that asks for an acknowledgement (0x22) and wait for it, sending again up to three
 * times: the remote drops reports that come too fast (a Wii, and Dolphin, wait the same way). Reports that
 * arrive meanwhile still count (a status report is left out: the setup asks for one at its end). */
static int send_acked(Remote *r, u8 *b, int n, const char *what) {
    b[1] |= 0x02;
    for (int tries = 0; tries < 3; tries++) {
        if (!send(r, b, n)) { Sleep(20); continue; }
        DWORD until = GetTickCount() + 300;
        u8 in[64];
        while ((LONG)(until - GetTickCount()) > 0) {
            int got = read_report(r, in, until - GetTickCount());
            if (got <= 0) continue;
            if (in[0] == 0x22 && got >= 5 && in[3] == b[0]) {
                r->heard = 1;
                if (in[4]) fprintf(stderr, "wiimote: Wii Remote %d refused %s (error %d)\n", (int)(r - rm) + 1, what, in[4]);
                return !in[4];
            }
            if (in[0] != 0x20) parse(r, in, got);
        }
    }
    if (r->heard) fprintf(stderr, "wiimote: Wii Remote %d didn't answer %s\n", (int)(r - rm) + 1, what);   /* (not an empty slot) */
    return 0;
}
static int write_reg(Remote *r, u32 addr, const u8 *data, int n) {   /* 0x16: write up to 16 bytes */
    u8 b[22] = {0x16, 0x04, (u8)(addr >> 16), (u8)(addr >> 8), (u8)addr, (u8)n};
    memcpy(b + 6, data, n);
    char what[40];
    snprintf(what, sizeof what, "the write to %06X", addr);
    return send_acked(r, b, 22, what);
}
static void read_mem(Remote *r, u32 addr, int space, u16 n) {   /* 0x17: answer arrives as 0x21 */
    u8 b[7] = {0x17, (u8)(space ? 0x04 : 0x00), (u8)(addr >> 16), (u8)(addr >> 8), (u8)addr, (u8)(n >> 8), (u8)n};
    send(r, b, 7);
}
static void set_mode(Remote *r) { u8 b[3] = {0x12, 0x04, 0x37}; send(r, b, 3); }   /* continuous, buttons+acc+IR10+ext6 */
static void set_leds(Remote *r) { u8 b[2] = {0x11, (u8)(r->leds << 4)}; send(r, b, 2); }

static void setup(Remote *r) {
    set_leds(r);
    /* IR camera: on, "basic" points (10 bytes for 4 points, what report 0x37 carries), Wii's sensitivity */
    u8 on[2] = {0x13, 0x04}; send_acked(r, on, 2, "IR camera on (13)");
    u8 on2[2] = {0x1A, 0x04}; send_acked(r, on2, 2, "IR camera on (1A)");
    u8 one = 0x08; write_reg(r, 0xB00030, &one, 1);
    static const u8 blk1[9] = {0x02, 0x00, 0x00, 0x71, 0x01, 0x00, 0xAA, 0x00, 0x64};
    static const u8 blk2[2] = {0x63, 0x03};
    int ok = write_reg(r, 0xB00000, blk1, 9);
    ok &= write_reg(r, 0xB0001A, blk2, 2);
    u8 mode = 0x01; ok &= write_reg(r, 0xB00033, &mode, 1);   /* basic */
    ok &= write_reg(r, 0xB00030, &one, 1);
    if (r->heard) fprintf(stderr, "wiimote: Wii Remote %d IR camera set up%s\n", (int)(r - rm) + 1, ok ? "" : " (not all of it took)");
    read_mem(r, 0x0016, 0, 10);   /* accelerometer calibration */
    u8 st[2] = {0x15, 0x00}; send(r, st, 2);   /* status: is an extension plugged in? */
    set_mode(r);
}

static void ext_init(Remote *r) {   /* the unencrypted way: 0x55 to F0, 0x00 to FB */
    u8 a = 0x55, b = 0x00;
    write_reg(r, 0xA400F0, &a, 1);
    write_reg(r, 0xA400FB, &b, 1);
    read_mem(r, 0xA400FA, 1, 6);   /* its id */
    r->ext_setup = 1;
}

static void parse(Remote *r, const u8 *d, int n) {
    if (n < 3) return;
    r->heard = 1;
    u16 btn = (u16)(((d[1] | d[2] << 8)) & 0x9F1F);
    EnterCriticalSection(&r->lock);
    r->buttons = btn;
    switch (d[0]) {
    case 0x20:   /* status: extension bit 1 of the flags byte; answering a status changes the reporting mode back */
        if (n >= 4) {
            int ext = (d[3] & 0x02) != 0;
            if (!ext) r->ext = 0;
            LeaveCriticalSection(&r->lock);
            if (ext) ext_init(r);
            set_mode(r);
            return;
        }
        break;
    case 0x21:   /* read data: size/error in d[3], address d[4..5], data d[6..] */
        if (n >= 22) {
            u16 addr = (u16)(d[4] << 8 | d[5]);
            if (addr == 0x0016) {
                for (int k = 0; k < 3; k++) { r->cal_zero[k] = d[6 + k]; r->cal_one[k] = d[10 + k]; }
                r->have_cal = r->cal_one[0] != r->cal_zero[0];
            } else if (addr == 0x00FA) {   /* extension id: Nunchuk = 00 00 A4 20 00 00 */
                r->ext = d[8] == 0xA4 && d[9] == 0x20 && d[10] == 0x00 && d[11] == 0x00;
                fprintf(stderr, "wiimote: extension %02X%02X%02X%02X%02X%02X%s\n", d[6], d[7], d[8], d[9], d[10], d[11], r->ext ? " (Nunchuk)" : "");
            }
        }
        break;
    case 0x37:
        if (n >= 22) {
            r->acc[0] = (u16)(d[3] << 2 | ((d[1] >> 5) & 3));
            r->acc[1] = (u16)(d[4] << 2 | ((d[2] >> 4) & 2));
            r->acc[2] = (u16)(d[5] << 2 | ((d[2] >> 5) & 2));
            if (r->nq == 8) { memmove(r->q, r->q + 1, sizeof r->q - sizeof *r->q); r->nq--; }
            memcpy(r->q[r->nq++], r->acc, sizeof r->acc);
            for (int p = 0; p < 2; p++) {   /* two points per 5 bytes */
                const u8 *q = d + 6 + 5 * p;
                r->dot[2 * p][0] = (u16)(q[0] | ((q[2] >> 4) & 3) << 8);
                r->dot[2 * p][1] = (u16)(q[1] | ((q[2] >> 6) & 3) << 8);
                r->dot[2 * p + 1][0] = (u16)(q[3] | (q[2] & 3) << 8);
                r->dot[2 * p + 1][1] = (u16)(q[4] | ((q[2] >> 2) & 3) << 8);
            }
            memcpy(r->ncraw, d + 16, 6);
        }
        break;
    }
    LeaveCriticalSection(&r->lock);
}

static DWORD WINAPI reader(void *arg) {
    Remote *r = arg;
    setup(r);
    u8 buf[64];
    OVERLAPPED ov = {0};
    ov.hEvent = CreateEventA(NULL, TRUE, FALSE, NULL);
    int idle = 0, quiet = 0;   /* timeouts of 100 ms: since the last re-ask, since the last report */
    while (r->alive) {
        DWORD got = 0;
        ResetEvent(ov.hEvent);
        BOOL ok = ReadFile(r->h, buf, (DWORD)(r->in_len > 0 && r->in_len <= 64 ? r->in_len : 22), &got, &ov);
        if (!ok && GetLastError() == ERROR_IO_PENDING) {
            DWORD w = WaitForSingleObject(ov.hEvent, 100);
            if (w != WAIT_OBJECT_0) {
                CancelIo(r->h);
                quiet++;
                if (++idle > 50) { set_mode(r); idle = 0; }   /* quiet for 5 s: ask again */
                continue;
            }
            ok = GetOverlappedResult(r->h, &ov, &got, FALSE);
        }
        if (!ok) {
            if (GetLastError() == ERROR_DEVICE_NOT_CONNECTED) { fprintf(stderr, "wiimote: disconnected\n"); r->alive = 0; break; }
            Sleep(10);
            continue;
        }
        int was_quiet = quiet >= 10;
        quiet = 0;
        idle = 0;
        parse(r, buf, (int)got);
        /* reports after a second or more of silence: the remote has just connected (a DolphinBar lists all four
         * slots from the start, empty or not) or came back, so the setup sent before never reached it and its IR
         * camera is off. In reporting mode 0x37 a connected remote reports all the time. */
        if (was_quiet) {
            fprintf(stderr, "wiimote: Wii Remote %d connected: setting up its IR camera\n", (int)(r - rm) + 1);
            setup(r);
        }
        /* rumble / LED changes from the game */
        static int sent_r[NWM] = {-1, -1, -1, -1}, sent_l[NWM] = {-1, -1, -1, -1};
        int i = (int)(r - rm);
        if (r->rumble != sent_r[i] || r->leds != sent_l[i]) { sent_r[i] = r->rumble; sent_l[i] = r->leds; set_leds(r); }
    }
    CloseHandle(ov.hEvent);
    return 0;
}

static void find_remotes(void) {
    HMODULE hid = LoadLibraryA("hid.dll");
    if (!hid) return;
    *(FARPROC *)&HidD_GetHidGuid_ = GetProcAddress(hid, "HidD_GetHidGuid");
    *(FARPROC *)&HidD_GetAttributes_ = GetProcAddress(hid, "HidD_GetAttributes");
    *(FARPROC *)&HidD_SetOutputReport_ = GetProcAddress(hid, "HidD_SetOutputReport");
    *(FARPROC *)&HidD_GetPreparsedData_ = GetProcAddress(hid, "HidD_GetPreparsedData");
    *(FARPROC *)&HidD_FreePreparsedData_ = GetProcAddress(hid, "HidD_FreePreparsedData");
    *(FARPROC *)&HidP_GetCaps_ = GetProcAddress(hid, "HidP_GetCaps");
    if (!HidD_GetHidGuid_ || !HidD_GetAttributes_) return;
    GUID g;
    HidD_GetHidGuid_(&g);
    HDEVINFO set = SetupDiGetClassDevsA(&g, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return;
    SP_DEVICE_INTERFACE_DATA ifd = {sizeof ifd};
    for (DWORD i = 0; nrm < NWM && SetupDiEnumDeviceInterfaces(set, NULL, &g, i, &ifd); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailA(set, &ifd, NULL, 0, &need, NULL);
        SP_DEVICE_INTERFACE_DETAIL_DATA_A *det = calloc(1, need + 8);
        if (!det) continue;
        det->cbSize = sizeof *det;
        if (SetupDiGetDeviceInterfaceDetailA(set, &ifd, det, need, NULL, NULL)) {
            HANDLE h = CreateFileA(det->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
            if (h != INVALID_HANDLE_VALUE) {
                HIDD_ATTRIBUTES_ at = {sizeof at};
                if (HidD_GetAttributes_(h, &at) && at.VendorID == 0x057E && (at.ProductID == 0x0306 || at.ProductID == 0x0330)) {
                    Remote *r = &rm[nrm++];
                    memset(r, 0, sizeof *r);
                    memset(r->dot, 0xFF, sizeof r->dot);   /* no points until the camera reports some */
                    r->h = h;
                    r->out_len = 22; r->in_len = 22;
                    void *pp;
                    if (HidD_GetPreparsedData_ && HidP_GetCaps_ && HidD_GetPreparsedData_(h, &pp)) {
                        HIDP_CAPS_ caps;
                        if (HidP_GetCaps_(pp, &caps) == 0x00110000) { r->out_len = caps.OutputReportByteLength; r->in_len = caps.InputReportByteLength; }
                        HidD_FreePreparsedData_(pp);
                    }
                    r->leds = 1 << (nrm - 1 < 4 ? nrm - 1 : 3);
                    InitializeCriticalSection(&r->lock);
                    r->alive = 1;
                    fprintf(stderr, "wiimote: Wii Remote %d (%s)\n", nrm, at.ProductID == 0x0330 ? "RVL-CNT-01-TR" : "RVL-CNT-01");
                    CreateThread(NULL, 0, reader, r, 0, NULL);
                } else
                    CloseHandle(h);
            }
        }
        free(det);
    }
    SetupDiDestroyDeviceInfoList(set);
    if (!nrm) fprintf(stderr, "wiimote: no Wii Remote paired with Windows (Bluetooth settings: add device, press the red sync button)\n");
}

int wiimote_hid_frame(int idx, WiiFrame *f) {
    if (!started) { started = 1; find_remotes(); }
    if (idx < 0 || idx >= nrm || !rm[idx].alive) return 0;
    Remote *r = &rm[idx];
    EnterCriticalSection(&r->lock);
    f->buttons = r->buttons;
    /* accelerometer: (raw - zero) per (one g - zero), in WPAD's ~100 per g */
    int first = r->nq > 4 ? r->nq - 4 : 0;   /* the newest four at most */
    f->nacc = (u8)(r->nq - first);
    for (int k = 0; k < 3; k++) {
        int zero = r->have_cal ? r->cal_zero[k] << 2 : 0x200, one = r->have_cal ? r->cal_one[k] << 2 : 0x268;
        int span = one - zero ? one - zero : 1;
        f->acc[k] = (s16)((r->acc[k] - zero) * 100 / span);
        for (int i = first; i < r->nq; i++) f->accs[i - first][k] = (s16)((r->q[i][k] - zero) * 100 / span);
    }
    r->nq = 0;
    f->flags |= WF_RAWIR;
    int seen = 0;
    for (int k = 0; k < 4; k++) {
        f->dot[k][0] = r->dot[k][0] >= 1023 || r->dot[k][1] >= 767 ? 1023 : r->dot[k][0];
        f->dot[k][1] = r->dot[k][1] < 767 ? 767 - r->dot[k][1] : r->dot[k][1];   /* the camera counts y the other way up from WPAD */
        seen += f->dot[k][0] < 1023;
    }
    /* for mss.log: when the camera starts or stops seeing the sensor bar (a few times at most) */
    static int last_seen[NWM] = {-1, -1, -1, -1}, notes;
    if ((seen > 0) != (last_seen[idx] > 0) && notes < 20) {
        notes++;
        if (seen) fprintf(stderr, "wiimote: Wii Remote %d sees %d sensor bar point%s (%u,%u)\n", idx + 1, seen, seen == 1 ? "" : "s", f->dot[0][0], f->dot[0][1]);
        else fprintf(stderr, "wiimote: Wii Remote %d sees no sensor bar points\n", idx + 1);
    }
    last_seen[idx] = seen;
    if (r->ext) {
        f->flags |= WF_NUNCHUK | WF_NCACC;
        const u8 *e = r->ncraw;
        f->nc_x = (s8)(e[0] - 128);
        f->nc_y = (s8)(e[1] - 128);
        int ax = e[2] << 2 | ((e[5] >> 2) & 3), ay = e[3] << 2 | ((e[5] >> 4) & 3), az = e[4] << 2 | ((e[5] >> 6) & 3);
        f->nc_acc[0] = (s16)((ax - 0x200) * 100 / 0xCC);   /* Nunchuk: ~0xCC (10-bit) per g */
        f->nc_acc[1] = (s16)((ay - 0x200) * 100 / 0xCC);
        f->nc_acc[2] = (s16)((az - 0x200) * 100 / 0xCC);
        if (!(e[5] & 1)) f->buttons |= 0x2000;   /* Z (bits are 0 when pressed) */
        if (!(e[5] & 2)) f->buttons |= 0x4000;   /* C */
    }
    LeaveCriticalSection(&r->lock);
    return 1;
}

void wiimote_hid_set(int idx, int rumble, int player) {
    if (idx < 0 || idx >= nrm) return;
    rm[idx].rumble = rumble != 0;
    rm[idx].leds = player >= 1 && player <= 4 ? 1 << (player - 1) : 1;
}
#else
int wiimote_hid_frame(int idx, WiiFrame *f) { (void)idx; (void)f; return 0; }
void wiimote_hid_set(int idx, int rumble, int player) { (void)idx; (void)rumble; (void)player; }
#endif
