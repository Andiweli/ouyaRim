/* OpenSK-Vita shared base types. Included by the Vita runtime (C11) and the desktop compiler (C++17).
 * CONTRACT FILE: changes require lead approval and an INTERFACES.md version bump. */
#ifndef OSK_TYPES_H
#define OSK_TYPES_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int8_t s8;
typedef int16_t s16;
typedef int32_t s32;
typedef int64_t s64;
typedef float f32;

#define OSK_ALIGN_UP(x, a) (((x) + ((a) - 1)) & ~((a) - 1))
#define OSK_ARRAY_COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define OSK_FOURCC(a, b, c, d) ((u32)(a) | ((u32)(b) << 8) | ((u32)(c) << 16) | ((u32)(d) << 24))

#if defined(__cplusplus)
#define OSK_STATIC_ASSERT(c, m) static_assert(c, m)
#else
#define OSK_STATIC_ASSERT(c, m) _Static_assert(c, m)
#endif

/* Skyrim world units. 1 unit ~= 1.428 cm. Exterior cell = 4096 units square, Z up. */
#define OSK_CELL_SIZE 4096.0f
#define OSK_CELL_SIZE_I 4096

/* Error codes shared across modules. Negative = failure. */
typedef enum OskResult {
    OSK_OK = 0,
    OSK_ERR_GENERIC = -1,
    OSK_ERR_NOMEM = -2,
    OSK_ERR_IO = -3,
    OSK_ERR_FORMAT = -4,
    OSK_ERR_NOT_FOUND = -5,
    OSK_ERR_BUSY = -6,
    OSK_ERR_UNSUPPORTED = -7,
    OSK_ERR_GPU = -8,
    OSK_ERR_CANCELLED = -100
} OskResult;

#endif
