/* See ui_model.h. */
#include "ui/ui_model.h"

#include <math.h>
#include <string.h>

#include "asset/pak.h"
#include "asset/resource.h"
#include "core/math.h"
#include "fx/particles.h"
#include "inventory/inventory.h"
#include "ui/ui.h"
#include "ui/ui_data.h"
#include "ui/ui_swf.h"

/* Skyrim's own settings: fInventory3DItemPos?Wide, fInventory3DItemPosScaleWide, fMagic3DItemPos?Wide, fInventory3DBoundRadiusScale,
 * fInventory3DItemRotSpeed, and the one light of the item menus (position, colour, radius, dimmer). */
static const OskUiModelPlace k_item = {{-22, -500, 12}, 1.5f}, k_magic = {{22, -500, 6}, 1.75f};
#define BOUND_RADIUS 12.5f
#define TURN_SPEED 3.f
static const f32 k_light[3] = {100, -350, 100}, k_light_color[3] = {0.98f, 0.95f, 0.83f};
#define LIGHT_RADIUS 400.f
#define LIGHT_DIMMER 1.75f
/* Measured on Skyrim's pictures: the item camera's half height / distance, and the share of the settings' size an item has (arrows less). */
#define CAMERA_TAN (272.f / 3750.f)
#define SIZE 0.965f
#define SIZE_AMMO 0.72f

enum { SLOTS = 5, PARTS = 48, FACES = 8 };
#define PRIORITY 1e5f /* on screen, large */

static struct {
    struct { u64 key; OskResMesh res; u32 used; } slot[SLOTS]; /* the last few models */
    u32 clock;
    int alone; /* on black */
    const OskUiScene *scene;
    u32 form; /* shown; row is its INVM */
    OskRecInvm row;
    OskRecInvmFace face[FACES]; /* its submeshes that face the viewer */
    u32 faces;
    f32 turn[9], world[12], facing[FACES][12], time;
    OskFrameView view;
    OskDrawItem item[PARTS];
    OskDrawList list;
} M;

static void camera(OskFrameView *v, f32 half_tan) {
    const f32 n = 50, f = 2000, a = f / (n - f), b = n * f / (n - f), sy = 1.f / half_tan, sx = sy * (544.f / 960.f);
    memset(v, 0, sizeof *v);
    /* at the origin looking along -y, z up: right is -x */
    const f32 view[16] = {-1, 0, 0, 0, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 1};
    const f32 proj[16] = {sx, 0, 0, 0, 0, sy, 0, 0, 0, 0, a, b, 0, 0, -1, 0};
    const f32 vp[16] = {-sx, 0, 0, 0, 0, 0, sy, 0, 0, a, 0, b, 0, -1, 0, 0};
    memcpy(v->view, view, sizeof view);
    memcpy(v->proj, proj, sizeof proj);
    memcpy(v->view_proj, vp, sizeof vp);
    v->fov_y = 2.f * atanf(half_tan);
    v->z_near = n;
    v->z_far = f;
    v->interior = 1; /* no sky */
    v->time_of_day = 12;
}
void osk_ui_model_camera(OskFrameView *v) { camera(v, CAMERA_TAN); }

static void mul3(f32 o[9], const f32 a[9], const f32 b[9]) {
    f32 r[9];
    for (int i = 0; i < 9; i++) r[i] = a[i / 3 * 3] * b[i % 3] + a[i / 3 * 3 + 1] * b[i % 3 + 3] + a[i / 3 * 3 + 2] * b[i % 3 + 6];
    memcpy(o, r, sizeof r);
}
static void turn_about(f32 o[9], int axis, f32 a) {
    const f32 c = cosf(a), s = sinf(a);
    const int j = (axis + 1) % 3, k = (axis + 2) % 3;
    memset(o, 0, 9 * sizeof *o);
    o[axis * 4] = 1;
    o[j * 4] = o[k * 4] = c;
    o[j * 3 + k] = -s;
    o[k * 3 + j] = s;
}

