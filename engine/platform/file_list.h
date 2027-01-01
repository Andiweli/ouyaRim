/* What is in one folder, read once.
 *
 * To look for a file that is not there, the Vita reads the folder from its first entry to its last: 46 ms each time with
 * the 200 files of ux0:data/opensk/ on a memory card (HARDWARE 2026-12-30). Start-up looks for some 130 such files (the
 * switches for tests and measurements, the optional paks) and asks for the size of 132 more: 9 of its 31 seconds.
 * While the list is on, those questions are answered from it. What is written, made, renamed or removed meanwhile goes to
 * the system as before, and so does every path outside the folder. */
#ifndef OSK_PLATFORM_FILE_LIST_H
#define OSK_PLATFORM_FILE_LIST_H

#include <osk/types.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The Vita's part (vita/file_list_vita.c; the linker leads sceIoOpen, sceIoGetstat and those that change a folder there:
 * engine/app/CMakeLists.txt). From the start of the program to the title. */
void osk_file_list_begin(const char *folder);
void osk_file_list_end(void);

/* ---- the list itself; the caller locks ---- */
typedef enum OskFileListIs {
    OSK_FILE_LIST_ASK = 0, /* not in this folder, or changed since: ask the system */
    OSK_FILE_LIST_ABSENT,
    OSK_FILE_LIST_THERE, /* `index` = its number, in the order of osk_file_list_add */
} OskFileListIs;

int osk_file_list_new(const char *folder); /* "ux0:data/opensk/"; 1 = ready to be filled */
int osk_file_list_add(const char *name);   /* 0 = no memory: the list is of no use */
void osk_file_list_changed(const char *path);
OskFileListIs osk_file_list_find(const char *path, u32 *index);
void osk_file_list_free(void);

#ifdef __cplusplus
}
#endif
#endif
