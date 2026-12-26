/* The echo of a room (REVB records, I3DL2 parameters): first reflections, then a dense tail out of eight delay lines that feed
 * one another. Runs at half the output's rate. Fixed storage, mixer thread only. */
#ifndef OSK_AUDIO_ROOM_H
#define OSK_AUDIO_ROOM_H

#include <osk/types.h>

#define OSK_ROOM_LINES 8
#define OSK_ROOM_LINE 1024u /* samples at 24 kHz, a power of two */
#define OSK_ROOM_PRE 4096u  /* 170 ms */

typedef struct OskRoomShape {
    f32 decay_sec;       /* until the tail is 60 dB down */
    f32 hf, hf_ref_hz;   /* what is left of the sound above that frequency, 0..1 */
    f32 hf_decay;        /* the tail's length up there, as a part of the whole tail's: 0.1..1 */
    f32 early_ms, late_ms; /* after the sound itself */
    f32 diffusion;       /* 0..1 */
} OskRoomShape;

typedef struct OskRoom {
    f32 pre[OSK_ROOM_PRE];
    f32 line[OSK_ROOM_LINES][OSK_ROOM_LINE];
    f32 ap[5][512];      /* three before the lines, one for each side's reflections */
    f32 lp[OSK_ROOM_LINES];
    f32 shelf;
    f32 g[OSK_ROOM_LINES], norm, hf, k, diff; /* in use; they glide to the room's */
    f32 air;
    f32 last[2];
    u32 w, early, late;  /* write position, delays in use */
    u32 quiet;           /* samples without a sound */
    u8 running;
} OskRoom;

void osk_room_reset(OskRoom *m);
/* Adds the room's answer to the n samples in l and r. The two levels go from their first to their second value meanwhile.
 * 0 = its state was no sound any more (it starts afresh). */
int osk_room_run(OskRoom *m, const OskRoomShape *s, s32 *l, s32 *r, u32 n, const f32 late[2], const f32 early[2]);
/* How loud the whole tail of a room is beside the sound at a late level of 0 dB: the longer it lasts, the more of it there is.
 * osk_room_run's late level includes this already (1 = the tail has the energy of what went in). */
f32 osk_room_tail(f32 decay_sec);

#endif
