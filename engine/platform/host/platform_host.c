#include "platform/platform.h"
#include "core/log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static char s_root[1024];

const char *osk_data_root(void)
{
    /* Re-read each call so tests can change $OSK_DATA. */
    const char *env = getenv("OSK_DATA");
    if (!env || !*env)
        return "./data/";
    size_t n = strlen(env);
    if (env[n - 1] == '/')
        return env;
    snprintf(s_root, sizeof s_root, "%s/", env);
    return s_root;
}

OskResult osk_platform_init(void)
{
    mkdir(osk_data_root(), 0777);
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
