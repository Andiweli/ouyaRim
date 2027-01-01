/* The frame counter of the settings' page Performance: the frames of the last half second, as so many a second. */
#ifndef OSK_HUD_FPS_H
#define OSK_HUD_FPS_H

#include <osk/types.h>

typedef struct OskFps {
    u64 since;  /* us, 0 = it just starts */
    u32 frames;
    int shown;
} OskFps;

/* Once for every frame; -1 = nothing counted yet. */
static inline int osk_fps_frame(OskFps *f, u64 now_us) {
    if (!f->since) {
        f->since = now_us, f->frames = 0, f->shown = -1;
        return -1;
    }
    f->frames++;
    const u64 t = now_us - f->since;
    if (t >= 500000u) f->shown = (int)((f->frames * (u64)1000000u + t / 2u) / t), f->since = now_us, f->frames = 0;
    return f->shown;
}
/* Below 15 red, below 25 yellow, else green (0xAABBGGRR). */
static inline u32 osk_fps_colour(int fps) { return fps < 15 ? 0xFF3838FFu : fps < 25 ? 0xFF30E0FFu : 0xFF50E060u; }

#endif
