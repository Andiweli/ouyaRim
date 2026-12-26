/* Single-producer (IO thread) / single-consumer (mixer thread) ring of ADPCM block groups in PLAY
 * ORDER: 0, 1, ... and, when looping, back from the loop's last block to its first block. No IO and no
 * allocation here; the producer supplies a read callback. */
#ifndef OSK_AUDIO_STREAM_RING_H
#define OSK_AUDIO_STREAM_RING_H

#include <osk/types.h>
#include <stdatomic.h>

#define OSK_STREAM_MAX_CHUNKS 8

/* Reads `bytes` at `offset` bytes into the sound's block data. Returns 1 on success. */
typedef int (*OskStreamReadFn)(void *user, u32 offset, void *dst, u32 bytes);

typedef struct OskStreamRing {
    u8 *buf; /* chunk_count * chunk_bytes */
    u32 chunk_bytes, chunk_count;
    u32 group_bytes, blocks_per_chunk;
    u32 total_blocks, loop_first_block, loop_end_block; /* end exclusive */
    int loop;
    u32 loops_left; /* producer: passes of the loop section still to play, 0 = endless */
    atomic_uint head, tail; /* chunks produced / consumed (free running) */
    u32 chunk_blocks[OSK_STREAM_MAX_CHUNKS];
    u32 next_block;    /* producer */
    atomic_uint ended; /* producer published the last block */
    u32 read_block;    /* consumer: block index within the tail chunk */
} OskStreamRing;

/* Returns 0 if the buffer cannot hold at least one block group per chunk. */
int osk_stream_ring_init(OskStreamRing *r, u8 *buf, u32 chunk_bytes, u32 chunk_count, u32 group_bytes,
                         u32 total_blocks, int loop, u32 loop_first_block, u32 loop_end_block);
/* After init, before the first fill: plays the loop section `count` times, then on to the sound's end (0 = endless). */
void osk_stream_ring_set_loop_count(OskStreamRing *r, u32 count);
/* Fills at most one chunk. Returns 1 if a chunk was published, 0 if full/ended, -1 on read error. */
int osk_stream_ring_fill(OskStreamRing *r, OskStreamReadFn read, void *user);
/* Copies the next block group into `dst`. Returns 0 if none is available (underrun or ended). */
int osk_stream_ring_pop(OskStreamRing *r, u8 *dst);
int osk_stream_ring_finished(const OskStreamRing *r); /* ended and drained */

#endif