void osk_ui_model_matrix(const OskRecInvm *m, const OskUiModelPlace *p, const f32 turn[9], f32 out[12]) {
    f32 r[9], t[9];
    turn_about(r, 0, (f32)m->rot[0] * -0.001f);
    turn_about(t, 1, (f32)m->rot[1] * -0.001f);
    mul3(r, r, t);
    turn_about(t, 2, (f32)m->rot[2] * -0.001f);
    mul3(r, r, t);
    mul3(r, turn, r);
    const f32 s = p->scale * (m->zoom > 0 ? m->zoom : 1) * BOUND_RADIUS / (m->sphere[3] > 0.01f ? m->sphere[3] : 1);
    for (int i = 0; i < 3; i++) {
        f32 *o = out + i * 4;
        for (int k = 0; k < 3; k++) o[k] = r[i * 3 + k] * s;
        o[3] = p->pos[i] - (o[0] * m->sphere[0] + o[1] * m->sphere[1] + o[2] * m->sphere[2]);
    }
}

void osk_ui_model_face(const OskRecInvmFace *f, const f32 world[12], f32 out[12]) {
    f32 at[3], s = 0;
    for (int i = 0; i < 3; i++) at[i] = -(f->inv[i] * f->inv[3] + f->inv[4 + i] * f->inv[7] + f->inv[8 + i] * f->inv[11]), s += world[i * 4] * world[i * 4];
    s = sqrtf(s);
    for (int k = 0; k < 4; k++) out[k] = -s * f->inv[k], out[8 + k] = s * f->inv[4 + k], out[4 + k] = s * f->inv[8 + k];
    for (int i = 0; i < 3; i++) out[i * 4 + 3] += world[i * 4] * at[0] + world[i * 4 + 1] * at[1] + world[i * 4 + 2] * at[2] + world[i * 4 + 3];
}

/* The title's logo and fog, for a camera at the origin looking along -y: Skyrim's stands at (-50, 600, 80) and looks at
 * (-50, 0, 0), as its settings say; here the world is turned half around. Its field of view as in the loading screens; the
 * logo's distance is measured on its pictures. */
static OskUiScene s_title = {1, 0, 0.2f, {-1, 0, 0, 50, 0, -1, 0, -245, 0, 0, 1, 2.6f}, {-1, 0, 0, 50, 0, -0.9912f, 0.1322f, -605.3f, 0, 0.1322f, 0.9912f, 0}};
#define FOG_RUNS 10.f /* seconds it has been there when the title comes up */
#define FOG_ALPHA 0.35f
/* fUIPlayerSceneLight, and its second light from behind */
static const f32 k_scene_sun[3] = {-0.6155f, 0.6155f, 0.4924f}, k_scene_sun_color[3] = {0.96f * 1.6f, 0.96f * 1.6f, 0.82f * 1.6f};
static const f32 k_scene_back[8] = {160, -96, 160, 1024, 0.7f * 3, 0.81f * 3, 0.8f * 3, 1};

static void scene_light(OskFrameView *v, const f32 world[12]) {
    memcpy(v->sun_dir, k_scene_sun, sizeof k_scene_sun);
    memcpy(v->sun_color, k_scene_sun_color, sizeof k_scene_sun_color);
    memcpy(v->point_lights[0], k_scene_back, sizeof k_scene_back);
    for (int i = 0; i < 3; i++) v->point_lights[0][i] += world[i * 4 + 3]; /* it stands by the model */
    v->point_light_count = 1;
    for (int i = 0; i < 3; i++) v->grade[i][i] = 1;
    v->env_valid = 1;
    v->fog_power = 1;
}

/* The item light, as the one sun of a small scene, and the ambient light of the place the player is in. */
static void light(OskFrameView *v, const OskFrameView *game, const f32 at[3]) {
    f32 d[3], len = 0;
    for (int i = 0; i < 3; i++) d[i] = k_light[i] - at[i], len += d[i] * d[i];
    len = sqrtf(len);
    const f32 q = len / LIGHT_RADIUS, power = q < 1 ? (1 - q * q) * LIGHT_DIMMER : 0;
    for (int i = 0; i < 3; i++) {
        v->sun_dir[i] = d[i] / len;
        v->sun_color[i] = k_light_color[i] * power;
        v->ambient_color[i] = game->ambient_color[i];
        v->grade[i][i] = 1;
    }
    v->env_valid = game->env_valid;
    memcpy(v->ambient_matrix, game->ambient_matrix, sizeof v->ambient_matrix);
    v->fog_power = 1; /* fog_max 0: none */
}

