#include "platform/file_list.h"

#include <stdlib.h>
#include <string.h>

typedef struct Name {
    char *s;
    u32 hash;
    u32 changed;
} Name;

static struct {
    char folder[128]; /* as path_next gives it */
    u32 folder_len;
    Name *names;
    u32 count, cap;
    char *extra[32]; /* changed names that were not there when the folder was read */
    u32 extra_count;
    int broken; /* more changes than it keeps: every question goes to the system */
} L;

static char low(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; } /* the card's names do not tell case apart */

/* The path as the system reads it, a character at a time: "ux0:/data//opensk" is "ux0:data/opensk". */
static char path_next(const char **p, char before) {
    while (**p == '/' && (before == '/' || before == ':')) (*p)++;
    const char c = low(**p);
    if (c) (*p)++;
    return c;
}

/* What the path says after the folder, or NULL: another folder. */
static const char *behind(const char *path) {
    if (!L.folder_len || !path) return NULL;
    char c = 0;
    for (u32 i = 0; i < L.folder_len; i++)
        if ((c = path_next(&path, c)) != L.folder[i]) return NULL;
    while (*path == '/') path++;
    return *path ? path : NULL;
}

static u32 hash_of(const char *s) {
    u32 h = 2166136261u;
    for (; *s; s++) h = (h ^ (u8)low(*s)) * 16777619u;
    return h;
}

static int same(const char *a, const char *b) {
    while (*a && low(*a) == low(*b)) a++, b++;
    return !*a && !*b;
}

static Name *look(const char *name) {
    const u32 h = hash_of(name);
    for (u32 i = 0; i < L.count; i++)
        if (L.names[i].hash == h && same(L.names[i].s, name)) return &L.names[i];
    return NULL;
}

int osk_file_list_new(const char *folder) {
    osk_file_list_free();
    char c = 0;
    u32 n = 0;
    while (n < sizeof L.folder && (c = path_next(&folder, c))) L.folder[n++] = c;
    if (!n || n == sizeof L.folder || L.folder[n - 1] != '/') return 0;
    L.folder_len = n;
    return 1;
}

int osk_file_list_add(const char *name) {
    if (L.count == L.cap) {
        const u32 cap = L.cap ? L.cap * 2u : 256u;
        Name *m = (Name *)realloc(L.names, cap * sizeof *m);
        if (!m) return 0;
        L.names = m;
        L.cap = cap;
    }
    const size_t n = strlen(name) + 1u;
    char *s = (char *)malloc(n);
    if (!s) return 0;
    memcpy(s, name, n);
    L.names[L.count++] = (Name){s, hash_of(name), 0};
    return 1;
}

void osk_file_list_changed(const char *path) {
    const char *b = behind(path);
    if (!b) return;
    char name[256]; /* "saves/a.oss": the folder in the folder counts as changed too */
    const size_t len = strcspn(b, "/");
    if (len >= sizeof name || b[0] == '.') {
        L.broken = 1;
        return;
    }
    memcpy(name, b, len);
    name[len] = 0;
    Name *e = look(name);
    if (e) {
        e->changed = 1;
        return;
    }
    for (u32 i = 0; i < L.extra_count; i++)
        if (same(L.extra[i], name)) return;
    const size_t n = strlen(name) + 1u;
    char *s = L.extra_count < OSK_ARRAY_COUNT(L.extra) ? (char *)malloc(n) : NULL;
    if (!s) {
        L.broken = 1;
        return;
    }
    memcpy(s, name, n);
    L.extra[L.extra_count++] = s;
}

OskFileListIs osk_file_list_find(const char *path, u32 *index) {
    const char *name = L.broken ? NULL : behind(path);
    if (!name || strchr(name, '/') || !strcmp(name, ".") || !strcmp(name, "..")) return OSK_FILE_LIST_ASK;
    const Name *e = look(name);
    if (e) {
        if (e->changed) return OSK_FILE_LIST_ASK;
        if (index) *index = (u32)(e - L.names);
        return OSK_FILE_LIST_THERE;
    }
    for (u32 i = 0; i < L.extra_count; i++)
        if (same(L.extra[i], name)) return OSK_FILE_LIST_ASK;
    return OSK_FILE_LIST_ABSENT;
}

void osk_file_list_free(void) {
    for (u32 i = 0; i < L.count; i++) free(L.names[i].s);
    for (u32 i = 0; i < L.extra_count; i++) free(L.extra[i]);
    free(L.names);
    memset(&L, 0, sizeof L);
}
