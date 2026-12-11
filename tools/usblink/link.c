/* System-shell half of OSK link: a computer on the other end of the USB cable (scripts/vita_usb.py) opens and closes the
 * game and moves files. Loaded by the game in test mode (engine/app/vita/usblink.c), gone after a restart of the Vita.
 * It holds no power lock: the Vita sleeps as usual except for the seconds an "awake" command asks for.
 *
 * Commands are lines, answered with one line each ("ok ...", "err <code>") unless noted:
 *   hello                         "osk-link 1"
 *   launch ID | quit ID | running ID        running: "ok 0" / "ok 1"
 *   awake SECONDS                 no automatic sleep for that long (0: as usual again)
 *   stat PATH                     "ok SIZE"
 *   ls PATH                       lines "f SIZE NAME" / "d 0 NAME", then "ok COUNT"
 *   get PATH                      "ok SIZE", then blocks of BLOCK bytes, each after a '+' from the computer, then "ok CRC"
 *   put SIZE PATH                 "ok", then the computer sends blocks of BLOCK bytes, each answered "+", then "ok CRC".
 *                                 Written to PATH.part; the old file is replaced only when all of it arrived.
 *   rm PATH | mkdir PATH | mv PATH|PATH
 *   off                           stops the link and gives the port back to content manager mode
 * File commands are refused ("err busy") while the game runs, unless "force 1" was sent: the game reads the card then. */
#include <psp2/appmgr.h>
#include <psp2/io/dirent.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/usbserial.h>
#include "link.h"

#define GAME "OSKV00001"
#define LOG "ux0:data/opensk/link/link.log"
#define BLOCK 0x8000
#define PIECE 0x1000

/* sceUsbSerialStatus: 1 = a computer has the port open, 0 = waiting for one */
#define SERIAL_OFF ((int)0x80244401)
#define SERIAL_LOST ((int)0x80244403)

static char s_buf[BLOCK];
static int s_on = 1, s_fresh = 1, s_force;
static SceUID s_sema;
static volatile unsigned long long s_awake_until;

static unsigned long long now_us(void) { return sceKernelGetSystemTimeWide(); }

