/* Android glue: path mapping, allocation shims for API 16, process exit, the window hand-over and the JNI entry points. */
#include "osk_android.h"
#undef fopen
#include "osk_native.h"

#include <android/log.h>
#include <android/native_window_jni.h>
#include <dirent.h>
#include <errno.h>
#include <jni.h>
#include <malloc.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "ouyaRim", __VA_ARGS__)

static char s_write_dir[256] = "/sdcard/ouyaRim/", s_pak_dir[256] = "/sdcard/ouyaRim/";
static int s_saves_usb; /* the saves lie next to the paks (the console's own storage is small) */

/* ---- API 16 has none of these ---- */
int posix_memalign(void **out, size_t align, size_t size) {
    void *p = memalign(align, size);
    if (!p) return ENOMEM;
    *out = p;
    return 0;
}
void *aligned_alloc(size_t align, size_t size) { return memalign(align, size); }
float log2f(float x) { return logf(x) * 1.44269504f; }

/* ---- paths ---- */
const char *osk_path_map(const char *path, int write, char *buf, size_t cap) {
    static const char k_root[] = "ux0:data/opensk";
    if (!path || strncmp(path, k_root, sizeof k_root - 1)) return path;
    const char *rel = path + sizeof k_root - 1;
    while (*rel == '/') rel++;
    if (s_saves_usb && !strncmp(rel, "saves", 5) && (!rel[5] || rel[5] == '/')) {
        snprintf(buf, cap, "%s%s", s_pak_dir, rel);
        return buf;
    }
    snprintf(buf, cap, "%s%s", s_write_dir, rel);
    if (write || access(buf, F_OK) == 0) return buf;
    snprintf(buf, cap, "%s%s", s_pak_dir, rel);
    return buf;
}

FILE *osk_android_fopen(const char *path, const char *mode) {
    char b[600];
    return fopen(osk_path_map(path, mode[0] != 'r' || strchr(mode, '+') != NULL, b, sizeof b), mode);
}

int osk_android_remove(const char *path) {
    char b[600];
    return remove(osk_path_map(path, 1, b, sizeof b));
}

void osk_log_flush(void);
void osk_android_exit(int code) {
    LOGI("exit %d", code);
    osk_log_flush();
    _exit(code); /* no destructors: the workers may still run */
}

/* ---- saves on the USB drive ---- */
static int copy_file(const char *from, const char *to) {
    static char b[32768];
    FILE *i = fopen(from, "rb"), *o = i ? fopen(to, "wb") : NULL;
    int ok = o != NULL;
    for (size_t n; ok && (n = fread(b, 1, sizeof b, i)) > 0;) ok = fwrite(b, 1, n, o) == n;
    if (i) ok = ok && !ferror(i), fclose(i);
    if (o) {
        ok = ok && fflush(o) == 0 && fsync(fileno(o)) == 0;
        ok = fclose(o) == 0 && ok;
    }
    return ok;
}
/* The first start takes the saves along, from "ouyaRim" when the data are in a folder of their own beside it, else from the console's
 * storage (they stay there too). Any trouble: they are used where they are. */
static void saves_to_usb(void) {
    char dir[300], tmp[300], from[300], a[600], b[600];
    if (!strcmp(s_write_dir, s_pak_dir)) return;
    snprintf(a, sizeof a, "%sscript.txt", s_write_dir);
    if (access(a, F_OK) == 0) { LOGI("saves: a test, they stay on the console"); return; } /* never among the player's */
    snprintf(dir, sizeof dir, "%ssaves", s_pak_dir);
    snprintf(tmp, sizeof tmp, "%ssaves_new", s_pak_dir);
    snprintf(from, sizeof from, "%ssaves", s_write_dir);
    if (access(dir, F_OK) != 0) {
        int n = 0;
        const char *last = strrchr(s_pak_dir, '/'), *name = last; /* (it ends with one) */
        while (name > s_pak_dir && name[-1] != '/') name--;
        snprintf(a, sizeof a, "%.*souyaRim/saves", (int)(name - s_pak_dir), s_pak_dir);
        if (!strncmp(name, "ouyaRim-", 8) && access(a, F_OK) == 0) snprintf(from, sizeof from, "%s", a);
        if (mkdir(tmp, 0775) != 0 && errno != EEXIST) { LOGI("saves: cannot write to %s", s_pak_dir); return; }
        DIR *d = opendir(from);
        for (struct dirent *e; d && (e = readdir(d));) {
            if (e->d_name[0] == '.') continue;
            snprintf(a, sizeof a, "%s/%s", from, e->d_name);
            snprintf(b, sizeof b, "%s/%s", tmp, e->d_name);
            if (!copy_file(a, b)) { LOGI("saves: copying %s failed", a); closedir(d); return; }
            n++;
        }
        if (d) closedir(d);
        if (rename(tmp, dir) != 0) return;
        LOGI("saves: %d files taken along to %s", n, dir);
    }
    snprintf(a, sizeof a, "%s/.probe", dir);
    FILE *f = fopen(a, "wb");
    if (!f) { LOGI("saves: %s is read-only", dir); return; }
    fclose(f);
    remove(a);
    s_saves_usb = 1;
    LOGI("saves: %s", dir);
}