static OskResMesh hold(u64 key) {
    u32 at = 0;
    for (u32 i = 0; i < SLOTS; i++) {
        if (M.slot[i].key == key) {
            M.slot[i].used = M.clock;
            return M.slot[i].res;
        }
        if (M.slot[i].used < M.slot[at].used) at = i;
    }
    if (!osk_assets_find(key, NULL)) return 0;
    if (M.slot[at].res) osk_res_release(M.slot[at].res);
    M.slot[at].used = M.clock;
    M.slot[at].res = osk_res_mesh_acquire(key, PRIORITY);
    M.slot[at].key = M.slot[at].res ? key : 0; /* refused (over budget): ask again next time, never cache a 0 */
    return M.slot[at].res;
}
static int holding(void) {
    for (u32 i = 0; i < SLOTS; i++)
        if (M.slot[i].res) return 1;
    return 0;
}
static void let_go(void) {
    for (u32 i = 0; i < SLOTS; i++)
        if (M.slot[i].res) osk_res_release(M.slot[i].res);
    memset(M.slot, 0, sizeof M.slot);
    M.form = 0;
}

static void push(OskGpuMesh g, const OskResSubmeshInfo *s) {
    if (M.list.count >= PARTS) return;
    OskDrawItem *it = &M.list.items[M.list.count++];
    const int blend = s->pass == OSK_PASS_TRANSLUCENT;
    memset(it, 0, sizeof *it);
    it->sort_key = (u64)(s->pass & 0xFu) << OSK_SORT_PASS_SHIFT;
    if (!blend) it->sort_key |= (u64)(s->shader & 0x3Fu) << OSK_SORT_SHADER_SHIFT | (u64)(s->material_sort & 0x3FFFFFFFu) << OSK_SORT_MATERIAL_SHIFT;
    it->mesh = g;
    it->submesh = s->submesh;
    it->pass = s->pass;
    it->world = M.world;
    for (u32 i = 0; i < M.faces; i++)
        if (M.face[i].submesh == s->submesh) it->world = M.facing[i];
}

static const OskResSubmeshInfo *drawable(OskResMesh res, OskGpuMesh *g, u32 *n) {
    const OskResSubmeshInfo *subs = NULL;
    osk_res_touch(res, PRIORITY);
    return (*g = osk_res_mesh_draw_info(res, &subs, n, NULL)) ? subs : NULL;
}

static void scene(const OskUiScene *c, f32 dt) {
    const OskResMesh res = c->model ? hold(c->model) : 0;
    OskGpuMesh g;
    u32 n;
    const OskResSubmeshInfo *subs = res ? drawable(res, &g, &n) : NULL;
    M.form = 1;
    M.faces = 0;
    if (!c->shown) return;
    camera(&M.view, c->half_tan);
    M.view.time_seconds = M.time;
    scene_light(&M.view, c->world);
    memcpy(M.world, c->world, sizeof M.world);
    for (u32 k = 0; subs && k < n; k++) push(g, &subs[k]);
    if (subs || !c->model) osk_particles_menu_frame(osk_path_key("meshes/interface/intmenufogparticles.nif"), c->fog, FOG_RUNS, FOG_ALPHA, dt, &M.view, &M.list);
}
void osk_ui_model_scene(const OskUiScene *c) { M.scene = c; }
void osk_ui_model_shutdown(void) {
    let_go();
    M.scene = NULL;
    M.alone = 0;
}

/* ---- the lock being picked: the lock, what turns in it with the shiv (one model, shape by shape), and the pick. Where they
 * stand when they are in is the end of the models' own "Intro" movements; looked at along +y, x to the right, z up. ---- */
#define LOCK_TAN 0.1137f
#define LOCK_DIST 850.f
static const f32 k_lock_at[3] = {0.3f, 0, -3.5f}; /* what the middle of the screen looks at */
static const f32 k_hole[3] = {14.52f, 0, 1.48f}; /* it turns about this */

