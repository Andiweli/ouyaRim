#include "platform/platform.h"
#include "core/log.h"
#include "core/mem.h"

#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/power.h>

/* newlib allocates its malloc arena as one USER_RW block at startup; without this symbol it takes
 * 128 MiB, outside every budget. The engine allocates through vmem, so keep malloc small. An
 * executable overrides it with a plain `int _newlib_heap_size_user = ...;`. */
__attribute__((weak)) int _newlib_heap_size_user = 16 * 1024 * 1024;

const char *osk_data_root(void) { return "ux0:data/opensk/"; }

OskResult osk_platform_init(void)
{
    /* Both fail harmlessly when the directory exists. */
    sceIoMkdir("ux0:data", 0777);
    sceIoMkdir("ux0:data/opensk", 0777);
    static int heap_tracked;
    if (!heap_tracked) {
        heap_tracked = 1;
        osk_mem_track(OSK_MEM_CORE, _newlib_heap_size_user);
    }
    int rc = sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    if (rc < 0)
        OSK_LOGW("platform: analog sampling mode failed 0x%08x", (unsigned)rc);
    return OSK_OK;
}

void osk_platform_shutdown(void) { osk_log_flush(); }

static int set_one(const char *what, int rc)
{
    if (rc < 0)
        OSK_LOGW("platform: set %s clock failed 0x%08x", what, (unsigned)rc);
    return rc >= 0;
}

OskResult osk_platform_set_clocks(int cpu_mhz, int gpu_mhz, int bus_mhz)
{
    int ok = 1;
    if (cpu_mhz > 0)
        ok &= set_one("cpu", scePowerSetArmClockFrequency(cpu_mhz));
    if (bus_mhz > 0)
        ok &= set_one("bus", scePowerSetBusClockFrequency(bus_mhz));
    if (gpu_mhz > 0) {
        ok &= set_one("gpu", scePowerSetGpuClockFrequency(gpu_mhz));
        ok &= set_one("gpu xbar", scePowerSetGpuXbarClockFrequency(gpu_mhz >= 166 ? 166 : gpu_mhz));
    }
    return ok ? OSK_OK : OSK_ERR_GENERIC;
}

void osk_platform_get_clocks(OskClocks *out)
{
    out->cpu_mhz = scePowerGetArmClockFrequency();
    out->gpu_mhz = scePowerGetGpuClockFrequency();
    out->bus_mhz = scePowerGetBusClockFrequency();
    out->gpu_xbar_mhz = scePowerGetGpuXbarClockFrequency();
    out->batt_pct = scePowerGetBatteryLifePercent();
    out->charging = scePowerIsBatteryCharging() ? 1 : 0;
    out->batt_temp_raw = scePowerGetBatteryTemp();
}

void osk_platform_keep_awake(void)
{
    sceKernelPowerTick(SCE_KERNEL_POWER_TICK_DEFAULT);
}
