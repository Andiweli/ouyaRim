/* Process-level services: init, clocks, data root. */
#ifndef OSK_PLATFORM_PLATFORM_H
#define OSK_PLATFORM_PLATFORM_H

#include <osk/types.h>

typedef struct OskClocks {
    int cpu_mhz, gpu_mhz, bus_mhz, gpu_xbar_mhz; /* 0 on host */
    /* device state for comparing HARDWARE runs taken at different times (0 / -1 on host) */
    int batt_pct, charging, batt_temp_raw; /* batt_temp_raw = scePowerGetBatteryTemp() as returned */
} OskClocks;

/* Creates the data root, configures analog sampling. Does not change clocks. */
OskResult osk_platform_init(void);
/* Flushes the log. */
void osk_platform_shutdown(void);

/* 0 leaves a clock unchanged. Vita maxima for homebrew: cpu 444, gpu 222, bus 222. Asking for a
 * GPU clock also sets the GPU crossbar (166 when gpu >= 166). No-op on host. */
OskResult osk_platform_set_clocks(int cpu_mhz, int gpu_mhz, int bus_mhz);
void osk_platform_get_clocks(OskClocks *out);

/* Directory with a trailing '/'. Vita: "ux0:data/opensk/". Host: $OSK_DATA or "./data/". */
const char *osk_data_root(void);
/* Writes data_root + relative into `out` and returns it, or NULL if it does not fit. */
const char *osk_platform_path(char *out, size_t out_size, const char *relative);

/* Resets the auto-suspend/dim timers (call during long loads). */
void osk_platform_keep_awake(void);

#endif
