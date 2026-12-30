/* Force-included in every engine file: the engine's Vita paths ("ux0:data/opensk/...") on Android.
 * Reads look in the writable folder first (settings, saves, test switches), then in the pak folder (USB drive);
 * writes always go to the writable folder. */
#ifndef OSK_ANDROID_H
#define OSK_ANDROID_H
#include <stddef.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
/* API 16 has neither (osk_android.c) */
int posix_memalign(void **out, size_t align, size_t size);
void *aligned_alloc(size_t align, size_t size);
const char *osk_path_map(const char *path, int write, char *buf, size_t cap);
FILE *osk_android_fopen(const char *path, const char *mode);
int osk_android_remove(const char *path);
void osk_android_exit(int code);
void osk_android_intro_wait(void);
#ifdef __cplusplus
}
#endif
#ifndef OSK_ANDROID_IMPL
#define fopen(p, m) osk_android_fopen(p, m)
#endif
#endif
