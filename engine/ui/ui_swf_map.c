/* The map: Skyrim's own map movie (bottom bar, markers) over the 3D map, which the app draws from the camera here
 * (osk_ui_map_view). The cursor is the middle of the screen. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "quest/quest.h"
#include "ui/ui_internal.h"
#include "ui/ui_swf_int.h"

#define W ui_swf
#define RAD 0.017453293f
#define MAX_PINS 480
#define MAX_QUEST 16
/* the original's [MapMenu] settings */
#define MIN_PITCH (15.f * RAD)
#define MAX_PITCH (75.f * RAD)
#define YAW_RANGE (40.f * RAD)
#define MIN_PAN 60000.f
#define MAX_PAN 75000.f
#define LOOK_SPEED 1.5f
#define SELECT_DIST 0.003f /* squared, in screens */
/* Tamriel's map data (WRLD MNAM); where the camera starts is measured on the original */
#define MIN_HEIGHT 50000.f
#define MAX_HEIGHT 80000.f
#define START_HEIGHT 60000.f
#define START_PITCH (52.7f * RAD)
#define ZOOM_SPEED 30000.f
static const f32 k_bounds[4] = {-30.f * 4096.f, -40.f * 4096.f, 40.f * 4096.f, 15.f * 4096.f};
/* the movie's marker types past the places' own */
enum { ICON_QUEST = 62, ICON_QUEST_DOOR = 63, ICON_YOU = 66 };

typedef struct Pin {
    f32 pos[3];
    s32 place; /* index into osk_ui_map_markers, -1 */
    s8 quest;  /* index into C.quest_text, -1 */
    u8 known;  /* can be travelled to */
    SwfVal clip;
} Pin;

static struct {
    f32 eye[3], yaw, down; /* down: angle below the horizon */
    Pin pin[MAX_PINS];
    u32 n;
    char quest_text[MAX_QUEST][160];
    int created, selected;
    f32 w, h, x0, y0; /* the movie's marker area */
    int travel;       /* marker to travel to, -1 */
    int look;
    f32 look_at[2];
} C;

void ui_map_look_at(const f32 pos[3]) {
    C.look = 1;
    C.look_at[0] = pos[0];
    C.look_at[1] = pos[1];
}

int osk_ui_map_view(OskUiMapView *v) {
    if (osk_ui_screen() != OSK_UI_MAP || W.menu != &swf_menu_map || !W.p) return 0;
    memcpy(v->eye, C.eye, sizeof v->eye);
    v->yaw = C.yaw;
    v->pitch = -C.down;
    v->world = ui_map_world();
    return 1;
}

static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

static void look_at(const f32 p[3]) {
    const f32 back = (C.eye[2] - p[2]) / tanf(C.down);
    C.eye[0] = clampf(p[0] - sinf(C.yaw) * back, k_bounds[0], k_bounds[2]);
    C.eye[1] = clampf(p[1] - cosf(C.yaw) * back, k_bounds[1], k_bounds[3]);
}

/* world -> 0..1 across and down the screen; 0 = behind the camera */
static int project(const f32 p[3], f32 *x, f32 *y) {
    const f32 ty = tanf(32.5f * RAD) * 0.75f, tx = ty * (f32)UI_SCREEN_W / (f32)UI_SCREEN_H; /* as osk_camera_frame_view */
    const f32 dx = p[0] - C.eye[0], dy = p[1] - C.eye[1], dz = p[2] - C.eye[2];
    const f32 sy = sinf(C.yaw), cy = cosf(C.yaw), sd = sinf(C.down), cd = cosf(C.down);
    const f32 along = dx * sy + dy * cy, z = along * cd - dz * sd;
    if (z < 1000.f) return 0;
    *x = 0.5f + 0.5f * (dx * cy - dy * sy) / (z * tx);
    *y = 0.5f - 0.5f * (along * sd + dz * cd) / (z * ty);
    return 1;
}

static Pin *add_pin(SwfVal data, const f32 pos[3], int icon, int known) {
    if (C.n >= MAX_PINS) return NULL;
    Pin *p = &C.pin[C.n++];
    memset(p, 0, sizeof *p);
    memcpy(p->pos, pos, sizeof p->pos);
    p->place = p->quest = -1;
    p->known = (u8)known;
    swf_push(W.p, data, swfm_str(""));
    swf_push(W.p, data, swf_num(icon));
    swf_push(W.p, data, swf_bool(!known));
    return p;
}