/* ---- window ---- */
static pthread_mutex_t s_mx = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t s_cv = PTHREAD_COND_INITIALIZER;
static ANativeWindow *s_win;  /* owned reference, NULL while there is no surface */
static unsigned s_win_gen;
static int s_paused;

ANativeWindow *osk_android_window(unsigned *gen) { /* blocks until there is one; the caller releases it */
    pthread_mutex_lock(&s_mx);
    while (!s_win || s_paused) pthread_cond_wait(&s_cv, &s_mx);
    ANativeWindow *w = s_win;
    ANativeWindow_acquire(w);
    *gen = s_win_gen;
    pthread_mutex_unlock(&s_mx);
    return w;
}

int osk_android_window_ok(unsigned gen) {
    pthread_mutex_lock(&s_mx);
    const int ok = s_win && !s_paused && s_win_gen == gen;
    pthread_mutex_unlock(&s_mx);
    return ok;
}

/* ---- the film before the title (MainActivity.java): the game loads meanwhile, then waits here ---- */
static int s_intro;
void osk_android_intro_wait(void) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += 20; /* a player that never tells its end must not hold the game */
    pthread_mutex_lock(&s_mx);
    if (s_intro) LOGI("intro: loaded, waiting for its end");
    while (s_intro && pthread_cond_timedwait(&s_cv, &s_mx, &t) == 0) { }
    s_intro = 0;
    pthread_mutex_unlock(&s_mx);
}
JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativeIntro(JNIEnv *env, jclass cl, jboolean on) {
    (void)env; (void)cl;
    LOGI("intro: %s", on ? "on" : "over");
    pthread_mutex_lock(&s_mx);
    s_intro = on;
    pthread_cond_broadcast(&s_cv);
    pthread_mutex_unlock(&s_mx);
}

/* ---- game thread ---- */
int osk_android_main(void);
static void *game_thread(void *a) {
    (void)a;
    osk_android_exit(osk_android_main());
    return NULL;
}

static void copy_dir(JNIEnv *env, jstring s, char *out, size_t cap) {
    const char *c = (*env)->GetStringUTFChars(env, s, NULL);
    snprintf(out, cap, "%s/", c);
    (*env)->ReleaseStringUTFChars(env, s, c);
}

JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativeStart(JNIEnv *env, jclass cl, jstring wdir, jstring pdir) {
    static int started;
    (void)cl;
    if (started) return;
    started = 1;
    copy_dir(env, wdir, s_write_dir, sizeof s_write_dir);
    copy_dir(env, pdir, s_pak_dir, sizeof s_pak_dir);
    LOGI("write dir %s, pak dir %s", s_write_dir, s_pak_dir);
    saves_to_usb();
    pthread_attr_t at;
    pthread_t th;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 4u << 20);
    pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
    pthread_create(&th, &at, game_thread, NULL);
}

JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativeSurface(JNIEnv *env, jclass cl, jobject surface) {
    (void)cl;
    ANativeWindow *w = surface ? ANativeWindow_fromSurface(env, surface) : NULL;
    pthread_mutex_lock(&s_mx);
    ANativeWindow *old = s_win;
    s_win = w;
    s_win_gen++;
    pthread_cond_broadcast(&s_cv);
    pthread_mutex_unlock(&s_mx);
    if (old) ANativeWindow_release(old); /* the game thread holds its own reference while it still draws */
}

JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativePause(JNIEnv *env, jclass cl, jboolean paused) {
    (void)env; (void)cl;
    pthread_mutex_lock(&s_mx);
    s_paused = paused;
    pthread_cond_broadcast(&s_cv);
    pthread_mutex_unlock(&s_mx);
    osk_android_audio_pause(paused);
}

JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativeButton(JNIEnv *env, jclass cl, jint mask, jboolean down) {
    (void)env; (void)cl;
    osk_android_button((unsigned)mask, down);
}

JNIEXPORT void JNICALL Java_com_ast_ouyarim_MainActivity_nativeAxes(JNIEnv *env, jclass cl, jfloat lx, jfloat ly, jfloat rx, jfloat ry) {
    (void)env; (void)cl;
    osk_android_axes(lx, ly, rx, ry);
}
