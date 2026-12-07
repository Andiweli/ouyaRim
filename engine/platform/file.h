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
/* Creates/truncates `path` and writes `size` bytes. */
OskResult osk_file_write_all(const char *path, const void *data, size_t size);

#endif