static void pins(void) {
    SwfVal data = swf_array(W.p);
    const OskUiMarker *m;
    const u32 nm = osk_ui_map_markers(&m);
    Pin *p;
    C.n = 0;
    for (u32 i = 0; i < nm; i++) {
        u32 flags = 0;
        const int type = ui_map_marker(m[i].ref, &flags);
        /* flag bit 0: on the map from the start, as a place only heard of */
        if (!ui_map_covers(m[i].world) || type <= 0 || (!m[i].discovered && !(flags & 1u) && !ui_map_all())) continue;
        if ((p = add_pin(data, m[i].pos, type, m[i].discovered))) p->place = (s32)i;
    }
    OskQuestTarget t[MAX_QUEST];
    const u32 nt = W.ctx->quests ? osk_quest_active_targets(W.ctx->quests, t, MAX_QUEST) : 0;
    for (u32 i = 0; i < nt; i++) {
        if (t[i].cell || !ui_map_covers(t[i].world) || !(p = add_pin(data, t[i].pos, t[i].door ? ICON_QUEST_DOOR : ICON_QUEST, 1))) continue;
        p->quest = (s8)i;
        osk_quest_objective_text(W.ctx->quests, t[i].quest, t[i].objective, C.quest_text[i], sizeof C.quest_text[i]);
    }
    if (ui_map_covers(W.ctx->map_world)) add_pin(data, W.ctx->map_pos, ICON_YOU, 1);
    SwfVal map = swf_path(W.p, "WorldMap"), n = swf_num(C.n);
    swf_set(W.p, map, "MarkerData", data);
    swfm_setn(map, "PlayerLocationMarkerType", ICON_YOU);
    swfm_call("WorldMap.SetNumMarkers", 1, &n);
    C.created = 0;
    C.selected = -1;
}

static void map_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, v;
    char date[96];
    swfm_call("SetPlatform", 2, plat);
    swfm_date(date, sizeof date, W.ctx->hour, W.ctx->day);
    v = swfm_str(date);
    swf_delegate(W.p, "SetDateString", 1, &v);
    C.yaw = 0;
    C.down = START_PITCH;
    C.eye[2] = START_HEIGHT;
    C.travel = -1;
    f32 at[3];
    memcpy(at, W.ctx->map_pos, sizeof at);
    if (C.look) memcpy(at, C.look_at, sizeof C.look_at);
    C.look = 0;
    look_at(at);
    pins();
    C.w = (f32)swfm_getn("WorldMap.MapWidth");
    C.h = (f32)swfm_getn("WorldMap.MapHeight");
    C.x0 = (f32)swfm_getn("WorldMap.MarkerContainer._x");
    C.y0 = (f32)swfm_getn("WorldMap.MarkerContainer._y");
}

static void move(f32 dt) {
    f32 x = W.in->lx, y = -W.in->ly;
    if (W.in->buttons & OSK_BTN_LEFT) x = -1.f;
    if (W.in->buttons & OSK_BTN_RIGHT) x = 1.f;
    if (W.in->buttons & OSK_BTN_UP) y = 1.f;
    if (W.in->buttons & OSK_BTN_DOWN) y = -1.f;
    C.yaw = clampf(C.yaw + W.in->rx * LOOK_SPEED * dt, -YAW_RANGE, YAW_RANGE);
    C.down = clampf(C.down + W.in->ry * LOOK_SPEED * dt, MIN_PITCH, MAX_PITCH);
    const f32 sy = sinf(C.yaw), cy = cosf(C.yaw);
    const int zoom = ((W.in->buttons & OSK_BTN_L) != 0) - ((W.in->buttons & OSK_BTN_R) != 0);
    const f32 h = clampf(C.eye[2] + (f32)zoom * ZOOM_SPEED * dt, MIN_HEIGHT, MAX_HEIGHT), back = (h - C.eye[2]) / tanf(C.down);
    const f32 pan = (MIN_PAN + (MAX_PAN - MIN_PAN) * (h - MIN_HEIGHT) / (MAX_HEIGHT - MIN_HEIGHT)) * dt;
    C.eye[2] = h;
    C.eye[0] = clampf(C.eye[0] + (x * cy + y * sy) * pan - sy * back, k_bounds[0], k_bounds[2]);
    C.eye[1] = clampf(C.eye[1] + (y * cy - x * sy) * pan - cy * back, k_bounds[1], k_bounds[3]);
}

