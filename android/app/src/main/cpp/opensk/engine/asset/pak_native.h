/* The long plain arrays of a payload (vertices, indices, animation keys, collision triangles) in the CPU's byte order.
 * On a little-endian CPU nothing happens. On a big-endian one they are swapped once, right after the read, so that the
 * loops over them and the GPU get native numbers; the headers and tables around them stay as they are in the file
 * (osk/le_begin.h). Called by the readers of asset/pak.c and asset/stream.c for every read; a read that does not hold a
 * whole payload is left alone. */
#ifndef OSK_ASSET_PAK_NATIVE_H
#define OSK_ASSET_PAK_NATIVE_H

#include <osk/pak.h>

#if OSK_BIG_ENDIAN
void osk_payload_native(void *payload, u32 size);
#else
static inline void osk_payload_native(void *payload, u32 size) { (void)payload, (void)size; }
#endif

#endif
