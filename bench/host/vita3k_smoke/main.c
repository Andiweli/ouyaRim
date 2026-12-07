/* Trivial VPK used to test scripts/vita3k_run.sh. Not part of the engine.
 * Writes a log and a frame CSV under ux0:data/opensk/, then exits (or hangs / crashes if the
 * matching control file exists, to exercise the runner's timeout and crash detection). */
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <stdio.h>
#include <string.h>

#define DIR "ux0:data/opensk"

static void put(SceUID fd, const char *s) {
    sceIoWrite(fd, s, strlen(s));
}

static int exists(const char *path) {
    SceIoStat st;
    return sceIoGetstat(path, &st) >= 0;
}

int main(void) {
    sceIoMkdir(DIR, 0777);
    SceUID log = sceIoOpen(DIR "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    SceUID csv = sceIoOpen(DIR "/frames.csv", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    char line[96];
    put(log, "smoke: start\n");
    put(csv, "frame,frame_ms\n");

    uint64_t last = sceKernelGetProcessTimeWide();
    for (int i = 0; i < 120; i++) {
        sceDisplayWaitVblankStart();
        uint64_t now = sceKernelGetProcessTimeWide();
        snprintf(line, sizeof line, "%d,%.3f\n", i, (double)(now - last) / 1000.0);
        put(csv, line);
        last = now;
    }
    sceIoClose(csv);

    if (exists(DIR "/smoke_crash")) {
        put(log, "smoke: crashing on request\n");
        sceIoClose(log);
        *(volatile int *)0 = 1;
    }
    if (exists(DIR "/smoke_hang")) {
        put(log, "smoke: hanging on request\n");
        for (;;)
            sceKernelDelayThread(1000000);
    }
    put(log, "smoke: done\n");
    sceIoClose(log);
    sceKernelExitProcess(0);
    return 0;
}