static const char *pin_name(const Pin *p) {
    const OskUiMarker *m;
    osk_ui_map_markers(&m);
    return p->place >= 0 ? m[p->place].name : p->quest >= 0 ? C.quest_text[p->quest] : "Current Location";
}

static void select_pin(int i) {
    if (i == C.selected) return;
    C.selected = i;
    SwfVal v = swf_num(i);
    swf_delegate(W.p, "SetSelectedMarker", 1, &v);
    if (i < 0) return;
    SwfVal a[2] = {swfm_str(pin_name(&C.pin[i])), swf_array(W.p)};
    swfm_call("WorldMap.MarkerDescriptionObj.SetDescription", 2, a);
}

static void show_pins(void) {
    int best = -1;
    f32 best_d = SELECT_DIST;
    for (u32 i = 0; i < C.n; i++) {
        Pin *p = &C.pin[i];
        f32 x, y;
        const int on = W.ctx->map_shown && project(p->pos, &x, &y) && x > -0.03f && x < 1.03f && y > -0.03f && y < 1.03f;
        swf_set(W.p, p->clip, "_visible", swf_bool(on));
        if (!on) continue;
        swf_set(W.p, p->clip, "_x", swf_num(x * C.w));
        swf_set(W.p, p->clip, "_y", swf_num(y * C.h));
        if (p->place < 0 && p->quest < 0) swf_set(W.p, p->clip, "_rotation", swf_num((W.ctx->map_heading - C.yaw) / RAD));
        const f32 d = (x - .5f) * (x - .5f) + (y - .5f) * (y - .5f);
        if (d < best_d) best_d = d, best = (int)i;
    }
    select_pin(best);
    if (best < 0) return;
    f32 x, y;
    project(C.pin[best].pos, &x, &y);
    SwfVal text = swf_path(W.p, "WorldMap.MarkerDescriptionHolder");
    swf_set(W.p, text, "_x", swf_num(x * C.w + C.x0));
    swf_set(W.p, text, "_y", swf_num(y * C.h + C.y0));
}

static void map_tick(f32 dt) {
    if (C.travel >= 0) {
        W.out->ev.action = OSK_UI_ACT_FAST_TRAVEL;
        W.out->ev.slot = C.travel;
        swfm_go(OSK_UI_NONE);
        return;
    }
    if (W.ctx->map_shown) move(dt);
    if (!C.created) {
        for (int i = 0; i < 3; i++) swfm_call("WorldMap.CreateMarkers", 0, NULL); /* ten each */
        if (swf_tonum(W.p, swf_path(W.p, "WorldMap.NextCreateIndex")) >= 0) return;
        C.created = 1;
        SwfVal all = swf_path(W.p, "WorldMap.Markers");
        for (u32 i = 0; i < C.n; i++) {
            char k[8];
            snprintf(k, sizeof k, "%u", (unsigned)i);
            C.pin[i].clip = swf_get(W.p, all, k);
        }
    }
    show_pins();
}

static void travel_answer(void *user, int button) {
    if (button == 0) C.travel = (int)(intptr_t)user;
}
static void map_click(const Pin *p) {
    static const char *const yes_no[] = {"Yes", "No"};
    char text[96];
    if (p->place < 0 || !p->known) return;
    if (W.ctx->no_travel) {
        osk_ui_notice(W.ctx->no_travel);
        return;
    }
    snprintf(text, sizeof text, "Fast travel to %s?", pin_name(p));
    osk_ui_box(text, yes_no, 2, travel_answer, (void *)(intptr_t)p->place);
}

static void map_request(const char *n, SwfVal id, int argc, const SwfVal *argv) {
    (void)id;
    if (!strcmp(n, "MarkerClick") && argc > 0) {
        const double i = swf_tonum(W.p, argv[0]);
        if (i >= 0 && i < C.n) map_click(&C.pin[(int)i]);
    }
}

static int map_buttons(u32 pressed) {
    if (pressed & OSK_BTN_CIRCLE) swfm_go(OSK_UI_NONE);
    else if (pressed & OSK_BTN_CROSS) swf_delegate(W.p, "ClickSelectedMarker", 0, NULL);
    else if (pressed & OSK_BTN_START) swfm_go(OSK_UI_PAUSE); /* the journal */
    else if (pressed & OSK_BTN_TRIANGLE) look_at(W.ctx->map_pos);
    return 1;
}
const SwfMenu swf_menu_map = {map_open, map_request, map_buttons, map_tick};
