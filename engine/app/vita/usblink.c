/* Puts OSK link (tools/usblink) into the system shell, so a computer can open and close the game and move files over the
 * USB cable (scripts/vita_usb.py). Only for test runs: scripts/vita_usb.py install puts ux0:data/opensk/link/on.txt on the
 * card, and without that file nothing here runs. The link lasts until the Vita restarts. */
#include "app/vita/usblink.h"
#ifndef OSK_USB_LINK
void osk_usb_link_start(void) {}
#else
#include <psp2/appmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/modulemgr.h>
#include <psp2/kernel/threadmgr.h>
#include <taihen.h>
#include "core/log.h"

#define DIR "ux0:data/opensk/link/"

void osk_usb_link_start(void) {
    SceUID fd = sceIoOpen(DIR "on.txt", SCE_O_RDONLY, 0);
    if (fd < 0) return;
    sceIoClose(fd);

    SceUID sema = sceKernelOpenSema("osk_link"); /* already there since the Vita started: switched on again if it was off */
    if (sema >= 0) {
        sceKernelSignalSema(sema, 1);
        sceKernelCloseSema(sema);
        OSK_LOGI("usb link: already loaded");
        return;
    }
    /* The file is out of the way while loading: should that bring the Vita down, the next start does not try again. */
    sceIoRemove(DIR "tried.txt");
    sceIoRename(DIR "on.txt", DIR "tried.txt");

    int pid = -1, *out = &pid, res = 0;
    SceUID k = taiLoadStartKernelModule(DIR "osk_link_k.skprx", 0, NULL, 0);
    SceUID m = k < 0 ? -1 : sceKernelLoadStartModule(DIR "osk_link.suprx", sizeof out, &out, 0, NULL, &res);
    SceUID s = pid < 0 ? -1 : taiLoadStartModuleForPid(pid, DIR "osk_link.suprx", 0, NULL, 0);
    OSK_LOGI("usb link: kernel module 0x%08X, shell pid 0x%08X (0x%08X), shell module 0x%08X", (unsigned)k, (unsigned)pid,
             (unsigned)m, (unsigned)s);
    if (s >= 0) sceIoRename(DIR "tried.txt", DIR "on.txt");
}
#endif
