/* Host null device: consumes audio at real-time pace. */
#include "audio/device.h"
#include "platform/thread.h"

static u32 s_grain;

int osk_audio_device_open(u32 grain)
{
    s_grain = grain;
    return 0;
}

int osk_audio_device_write(const s16 *buf)
{
    (void)buf;
    osk_thread_sleep_us((u32)((u64)s_grain * 1000000u / 48000u));
    return 0;
}

void osk_audio_device_close(void) { s_grain = 0; }
