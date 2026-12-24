#include "platform/platform.h"
#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

const char *osk_data_root(void) { return "ux0:data/opensk/"; } /* mapped by osk_path_map (android/osk_android.h) */

OskResult osk_platform_init(void)
{
    return OSK_OK;
}

void osk_platform_shutdown(void) { osk_log_flush(); }

OskResult osk_platform_set_clocks(int cpu_mhz, int gpu_mhz, int bus_mhz)
{
    (void)cpu_mhz;
    (void)gpu_mhz;
    (void)bus_mhz;
    return OSK_OK;
}

void osk_platform_get_clocks(OskClocks *out) { memset(out, 0, sizeof *out); }
void osk_platform_keep_awake(void) {}
