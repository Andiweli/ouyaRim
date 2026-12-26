/* Synchronous positional file reads (used on IO threads). osk_file_read_at is safe to call
 * concurrently on one OskFile. */
#ifndef OSK_PLATFORM_FILE_H
#define OSK_PLATFORM_FILE_H

#include <osk/types.h>

typedef struct OskFile {
    intptr_t fd; /* -1 when closed */
    u64 size;
} OskFile;

OskResult osk_file_open(OskFile *f, const char *path); /* read only */
static inline u64 osk_file_size(const OskFile *f) { return f->size; }
/* Returns bytes read (less than `size` only at end of file) or a negative OskResult. */
s64 osk_file_read_at(OskFile *f, u64 offset, void *dst, size_t size);
void osk_file_close(OskFile *f);

/* T-P3: synchronous osk_file_read_at calls made by the game thread (each one stalls the frame: ~3.3 ms per random
 * request on the HARDWARE memory card, HARDWARE_CONSTRAINTS.md "Calibration 0.3.0"). The thread that last called
 * osk_file_mark_game_thread() counts as the game thread; reads from other threads (stream IO, audio, save) are
 * not counted. Cumulative counters (callers take deltas); written by the game thread only. */
typedef struct OskFileSyncStats {
    u32 reads;
    u32 opens;    /* osk_file_open calls (open + stat: ~0.7-1 ms each on HARDWARE), time included in us */
    u32 max_us;   /* longest single read or open */
    u64 bytes;
    u64 us;       /* wall time inside the reads */
} OskFileSyncStats;
void osk_file_mark_game_thread(void);
const OskFileSyncStats *osk_file_game_thread_stats(void);
/* Reads the storage refused so far, on any thread (Vita: the memory card is failing; always 0 on the host). */
u32 osk_file_read_errors(void);
/* Creates/truncates `path` and writes `size` bytes. */
OskResult osk_file_write_all(const char *path, const void *data, size_t size);

#endif
