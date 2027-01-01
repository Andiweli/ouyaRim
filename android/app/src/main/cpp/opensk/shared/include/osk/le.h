/* Numbers of the data files, which are little-endian, on any CPU. Structs of a file format are declared between
 * le_begin.h and le_end.h, so the compiler reads their fields the right way round; this is for what it cannot do:
 *   OskLeU32 *p ... p[i].v      a plain array of numbers inside a payload
 *   osk_le32_copy(dst, src, n)  between a field that is an array and native numbers, either way (n in bytes)
 *   OSK_F3(r->pos)              such a field handed to a function that takes a native array (a copy on big-endian)
 * On a little-endian CPU all of it is what it was before: a plain pointer, memcpy, the array itself. */
#ifndef OSK_LE_H
#define OSK_LE_H

#include <string.h>

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#define OSK_BIG_ENDIAN 1
#else
#define OSK_BIG_ENDIAN 0
#endif

#include <osk/le_begin.h>
typedef struct OskLeU16 { u16 v; } OskLeU16;
typedef struct OskLeS16 { s16 v; } OskLeS16;
typedef struct OskLeU32 { u32 v; } OskLeU32;
typedef struct OskLeU64 { u64 v; } OskLeU64;
typedef struct OskLeF32 { f32 v; } OskLeF32;
#include <osk/le_end.h>

static inline void osk_le16_copy(void *dst, const void *src, size_t bytes) {
#if OSK_BIG_ENDIAN
    u16 *d = (u16 *)dst;
    const OskLeU16 *s = (const OskLeU16 *)src;
    for (size_t i = 0; i < bytes / 2; i++) d[i] = s[i].v;
#else
    memcpy(dst, src, bytes);
#endif
}
static inline void osk_le32_copy(void *dst, const void *src, size_t bytes) {
#if OSK_BIG_ENDIAN
    u32 *d = (u32 *)dst;
    const OskLeU32 *s = (const OskLeU32 *)src;
    for (size_t i = 0; i < bytes / 4; i++) d[i] = s[i].v;
#else
    memcpy(dst, src, bytes);
#endif
}
static inline void osk_le64_copy(void *dst, const void *src, size_t bytes) {
#if OSK_BIG_ENDIAN
    u64 *d = (u64 *)dst;
    const OskLeU64 *s = (const OskLeU64 *)src;
    for (size_t i = 0; i < bytes / 8; i++) d[i] = s[i].v;
#else
    memcpy(dst, src, bytes);
#endif
}
static inline u32 osk_le32_at(const void *payload, size_t offset) { /* the bits at a place, whatever is declared there */
    return ((const OskLeU32 *)(const void *)((const u8 *)payload + offset))->v;
}
/* a colour 0xAABBGGRR as the four bytes R, G, B, A in memory (for vertices and textures), and back */
static inline u32 osk_rgba_bytes(u32 c) {
#if OSK_BIG_ENDIAN
    return __builtin_bswap32(c);
#else
    return c;
#endif
}
static inline f32 osk_bits_f32(u32 bits) { /* a float that a u32 field carries */
    f32 f;
    memcpy(&f, &bits, 4);
    return f;
}

#if OSK_BIG_ENDIAN
/* a field of a file struct that its reader turns itself, all of it, after the read */
#define OSK_NATIVE_F32(name, n) struct __attribute__((scalar_storage_order("big-endian"))) { f32 name[n]; }
#define OSK_U2(a) ((const u32[2]){(a)[0], (a)[1]})
#define OSK_F3(a) ((const f32[3]){(a)[0], (a)[1], (a)[2]})
#define OSK_F4(a) ((const f32[4]){(a)[0], (a)[1], (a)[2], (a)[3]})
#define OSK_F12(a) \
    ((const f32[12]){(a)[0], (a)[1], (a)[2], (a)[3], (a)[4], (a)[5], (a)[6], (a)[7], (a)[8], (a)[9], (a)[10], (a)[11]})
#else
#define OSK_NATIVE_F32(name, n) f32 name[n]
#define OSK_U2(a) (a)
#define OSK_F3(a) (a)
#define OSK_F4(a) (a)
#define OSK_F12(a) (a)
#endif

#endif