typedef struct Pose { f32 q[4], t[3]; } Pose; /* w x y z */
static void pose(const Pose *p, f32 o[12]) {
    const f32 w = p->q[0], x = p->q[1], y = p->q[2], z = p->q[3], n = 2.f / (w * w + x * x + y * y + z * z);
    const f32 r[12] = {1 - n * (y * y + z * z), n * (x * y - w * z), n * (x * z + w * y), p->t[0], n * (x * y + w * z), 1 - n * (x * x + z * z),
                       n * (y * z - w * x), p->t[1], n * (x * z - w * y), n * (y * z + w * x), 1 - n * (x * x + y * y), p->t[2]};
    memcpy(o, r, sizeof r);
}
static void mul34(f32 o[12], const f32 a[12], const f32 b[12]) {
    f32 r[12];
    for (int i = 0; i < 3; i++)
        for (int k = 0; k < 4; k++) r[i * 4 + k] = a[i * 4] * b[k] + a[i * 4 + 1] * b[4 + k] + a[i * 4 + 2] * b[8 + k] + (k == 3 ? a[i * 4 + 3] : 0);
    memcpy(o, r, sizeof r);
}
static void inv34(f32 o[12], const f32 a[12]) {
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) o[i * 4 + k] = a[k * 4 + i];
        o[i * 4 + 3] = -(a[i] * a[3] + a[4 + i] * a[7] + a[8 + i] * a[11]);
    }
}
static void between(Pose *o, const Pose *a, const Pose *b, f32 t) {
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    t = 1 - (1 - t) * (1 - t);
    for (int i = 0; i < 4; i++) o->q[i] = a->q[i] + (b->q[i] - a->q[i]) * t;
    for (int i = 0; i < 3; i++) o->t[i] = a->t[i] + (b->t[i] - a->t[i]) * t;
}
/* from where a node of the model stands in its file to `to`, turned about y by `a` around (x, z), then in front of the camera */
static void placed(f32 o[12], const Pose *from, const Pose *to, f32 a, const f32 about[3]) {
    const f32 c = cosf(a), s = sinf(a);
    const f32 front[12] = {-1, 0, 0, k_lock_at[0], 0, -1, 0, k_lock_at[1] - LOCK_DIST, 0, 0, 1, -k_lock_at[2]};
    const f32 turn[12] = {c, 0, s, about[0] - c * about[0] - s * about[2], 0, 1, 0, 0, -s, 0, c, about[2] + s * about[0] - c * about[2]};
    f32 m[12], n[12];
    pose(from, m);
    inv34(n, m);
    pose(to, m);
    mul34(m, m, n);
    mul34(m, turn, m);
    mul34(o, front, m);
}
static void lock_scene(const OskFrameView *game) {
    static const Pose rest = {{1, 0, 0, 0}, {0, -4.98f, 0}}, in = {{1, 0, 0, 0}, {0, -18.79f, 0}};
    static const Pose shiv_rest = {{0.697f, -0.104f, 0.680f, 0.201f}, {56.98f, -74.38f, -74.38f}}, shiv_in = {{0.672f, -0.033f, 0.687f, 0.273f}, {14.58f, -17.55f, -5.15f}};
    static const Pose pick_rest = {{0.874f, -0.457f, 0.113f, -0.122f}, {-0.23f, -36.82f, 83.85f}}, pick_in = {{0.707f, -0.707f, 0, 0}, {14.52f, -15.99f, 7.36f}};
    static f32 lock[12], tumbler[12], shiv[12], pick[12];
    OskUiLockPose p;
    Pose a;
    osk_ui_lock_pose(&p);
    const f32 rad = 0.0174533f, tremble = p.strain > 0 ? sinf(M.time * 70.f) * 1.5f * rad : 0, turned = p.turn * 90.f * rad + tremble * 0.5f;
    camera(&M.view, LOCK_TAN);
    M.view.time_seconds = M.time;
    static const f32 at[3] = {0, -620, 0};
    light(&M.view, game, at);
    between(&a, &rest, &in, 1);
    placed(lock, &rest, &a, 0, k_hole);
    placed(tumbler, &rest, &a, turned, k_hole);
    placed(shiv, &shiv_rest, &shiv_in, turned, k_hole);
    between(&a, &pick_rest, &pick_in, p.intro);
    placed(pick, &pick_rest, &a, p.pick * rad + tremble, pick_in.t);
    const struct { const char *model; const f32 *m[3]; u32 parts; } k[2] = {
        {"meshes/interface/lockpicking/lockpickshiv01.nif", {tumbler, lock, shiv}, 6},
        {"meshes/interface/lockpicking/lockpick01.nif", {pick, pick, pick}, 6},
    };
    for (u32 i = 0; i < 2 - (p.broken > 0); i++) {
        OskGpuMesh g;
        u32 n;
        const OskResMesh res = hold(osk_path_key(k[i].model));
        const OskResSubmeshInfo *subs = res ? drawable(res, &g, &n) : NULL;
        for (u32 j = 0; subs && j < n; j++) {
            const u32 was = M.list.count;
            push(g, &subs[j]);
            if (M.list.count > was) M.list.items[was].world = k[i].m[subs[j].submesh / 2 < 3 ? subs[j].submesh / 2 : 2];
        }
    }
}

