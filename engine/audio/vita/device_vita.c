/* sceAudioOut MAIN port. Notes carried over from the Skyrim-Vita backport (VITA_PERFORMANCE_AUDIT.md):
 * the grain must be a multiple of 64 (480 fails with 0x80260006), and suspend/resume must not turn
 * into a catch-up spin. Output is paced only by the blocking write, so nothing accumulates across a
 * suspend; a failing port is closed and reopened by the mixer thread with a delay. */
#include "audio/device.h"

#include <psp2/audioout.h>

static int s_port = -1;

int osk_audio_device_open(u32 grain)
{
    int port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, (int)grain, 48000, SCE_AUDIO_OUT_MODE_STEREO);
    if (port < 0)
        return port;
    int vol[2] = { SCE_AUDIO_VOLUME_0DB, SCE_AUDIO_VOLUME_0DB };
    sceAudioOutSetVolume(port, SCE_AUDIO_VOLUME_FLAG_L_CH | SCE_AUDIO_VOLUME_FLAG_R_CH, vol);
    s_port = port;
    return 0;
}

int osk_audio_device_write(const s16 *buf) { return s_port < 0 ? -1 : sceAudioOutOutput(s_port, buf); }

void osk_audio_device_close(void)
{
    if (s_port >= 0)
        sceAudioOutReleasePort(s_port);
    s_port = -1;
}
