/* engine/platform/vita/file_list_vita.c on a made-up memory card: which questions reach the system. */
#include "../engine/platform/vita/file_list_vita.c"

static int fails;
#define CHECK(x) ((x) ? (void)0 : (void)(fails++, printf("file_list_vita_test.c:%d: %s\n", __LINE__, #x)))

#define DIR "ux0:data/opensk/"
static struct { const char *name; SceOff size; int dir; } card[] = {{"log.txt", 10, 0}, {"meshes.osk", 5000, 0}, {"saves", 0, 1}, {"empty.txt", 0, 0}};
static u32 at, asked, opened;
static int sizes_lie, dread_fails, dopen_fails;

static int on_card(const char *path) {
    for (u32 i = 0; i < OSK_ARRAY_COUNT(card); i++)
        if (!strncmp(path, DIR, sizeof DIR - 1) && !strcmp(path + sizeof DIR - 1, card[i].name)) return (int)i;
    return -1;
}
static void stat_of(u32 i, SceIoStat *st) {
    memset(st, 0, sizeof *st);
    st->st_mode = card[i].dir ? SCE_S_IFDIR : SCE_S_IFREG;
    st->st_size = card[i].size;
}
SceUID sceIoDopen(const char *d) {
    at = 0;
    return dopen_fails || strcmp(d, "ux0:data/opensk") ? -1 : 7;
}
int sceIoDread(SceUID d, SceIoDirent *e) {
    CHECK(d == 7);
    if (dread_fails && at == 2) return -5;
    if (at == OSK_ARRAY_COUNT(card)) return 0;
    stat_of(at, &e->d_stat);
    if (sizes_lie) e->d_stat.st_size = 1;
    snprintf(e->d_name, sizeof e->d_name, "%s", card[at++].name);
    return 1;
}
SceUID sceKernelCreateMutex(const char *n, SceUInt a, int c, SceKernelMutexOptParam *o) { return (void)n, (void)a, (void)c, (void)o, 1; }
int sceKernelLockMutex(SceUID m, int n, unsigned int *t) { return (void)m, (void)n, (void)t, 0; }
int sceKernelUnlockMutex(SceUID m, int n) { return (void)m, (void)n, 0; }
int sceIoDclose(SceUID d) { return d == 7 ? 0 : -1; }
SceUID __real_sceIoOpen(const char *f, int flags, SceMode mode) {
    (void)mode;
    opened++;
    return flags & SCE_O_CREAT || on_card(f) >= 0 ? 3 : ENOENT_CODE;
}
int __real_sceIoGetstat(const char *f, SceIoStat *st) {
    const int i = on_card(f);
    asked++;
    if (i < 0) return ENOENT_CODE;
    stat_of((u32)i, st);
    return 0;
}
int __real_sceIoMkdir(const char *d, SceMode m) { return (void)d, (void)m, 0; }
int __real_sceIoRmdir(const char *p) { return (void)p, 0; }
int __real_sceIoRemove(const char *f) { return (void)f, 0; }
int __real_sceIoRename(const char *a, const char *b) { return (void)a, (void)b, 0; }

int main(void) {
    SceIoStat st;
    CHECK(__wrap_sceIoOpen(DIR "jobs.txt", SCE_O_RDONLY, 0) == ENOENT_CODE && opened == 1); /* no list yet */
    osk_file_list_begin(DIR);
    asked = opened = 0;
    CHECK(__wrap_sceIoOpen(DIR "jobs.txt", SCE_O_RDONLY, 0) == ENOENT_CODE);
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE);
    CHECK(__wrap_sceIoGetstat(DIR "meshes.osk", &st) == 0 && st.st_size == 5000 && SCE_S_ISREG(st.st_mode));
    CHECK(__wrap_sceIoGetstat(DIR "empty.txt", &st) == 0 && st.st_size == 0);
    CHECK(__wrap_sceIoGetstat(DIR "saves", &st) == 0 && SCE_S_ISDIR(st.st_mode));
    CHECK(!asked && !opened);
    CHECK(__wrap_sceIoOpen(DIR "meshes.osk", SCE_O_RDONLY, 0) == 3 && opened == 1);
    CHECK(__wrap_sceIoGetstat(DIR "saves/a.oss", &st) == ENOENT_CODE && asked == 1);
    CHECK(__wrap_sceIoOpen(DIR "run_done.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666) == 3);
    CHECK(__wrap_sceIoGetstat(DIR "run_done.txt", &st) == ENOENT_CODE && asked == 2);
    __wrap_sceIoRename(DIR "log.txt", DIR "log.old");
    __wrap_sceIoRemove(DIR "empty.txt");
    __wrap_sceIoMkdir(DIR "shots", 0777);
    __wrap_sceIoRmdir(DIR "saves");
    asked = 0;
    __wrap_sceIoGetstat(DIR "log.txt", &st), __wrap_sceIoGetstat(DIR "log.old", &st), __wrap_sceIoGetstat(DIR "empty.txt", &st);
    __wrap_sceIoGetstat(DIR "shots", &st), __wrap_sceIoGetstat(DIR "saves", &st);
    CHECK(asked == 5);
    CHECK(s_absent == 2 && s_there == 3);
    osk_file_list_end();
    osk_file_list_end();
    asked = 0;
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE && asked == 1);

    sizes_lie = 1; /* a folder that does not know its files' sizes: only what is not there */
    osk_file_list_begin(DIR);
    asked = 0;
    CHECK(__wrap_sceIoGetstat(DIR "meshes.osk", &st) == 0 && st.st_size == 5000 && asked == 1);
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE && asked == 1);
    osk_file_list_end();
    sizes_lie = 0;

    dread_fails = 1; /* half a list is none */
    osk_file_list_begin(DIR);
    asked = 0;
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE && asked == 1);
    dread_fails = 0, dopen_fails = 1;
    osk_file_list_begin(DIR);
    asked = 0;
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE && asked == 1);
    osk_file_list_end();
    dopen_fails = 0;
    osk_file_list_begin(DIR); /* and good again */
    asked = 0;
    CHECK(__wrap_sceIoGetstat(DIR "gfx_v3b.txt", &st) == ENOENT_CODE && !asked);
    osk_file_list_end();
    printf(fails ? "%d failed\n" : "ok\n", fails);
    return fails != 0;
}
