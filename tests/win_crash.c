/* Linked into every test on Windows: a crash there says only "SegFault", so this prints where it was, caller by caller. */
#include <stdio.h>
#include <stdlib.h>
#include <windows.h>

static LONG WINAPI crash(EXCEPTION_POINTERS *e) {
    CONTEXT c = *e->ContextRecord;
    const DWORD64 image = (DWORD64)GetModuleHandleA(NULL);
    DWORD64 linked = 0; /* where it was linked for: from the file, Windows writes over what is in memory */
    char exe[MAX_PATH], cmd[MAX_PATH + 1024];
    GetModuleFileNameA(NULL, exe, MAX_PATH);
    FILE *f = fopen(exe, "rb");
    if (f) {
        IMAGE_DOS_HEADER d;
        IMAGE_NT_HEADERS64 h;
        if (fread(&d, sizeof d, 1, f) == 1 && !fseek(f, d.e_lfanew, SEEK_SET) && fread(&h, sizeof h, 1, f) == 1) linked = h.OptionalHeader.ImageBase;
        fclose(f);
    }
    int n = snprintf(cmd, sizeof cmd, "addr2line -Cfpe \"%s\"", exe);
    fflush(stdout);
    fprintf(stderr, "CRASH %08lx at %p, address %p, thread %lu\n", e->ExceptionRecord->ExceptionCode, e->ExceptionRecord->ExceptionAddress,
            (void *)(e->ExceptionRecord->NumberParameters > 1 ? e->ExceptionRecord->ExceptionInformation[1] : 0), GetCurrentThreadId());
    if (!c.Rip) c.Rip = *(DWORD64 *)c.Rsp, c.Rsp += 8; /* (a call of nothing: who called) */
    for (int i = 0; i < 24 && c.Rip; i++) {
        DWORD64 base = 0, frame = 0;
        void *data = NULL;
        const DWORD64 at = c.Rip - image + linked; /* (the image may lie elsewhere than it was linked for) */
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        fprintf(stderr, "  %s %llx\n", base == image || !base ? "" : "(not in the test)", (unsigned long long)at);
        if (base == image) n += snprintf(cmd + n, sizeof cmd - (size_t)n, " %llx", (unsigned long long)at);
        if (fn) RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fn, &c, &data, &frame, NULL);
        else c.Rip = *(DWORD64 *)c.Rsp, c.Rsp += 8;
    }
    fprintf(stderr, "%s\n", cmd);
    fflush(stderr);
    system(cmd);
    return EXCEPTION_CONTINUE_SEARCH;
}
__attribute__((constructor)) static void on_crash(void) { SetUnhandledExceptionFilter(crash); }