/* ---- the book being read: it lies open, x to the right, y up the page, z to the reader, leaning back a little. Where and how
 * is fitted to Skyrim's pictures. ---- */
#define BOOK_DIST 276.6f
#define NOTE_DIST 229.f
#define BOOK_TAN (272.f / 5270.f)
#define BOOK_LEAN -0.4177f
#define BOOK_COMES 0.25f /* seconds */
static struct { OskUiBookPose pose; int shown; } K;
static void book_scene(const OskFrameView *game) {
    OskGpuMesh g;
    u32 n;
    osk_ui_book_pose(&K.pose);
    const OskResMesh res = K.pose.model ? hold(K.pose.model) : 0;
    const OskResSubmeshInfo *subs = res ? drawable(res, &g, &n) : NULL;
    K.shown = subs != NULL;
    const f32 left = K.pose.opened < BOOK_COMES ? 1 - K.pose.opened / BOOK_COMES : 0;
    const f32 c = cosf(BOOK_LEAN), s = sinf(BOOK_LEAN), x = K.pose.note ? 0 : 8.646f, up = (K.pose.note ? 1.13f : 1.5f) - 30 * left * left;
    const f32 turned = K.pose.note ? -1 : 1; /* a note lies the other way round */
    const f32 world[12] = {-turned, 0, 0, -x, 0, s * turned, c, K.pose.note ? -NOTE_DIST : -BOOK_DIST, 0, c * turned, -s, up};
    static const f32 at[3] = {0, -655, 0};
    camera(&M.view, BOOK_TAN);
    M.view.time_seconds = M.time;
    light(&M.view, game, at);
    memcpy(M.world, world, sizeof world);
    for (u32 k = 0; subs && k < n; k++) push(g, &subs[k]);
}
int osk_ui_book_shown(void) { return K.shown; }
void osk_ui_book_point(int right, f32 u, f32 v, f32 *x, f32 *y) {
    f32 p[3], w[3];
    const f32 top = K.pose.journal ? 12.15f : 10.88f, high = K.pose.journal ? 24.6f : 22.02f;
    p[1] = top - v * high;
    if (K.pose.note) p[0] = 8.41f - u * 16.82f, p[1] = -11.06f + v * 22.11f, p[2] = 0.3f;
    else if (right) p[0] = -8.95f + u * 16.67f, p[2] = 1.2f;
    else if (u < 0.893f) p[0] = -24.64f + u / 0.893f * 14.57f, p[2] = -0.48f + u / 0.893f * 2.98f;
    else p[0] = -10.07f + (u - 0.893f) / 0.107f * 1.02f, p[2] = 2.5f - (u - 0.893f) / 0.107f * 0.67f;
    for (int i = 0; i < 3; i++) w[i] = M.world[i * 4] * p[0] + M.world[i * 4 + 1] * p[1] + M.world[i * 4 + 2] * p[2] + M.world[i * 4 + 3];
    const f32 k = 272.f / BOOK_TAN / (w[1] < -1 ? -w[1] : 1);
    *x = 480.f - w[0] * k;
    *y = 272.f - w[2] * k;
}