static void note(const char *what, int v) {
    char l[96];
    int n = sceClibSnprintf(l, sizeof l, "[%u] %s 0x%08X\n", (unsigned)(now_us() / 1000000u), what, v);
    SceUID fd = sceIoOpen(LOG, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
    if (fd < 0) return;
    sceIoWrite(fd, l, n);
    sceIoClose(fd);
}

static unsigned crc32(unsigned c, const void *data, int n) {
    static unsigned t[256];
    if (!t[1])
        for (unsigned i = 0; i < 256; i++) {
            unsigned v = i;
            for (int k = 0; k < 8; k++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1;
            t[i] = v;
        }
    const unsigned char *p = data;
    c = ~c;
    while (n-- > 0) c = t[(c ^ *p++) & 255] ^ (c >> 8);
    return ~c;
}

/* ---- the cable ---- */
static int tx(const void *data, int n) {
    const char *p = data;
    while (n > 0) {
        int k = n < PIECE ? n : PIECE, r = (int)sceUsbSerialSend(p, k, 0, -1);
        if (r < 0) return r;
        p += k, n -= k;
    }
    return 0;
}

static int txs(const char *s) { return tx(s, sceClibStrnlen(s, 0x400)); }

static int say(const char *fmt, int v) {
    char l[64];
    sceClibSnprintf(l, sizeof l, fmt, v);
    return txs(l);
}

/* exactly n bytes; < 0 when the computer has gone */
static int rx(void *out, int n) {
    char *p = out;
    while (n > 0) {
        int k = n < PIECE ? n : PIECE, r = (int)sceUsbSerialRecv(p, k, 0, -1);
        if (r < 0) return r;
        if (!r) {
            int st = sceUsbSerialStatus();
            if (st != 1) return st < 0 ? st : -1;
            sceKernelDelayThread(1000);
            continue;
        }
        p += r, n -= r;
    }
    return 0;
}

static int rx_line(char *out, int cap) {
    int n = 0;
    for (;;) {
        char c;
        int r = rx(&c, 1);
        if (r < 0) return r;
        if (c == '\n') break;
        if (c != '\r' && n < cap - 1) out[n++] = c;
    }
    out[n] = 0;
    return n;
}

/* ---- commands ---- */
static int running(const char *id) {
    SceUID pid;
    return sceAppMgrGetIdByName(&pid, id) >= 0;
}

static int has(const char *s, const char *prefix) { return !sceClibStrncmp(s, prefix, sceClibStrnlen(prefix, 128)); }

/* Only the game's own folders (and the crash dumps beside its data) may be changed. */
static int may_write(const char *p) {
    for (const char *c = p; *c; c++)
        if (c[0] == '.' && c[1] == '.') return 0;
    if (has(p, "ux0:data/opensk/saves")) return 0;
    return has(p, "ux0:data/opensk") || has(p, "ux0:app/" GAME "/") || has(p, "ux0:data/psp2core-");
}

static int number(const char **s) {
    int v = 0;
    while (**s >= '0' && **s <= '9') v = v * 10 + (*(*s)++ - '0');
    while (**s == ' ') (*s)++;
    return v;
}

static int cmd_ls(const char *path) {
    SceUID d = sceIoDopen(path);
    if (d < 0) return say("err 0x%08X\n", d);
    int n = 0, r = 0;
    static SceIoDirent e;
    for (;;) {
        sceClibMemset(&e, 0, sizeof e);
        if (sceIoDread(d, &e) <= 0) break;
        char l[320];
        const int dir = SCE_S_ISDIR(e.d_stat.st_mode);
        sceClibSnprintf(l, sizeof l, "%s %u %s\n", dir ? "d" : "f", dir ? 0u : (unsigned)e.d_stat.st_size, e.d_name);
        if ((r = txs(l)) < 0) break;
        n++;
    }
    sceIoDclose(d);
    return r < 0 ? r : say("ok %d\n", n);
}

static int cmd_get(const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (fd < 0) return say("err 0x%08X\n", fd);
    int size = (int)sceIoLseek(fd, 0, SCE_SEEK_END), r = say("ok %d\n", size);
    sceIoLseek(fd, 0, SCE_SEEK_SET);
    unsigned c = 0;
    int bad = 0;
    for (int left = size; r >= 0 && left > 0;) {
        int k = left < BLOCK ? left : BLOCK, got = 0;
        char go;
        if ((r = rx(&go, 1)) < 0) break;
        while (got < k) {
            int g = sceIoRead(fd, s_buf + got, k - got);
            if (g <= 0) break;
            got += g;
        }
        if (got < k) bad = 1, sceClibMemset(s_buf + got, 0, k - got); /* the promised length is kept; the CRC is not */
        c = crc32(c, s_buf, k);
        r = tx(s_buf, k);
        left -= k;
    }
    sceIoClose(fd);
    if (r < 0) return r;
    return bad ? txs("err read\n") : say("ok %08X\n", (int)c);
}

static int cmd_put(const char *a) {
    const int size = number(&a);
    if (!may_write(a)) return txs("err path\n");
    char part[256];
    sceClibSnprintf(part, sizeof part, "%s.part", a);
    sceIoRemove(part);
    SceUID fd = sceIoOpen(part, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) return say("err 0x%08X\n", fd);
    int r = txs("ok\n"), err = 0;
    unsigned c = 0;
    for (int left = size; r >= 0 && left > 0;) {
        int k = left < BLOCK ? left : BLOCK;
        if ((r = rx(s_buf, k)) < 0) break;
        c = crc32(c, s_buf, k);
        if (!err) {
            int w = sceIoWrite(fd, s_buf, k);
            if (w != k) err = w < 0 ? w : -1;
        }
        r = txs("+\n");
        left -= k;
    }
    sceIoClose(fd);
    if (r >= 0 && !err) {
        sceIoRemove(a); /* a rename does not replace */
        err = sceIoRename(part, a);
    }
    if (r < 0 || err) sceIoRemove(part);
    if (r < 0) return r;
    return err < 0 ? say("err 0x%08X\n", err) : say("ok %08X\n", (int)c);
}

static int result(int r) { return r < 0 ? say("err 0x%08X\n", r) : say("ok %d\n", r); }

static int command(char *l) {
    const char *a = l;
    while (*a && *a != ' ') a++;
    while (*a == ' ') a++;

    if (has(l, "hello")) return txs("osk-link 1\n");
    if (has(l, "running ")) return say("ok %d\n", running(a));
    if (has(l, "awake ")) {
        s_awake_until = now_us() + (unsigned long long)number(&a) * 1000000u;
        return txs("ok\n");
    }
    if (has(l, "force ")) {
        s_force = number(&a);
        return txs("ok\n");
    }
    if (has(l, "launch ")) {
        char uri[64];
        sceClibSnprintf(uri, sizeof uri, "psgm:play?titleid=%s", a);
        int r = sceAppMgrLaunchAppByUri(0xFFFFF, uri);
        sceKernelDelayThread(10000);
        int r2 = sceAppMgrLaunchAppByUri(0xFFFFF, uri); /* the first may only bring the shell to the front */
        return result(r2 < 0 ? r : r2);
    }
    if (has(l, "quit ")) return result(sceAppMgrDestroyAppByName(a));
    if (has(l, "off")) {
        txs("ok\n");
        s_on = 0;
        return 0;
    }
    if (!s_force && running(GAME)) return txs("err busy\n");
    if (has(l, "stat ")) {
        SceIoStat st;
        sceClibMemset(&st, 0, sizeof st);
        int r = sceIoGetstat(a, &st);
        return r < 0 ? say("err 0x%08X\n", r) : say("ok %u\n", (int)st.st_size);
    }
    if (has(l, "ls ")) return cmd_ls(a);
    if (has(l, "get ")) return cmd_get(a);
    if (has(l, "put ")) return cmd_put(a);
    if (has(l, "rm ")) return may_write(a) ? result(sceIoRemove(a)) : txs("err path\n");
    if (has(l, "mkdir ")) return may_write(a) ? result(sceIoMkdir(a, 0777)) : txs("err path\n");
    if (has(l, "mv ")) {
        char *b = (char *)a;
        while (*b && *b != '|') b++;
        if (!*b) return txs("err usage\n");
        *b++ = 0;
        return may_write(a) && may_write(b) ? result(sceIoRename(a, b)) : txs("err path\n");
    }
    return txs("err unknown\n");
}

/* ---- threads ---- */
static int awake_thread(SceSize n, void *p) {
    (void)n, (void)p;
    for (;;) {
        if (now_us() < s_awake_until) sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
        sceKernelDelayThread(5000000);
    }
    return 0;
}

static int link_thread(SceSize n, void *p) {
    (void)n, (void)p;
    int last = 0x7FFFFFFF;
    static char line[320];
    for (;;) {
        if (!s_on) {
            sceUsbSerialClose();
            oskLinkUsbGiveBack();
            s_awake_until = 0;
            note("off", 0);
            while (sceKernelPollSema(s_sema, 1) < 0) sceKernelDelayThread(500000); /* the game asks for it again */
            s_on = s_fresh = 1;
        }
        int st = sceUsbSerialStatus();
        if (st == SERIAL_LOST) sceUsbSerialClose(), st = SERIAL_OFF;
        if (st == SERIAL_OFF) {
            /* Only the first time does it push another USB mode aside. Later on that could be a drive a computer is
             * writing to (VitaShell's USB mode): then it waits until the port is free. */
            if (s_fresh) note("port freed", oskLinkUsbTake()), s_fresh = 0;
            st = sceUsbSerialStart();
            if (st >= 0) st = sceUsbSerialSetup(1);
            if (st >= 0) st = sceUsbSerialStatus();
            if (st < 0) {
                if (st != last) note("port not started", st), last = st;
                sceKernelDelayThread(2000000);
                continue;
            }
        }
        if (st != last) note("port", st), last = st;
        if (st != 1) {
            sceKernelDelayThread(100000);
            continue;
        }
        if (rx_line(line, sizeof line) > 0) command(line);
    }
    return 0;
}

int _start(SceSize, void *) __attribute__((weak, alias("module_start")));
int module_start(SceSize args, void *argp) {
    if (args >= sizeof(int *) && argp) { /* in the game's process: only to find the shell */
        **(int **)argp = oskLinkShellPid();
        return SCE_KERNEL_START_NO_RESIDENT;
    }
    s_sema = sceKernelCreateSema("osk_link", SCE_KERNEL_ATTR_OPENABLE, 0, 1, NULL);
    note("start", s_sema);
    SceUID a = sceKernelCreateThread("osk_link_awake", awake_thread, 0x10000100, 0x1000, 0, 0, NULL);
    SceUID t = sceKernelCreateThread("osk_link", link_thread, 0x10000100, 0x4000, 0, 0, NULL);
    if (t < 0 || a < 0) return SCE_KERNEL_START_FAILED;
    sceKernelStartThread(a, 0, NULL);
    sceKernelStartThread(t, 0, NULL);
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void *argp) {
    (void)args, (void)argp;
    return SCE_KERNEL_STOP_CANCEL;
}
