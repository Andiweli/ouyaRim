/* Kernel half of OSK link. Loaded by the game in test mode only (engine/app/vita/usblink.c), never from a tai config: a
 * restart of the Vita removes it.
 *
 * The system shell's plugin talks through the firmware's own USB serial port, which a user process may open once nothing
 * else has the USB port. By default content manager mode (MTP) does, and only the kernel can make it let go. */
#include <psp2kern/kernel/cpu.h>
#include <psp2kern/kernel/modulemgr.h>
#include <psp2kern/kernel/sysroot.h>
#include <taihen.h>
#include "link.h"

int module_get_export_func(SceUID pid, const char *module, uint32_t library, uint32_t func, uintptr_t *out); /* taiHEN */

#define NID_UDCD_DRIVER 0xBC05A8FBu       /* SceUdcdForDriver */
#define NID_UDCD_STOP_CURRENT 0x0F3595AEu /* ksceUdcdStopCurrentInternal(bus) */
#define NID_MTP_START 0x6FC97594u         /* SceUsbMtp: started when a cable is put in */
#define USB_PORT_BUS 2

static volatile int s_taken;
static SceUID s_hook = -1;
static tai_hook_ref_t s_ref;

static int mtp_start(uint32_t a, uint32_t b, uint32_t c, uint32_t d) {
    if (s_taken) return 0;
    return TAI_CONTINUE(int, s_ref, a, b, c, d);
}

int oskLinkUsbTake(void) {
    int st, r;
    ENTER_SYSCALL(st);
    s_taken = 1;
    if (s_hook < 0)
        s_hook = taiHookFunctionExportForKernel(KERNEL_PID, &s_ref, "SceUsbMtp", TAI_ANY_LIBRARY, NID_MTP_START, mtp_start);
    uintptr_t f = 0;
    r = module_get_export_func(KERNEL_PID, "SceUdcd", NID_UDCD_DRIVER, NID_UDCD_STOP_CURRENT, &f);
    if (r >= 0 && f) r = ((int (*)(int))f)(USB_PORT_BUS);
    EXIT_SYSCALL(st);
    return r;
}

int oskLinkUsbGiveBack(void) {
    s_taken = 0;
    return 0;
}

int oskLinkShellPid(void) {
    int st;
    ENTER_SYSCALL(st);
    int r = ksceKernelSysrootGetShellPid();
    EXIT_SYSCALL(st);
    return r;
}

int _start(SceSize, void *) __attribute__((weak, alias("module_start")));
int module_start(SceSize args, void *argp) {
    (void)args, (void)argp;
    return SCE_KERNEL_START_SUCCESS;
}

int module_stop(SceSize args, void *argp) {
    (void)args, (void)argp;
    return SCE_KERNEL_STOP_CANCEL; /* stays until the Vita restarts: the shell's plugin uses it */
}