void osk_ui_model_tick(const OskInput *in, const OskFrameView *game, f32 dt) {
    const OskUiScreen s = osk_ui_screen();
    const int magic = s == OSK_UI_MAGIC;
    const OskUiScene *c = s == OSK_UI_NONE ? M.scene : osk_ui_over_world() ? NULL : &s_title;
    M.list.items = M.item;
    M.list.count = 0;
    M.list.capacity = PARTS;
    M.alone = c && c->shown;
    if (s != OSK_UI_INVENTORY && s != OSK_UI_CONTAINER && s != OSK_UI_BARTER && s != OSK_UI_CRAFT && s != OSK_UI_LOCK && s != OSK_UI_BOOK && !magic && !c) {
        if (M.form || holding()) { /* any slot: slot 0 may be empty while older models are still held */
            let_go();
            osk_particles_menu_frame(0, NULL, 0, 1, 0, NULL, &M.list);
        }
        return;
    }
    M.clock++;
    M.time += dt;
    if (c) {
        if (c == &s_title) s_title.model = osk_path_key("meshes/interface/logo/logo.nif");
        scene(c, dt);
        return;
    }
    K.shown = 0;
    if (s == OSK_UI_LOCK || s == OSK_UI_BOOK) {
        M.form = 1;
        M.faces = 0;
        s == OSK_UI_LOCK ? lock_scene(game) : book_scene(game);
        return;
    }
    const u32 form = osk_ui_swf_item();
    if (form != M.form) {
        M.form = form;
        ui_row("INVM", form, &M.row, sizeof M.row);
        M.faces = osk_rec_lookup_list(ui_tab("INVM"), M.row.face, sizeof M.face[0] / 4, &M.face[0].submesh, FACES);
        if (magic) memset(M.row.sphere, 0, sizeof M.row.sphere), M.row.sphere[3] = BOUND_RADIUS; /* a sign keeps its own size, about its origin */
        memset(M.turn, 0, sizeof M.turn);
        M.turn[0] = M.turn[4] = M.turn[8] = 1;
    }
    const OskResMesh res = form && M.row.model_key ? hold(M.row.model_key) : 0;
    if (!res || !osk_res_mesh_gpu(res)) osk_particles_menu_frame(0, NULL, 0, 1, 0, NULL, &M.list);
    if (!res) return;
    f32 t[9];
    if (in && in->rx != 0) turn_about(t, 2, in->rx * TURN_SPEED * dt), mul3(M.turn, t, M.turn);
    if (in && in->ry != 0) turn_about(t, 0, in->ry * -TURN_SPEED * dt), mul3(M.turn, t, M.turn);
    OskGpuMesh g;
    u32 n;
    const OskResSubmeshInfo *subs = drawable(res, &g, &n);
    if (!subs) return;
    OskUiModelPlace p = magic ? k_magic : k_item;
    OskItemInfo info;
    if (!magic) p.scale *= SIZE;
    if (!magic && osk_items_get(form, &info) && info.kind == OSK_ITEM_AMMO) p.scale *= SIZE_AMMO;
    osk_ui_model_camera(&M.view);
    M.view.time_seconds = M.time;
    light(&M.view, game, p.pos);
    osk_ui_model_matrix(&M.row, &p, M.turn, M.world);
    for (u32 i = 0; i < M.faces; i++) osk_ui_model_face(&M.face[i], M.world, M.facing[i]);
    for (u32 k = 0; k < n; k++)
        if (subs[k].submesh >= 32 || !(M.row.hide >> subs[k].submesh & 1)) push(g, &subs[k]);
    osk_particles_menu_frame(M.row.model_key, M.world, 0, 1, dt, &M.view, &M.list);
}

int osk_ui_model_alone(void) { return M.alone && M.list.count > 0; }

int osk_ui_model_draws(const OskFrameView **view, OskDrawList **list) {
    *view = &M.view;
    *list = &M.list;
    return M.list.count > 0;
}
