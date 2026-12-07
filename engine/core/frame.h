/* Double-buffered frame allocator. Memory returned during frame N stays valid until the second
 * osk_frame_next() after it (i.e. through frame N+1, while the GPU consumes frame N).
 * osk_frame_alloc is lock free and may be called from jobs; osk_frame_next is main-thread only and
 * must not run while jobs that allocate are in flight. */
#ifndef OSK_CORE_FRAME_H
#define OSK_CORE_FRAME_H

#include <osk/types.h>

/* Splits `mem` into two halves. */
void osk_frame_init(void *mem, size_t size);
void osk_frame_shutdown(void);
/* `align` is a power of two (0 means 16). Returns NULL when the frame buffer is full. */
void *osk_frame_alloc(size_t size, size_t align);
/* Swaps buffers and resets the new current one. */
void osk_frame_next(void);

size_t osk_frame_capacity(void); /* bytes per frame */
size_t osk_frame_used(void);     /* current frame */
size_t osk_frame_peak(void);     /* high-water mark of any frame */
u32 osk_frame_failures(void);    /* allocations refused since init */

#endif
