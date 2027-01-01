/* The map: Skyrim's own map movie (bottom bar, markers) over the 3D map, which the app draws from the camera here
 * (osk_ui_map_view) and, with the local map open, a picture of that. The cursor is the middle of the screen; on the Amiga it is
 * a pointer that the mouse moves, and at the screen's edges the map moves. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "gfx/gfx_screen.h"
#include "quest/quest.h"
#include "ui/ui_data.h"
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
#define MAP_LOOP_FADE_S 1.0f /* fMapLoopFadeTimeSeconds:MapMenu (Skyrim EXE default) */
/* The camera's limits are the map's (WRLD MNAM) */
#define START_UP .25f
#define GROUND 2500.f
#define ZOOM_SPEED 1.f /* of the way from the lowest to the highest a second */
/* the local map: 16:9, this wide at the closest */
#define LOCAL_MIN 5333.f /* fMapLocalMinFrustumWidth, 4:3 */
#define LOCAL_MAX 12288.f
#define LOCAL_ZOOM 0.9f
#define LOCAL_PAN 0.75f /* widths a second */
#define WHEEL_ZOOM 0.15f /* seconds of zooming for a notch of the mouse's wheel */
#define POINTER_DIST 0.0009f /* squared, in screens' widths: as SELECT_DIST for the pointer, which is more exact */
#define LOCAL_SIZE 0.625f /* of the screen: 800 of 1280 */
#define EDGE 0.005f /* of the screen: a pointer this near moves the map */
#define BAR_TOP 0.915f /* below is the bottom bar */
#define BAR_SEEN 0.865f /* of the screen: the upper line of the bottom bar */
/* the movie's marker types past the places' own */
enum { ICON_DOOR = 61, ICON_QUEST = 62, ICON_QUEST_DOOR = 63, ICON_MARK = 65, ICON_YOU = 66 };

typedef struct Pin {
    f32 pos[3];
    s32 place; /* index into osk_ui_map_markers, -1 */
    s8 quest;  /* index into C.quest_text, -1 */
    s8 door;   /* index into the local map's doors, -1 */
    u8 known;  /* can be travelled to */
    u8 mark;   /* the player's own marker */
    u8 away;   /* off the map one sees: it stands at the edge */
    SwfVal clip;
} Pin;

static struct {
    f32 eye[3], yaw, down; /* down: angle below the horizon */
    Pin pin[MAX_PINS];
    u32 n;
    char quest_text[MAX_QUEST][160];
    int created, selected;
    const char *map;  /* the movie's object that shows the markers */
    f32 w, h, x0, y0; /* its marker area */
    int travel;       /* marker to travel to, -1 */
    f32 mark_at[3]; /* where the player's own marker goes */
    int remark;     /* it was placed or removed */
    int look;
    f32 look_at[2];
    int local; /* the local map is open */
    f32 centre[2], zoom, width;
    f32 at[2]; /* the cursor, 0..1 across and down */
    f32 audio_fade; /* 0..1 map ambient loop fade progress (MAP_LOOP_FADE_S = 1.0 s) */
    u8 fog[OSK_LOCAL_MAP_FOG_H][OSK_LOCAL_MAP_FOG_W];
} C;

f32 osk_ui_map_loop_fade_s(void) { return MAP_LOOP_FADE_S; }

static u32 here(void) { return W.ctx->interior_cell ? W.ctx->interior_cell : W.ctx->world_form; }
static const char *of_map(const char *name) {
    static char path[96];
    snprintf(path, sizeof path, "%s.%s", C.map, name);
    return path;
}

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
    v->local = C.local;
    memcpy(v->centre, C.centre, sizeof v->centre);
    v->width = C.width;
    v->fog = &C.fog[0][0];
    return 1;
}

static f32 clampf(f32 v, f32 lo, f32 hi) { return v < lo ? lo : v > hi ? hi : v; }

/* TESV.exe 0x89db80: the camera starts a quarter up and as far south as the map's pitch sees, held inside the map's cells;
   then (0x89cc20) it turns to the place. The original adds the land's height below the camera: GROUND is about that of most */
static void look_at(const f32 p[3]) {
    const OskMapWorld *cam = ui_map_camera();
    const f32 *b = OSK_F4(cam->bounds), h = cam->height[0] + (cam->height[1] - cam->height[0]) * START_UP;
    C.eye[0] = clampf(p[0], b[0], b[2]);
    C.eye[1] = clampf(p[1] - cosf(cam->pitch * RAD) * h, b[1], b[3]);
    C.eye[2] = h + GROUND;
    const f32 dx = p[0] - C.eye[0], dy = p[1] - C.eye[1], dz = C.eye[2] - p[2], n = sqrtf(dx * dx + dy * dy + dz * dz);
    C.yaw = n > 0 ? clampf(asinf(dx / n), -YAW_RANGE, YAW_RANGE) : 0;
    C.down = n > 0 ? clampf(asinf(dz / n), MIN_PITCH, MAX_PITCH) : cam->pitch * RAD;
}

static f32 view_y(void) { return tanf(32.5f * RAD) * 0.75f * OSK_PART_Y; } /* as osk_camera_frame_view; to the edge of the interface */
static f32 view_x(void) { return view_y() * (f32)UI_SCREEN_W / (f32)UI_SCREEN_H; }

/* world -> 0..1 across and down the map; 0 = behind the camera */
static int project(const f32 p[3], f32 *x, f32 *y) {
    if (C.local) {
        *x = 0.5f + (p[0] - C.centre[0]) / C.width;
        *y = 0.5f - (p[1] - C.centre[1]) / C.width * 16.f / 9.f;
        return 1;
    }
    const f32 ty = view_y(), tx = view_x();
    const f32 dx = p[0] - C.eye[0], dy = p[1] - C.eye[1], dz = p[2] - C.eye[2];
    const f32 sy = sinf(C.yaw), cy = cosf(C.yaw), sd = sinf(C.down), cd = cosf(C.down);
    const f32 along = dx * sy + dy * cy, z = along * cd - dz * sd;
    if (z < 1000.f) return 0;
    *x = 0.5f + 0.5f * (dx * cy - dy * sy) / (z * tx);
    *y = 0.5f - 0.5f * (along * sd + dz * cd) / (z * ty);
    return 1;
}

/* A goal that is not on the part of the map one sees: its marker stands at the edge on the way to it and points there (the icon
 * is an arrow whose tip is its origin, and points down). lim: left, top, right, bottom, 0..1. */
static f32 at_edge(const f32 p[3], const f32 lim[4], f32 *x, f32 *y) {
    f32 dx, dy; /* from the middle of the screen, whole screens; how far says nothing, so what is behind the camera is right, too */
    if (C.local) {
        dx = (p[0] - C.centre[0]) / C.width, dy = -(p[1] - C.centre[1]) / C.width * 16.f / 9.f;
    } else {
        const f32 ex = p[0] - C.eye[0], ey = p[1] - C.eye[1], ez = p[2] - C.eye[2], sy = sinf(C.yaw), cy = cosf(C.yaw);
        dx = (ex * cy - ey * sy) / view_x(), dy = -((ex * sy + ey * cy) * sinf(C.down) + ez * cosf(C.down)) / view_y();
    }
    const f32 kx = dx > 0.f ? (lim[2] - 0.5f) / dx : dx < 0.f ? (lim[0] - 0.5f) / dx : 1e9f;
    const f32 ky = dy > 0.f ? (lim[3] - 0.5f) / dy : dy < 0.f ? (lim[1] - 0.5f) / dy : 1e9f, k = kx < ky ? kx : ky;
    *x = 0.5f + dx * k;
    *y = 0.5f + dy * k;
    return atan2f(-dx * C.w, dy * C.h) / RAD;
}

static Pin *add_pin(SwfVal data, const f32 pos[3], int icon, int known) {
    if (C.n >= MAX_PINS) return NULL;
    Pin *p = &C.pin[C.n++];
    memset(p, 0, sizeof *p);
    memcpy(p->pos, pos, sizeof p->pos);
    p->place = p->quest = p->door = -1;
    p->known = (u8)known;
    swf_push(W.p, data, swfm_str(""));
    swf_push(W.p, data, swf_num(icon));
    swf_push(W.p, data, swf_bool(!known));
    return p;
}

static int in_area(const f32 p[3]) {
    const f32 *a = W.ctx->local->area;
    return p[0] > a[0] && p[0] < a[2] && p[1] > a[1] && p[1] < a[3];
}

/* Where the world map marks a quest's target: the last place of the way to it that is on the map (the entrance of the
 * dungeon it is in, wherever the player is). NULL = none is. */
const f32 *ui_map_quest_at(const OskQuestTarget *t, u32 *door) {
    static f32 at[3];
    for (u32 i = t->nway; i-- > 0;)
        if (ui_map_put(t->way[i].world, t->way[i].pos, at)) {
            *door = t->way[i].door;
            return at;
        }
    return NULL;
}

/* Where he is on the map: himself, indoors the way out; a world that is on none: the middle of the map */
static int you_at(f32 at[3]) {
    if (ui_map_put(W.ctx->map_world, W.ctx->map_pos, at)) return 1;
    const f32 *b = OSK_F4(ui_map_camera()->bounds);
    at[0] = (b[0] + b[2]) * .5f, at[1] = (b[1] + b[3]) * .5f, at[2] = 0.f;
    return 0;
}

static void pins(void) {
    SwfVal data = swf_array(W.p);
    const int local = C.local;
    const OskUiMarker *m;
    const u32 nm = osk_ui_map_markers(&m);
    f32 you[3];
    Pin *p;
    C.n = 0;
    for (u32 i = 0; i < nm; i++) {
        const OskMapMarker *at = &m[i].at;
        if (local && (W.ctx->interior_cell || at->world != W.ctx->world_form || !in_area(OSK_F3(at->pos)))) continue;
        if (!m[i].discovered && !m[i].heard && !ui_map_all()) continue;
        if (osk_ui_map_off(&m[i])) continue;
        f32 on[3];
        osk_le32_copy(on, at->pos, sizeof on);
        if (!local && !ui_map_put(at->world, OSK_F3(at->pos), on)) continue;
        if ((p = add_pin(data, on, at->type, m[i].discovered))) p->place = (s32)i;
    }
    const OskUiLocalMap *l = W.ctx->local;
    for (u32 i = 0; local && i < l->door_count; i++)
        if (ui_fog_seen(here(), l->doors[i].pos) && (p = add_pin(data, l->doors[i].pos, ICON_DOOR, 1))) p->door = (s8)i;
    OskQuestTarget t[MAX_QUEST];
    const u32 nt = W.ctx->quests ? osk_quest_active_targets(W.ctx->quests, t, MAX_QUEST) : 0;
    for (u32 i = 0; i < nt; i++) {
        u32 door = t[i].door;
        const f32 *at = local ? (t[i].in_player_space ? t[i].pos : NULL) : ui_map_quest_at(&t[i], &door);
        if (!at || !(p = add_pin(data, at, door ? ICON_QUEST_DOOR : ICON_QUEST, 1))) continue;
        p->quest = (s8)i;
        osk_quest_objective_text(W.ctx->quests, t[i].quest, t[i].objective, C.quest_text[i], sizeof C.quest_text[i]);
    }
    const f32 *mark = osk_ui_map_mark();
    if (mark && (!local || (!W.ctx->interior_cell && in_area(mark))) && (p = add_pin(data, mark, ICON_MARK, 1))) p->mark = 1;
    if (local) add_pin(data, W.ctx->player_pos, ICON_YOU, 1);
    else if (you_at(you)) add_pin(data, you, ICON_YOU, 1);
    SwfVal map = swf_path(W.p, C.map), n = swf_num(C.n);
    swf_set(W.p, map, "MarkerData", data);
    swfm_setn(map, "PlayerLocationMarkerType", ICON_YOU);
    swfm_call(of_map("SetNumMarkers"), 1, &n);
    C.w = local ? 800.f : (f32)swfm_getn("WorldMap.MapWidth");
    C.h = local ? 450.f : (f32)swfm_getn("WorldMap.MapHeight");
    C.x0 = (f32)swfm_getn(of_map("MarkerContainer._x"));
    C.y0 = (f32)swfm_getn(of_map("MarkerContainer._y"));
    C.created = 0;
    C.selected = -1;
}

static const char *pin_name(const Pin *p) {
    const OskUiMarker *m;
    osk_ui_map_markers(&m);
    return p->place >= 0 ? m[p->place].at.name : p->quest >= 0 ? C.quest_text[p->quest]
           : p->door >= 0 && W.ctx->local ? W.ctx->local->doors[p->door].name : ui_say(p->mark ? "Custom Destination" : "Current Location");
}

static int same_spot(const Pin *a, const Pin *b) { return fabsf(a->pos[0] - b->pos[0]) + fabsf(a->pos[1] - b->pos[1]) < 2.f; }
static void add_line(SwfVal lines, const char *text) { /* (0x89e400: a line is a label, which the map never gives, and a value) */
    SwfVal e = swf_object(W.p);
    swf_set(W.p, e, "Item", swfm_str(""));
    swf_set(W.p, e, "Value", swfm_str(text));
    swf_push(W.p, lines, e);
}
/* The name and the lines below it, as MapMenu has them (0x89eb30): a place that is cleared says so; quests at one spot are one
 * marker, under the place's name when it has one. */
static void describe(const Pin *p) {
    const OskUiMarker *m;
    const char *title = pin_name(p);
    SwfVal lines = swf_array(W.p);
    osk_ui_map_markers(&m);
    if (p->place >= 0 && W.ctx->quests && osk_quest_location_shows_cleared(W.ctx->quests, m[p->place].at.location)) add_line(lines, ui_say("Cleared"));
    if (p->quest >= 0) {
        const Pin *at = NULL;
        u32 n = 0;
        for (u32 i = 0; i < C.n; i++) {
            if (!same_spot(&C.pin[i], p)) continue;
            if (C.pin[i].place >= 0) at = &C.pin[i];
            n += C.pin[i].quest >= 0;
        }
        if (at || n > 1) {
            title = at ? pin_name(at) : "";
            for (u32 i = 0; i < C.n; i++)
                if (C.pin[i].quest >= 0 && same_spot(&C.pin[i], p)) add_line(lines, pin_name(&C.pin[i]));
        }
    }
    SwfVal a[2] = {swfm_str(title), lines};
    swfm_call(of_map("MarkerDescriptionObj.SetDescription"), 2, a);
}

static void select_pin(int i) {
    if (i == C.selected) return;
    C.selected = i;
    SwfVal v = swf_num(i);
    swfm_call(of_map("SetSelectedMarker"), 1, &v);
    if (i < 0) return;
    if (swf_path(W.p, of_map("SelectedMarker")).t == SWF_UNDEF) { /* not ready yet */
        C.selected = -1;
        return;
    }
    describe(&C.pin[i]);
}

static void show_map(int local) {
    SwfVal on = swf_bool(local);
    select_pin(-1);
    for (u32 i = 0; local && C.created && i < C.n; i++) /* the world's stay beside the local map; not those at the edge, they are no places */
        if (C.pin[i].away) swf_set(W.p, C.pin[i].clip, "_visible", swf_bool(0));
    C.local = local;
    C.map = local ? "WorldMap.LocalMapMenu.IconDisplay" : "WorldMap";
    if (local) {
        SwfVal name[2] = {swfm_str(W.ctx->local->name), swfm_str(ui_say("Cleared"))};
        memcpy(C.centre, W.ctx->player_pos, sizeof C.centre);
        C.zoom = 0;
        swfm_call("WorldMap.LocalMapMenu.InitMap", 0, NULL);
        swfm_call("WorldMap.LocalMapMenu.SetTitle", W.ctx->local->cleared ? 2 : 1, name);
    }
    swfm_call("WorldMap.LocalMapMenu.Show", 1, &on);
    pins();
}

static void map_open(void) {
    SwfVal plat[2] = {swf_num(3), swf_bool(0)}, v;
    char date[96];
    swfm_call("SetPlatform", 2, plat);
    swfm_date(date, sizeof date, W.ctx->hour, W.ctx->day);
    v = swfm_str(date);
    swf_delegate(W.p, "SetDateString", 1, &v);
    ui_map_enter(W.ctx->map_world);
    C.travel = -1;
    C.at[0] = C.at[1] = 0.5f;
    f32 at[3];
    (void)you_at(at);
    if (C.look) memcpy(at, C.look_at, sizeof C.look_at);
    C.look = 0;
    look_at(at);
    C.local = 0;
    C.map = "WorldMap";
    C.audio_fade = 0.f;
    pins();
}
static void map_close(void) { C.audio_fade = 0.f; }


static void move_local(f32 x, f32 y, f32 zoom, f32 dt) {
    const f32 *a = W.ctx->local->area;
    C.zoom = clampf(C.zoom + zoom * LOCAL_ZOOM * dt, 0, 1.f);
    C.width = LOCAL_MIN + (clampf(a[2] - a[0], LOCAL_MIN, LOCAL_MAX) - LOCAL_MIN) * C.zoom;
    C.centre[0] = clampf(C.centre[0] + x * LOCAL_PAN * C.width * dt, a[0], a[2]);
    C.centre[1] = clampf(C.centre[1] + y * LOCAL_PAN * C.width * dt, a[1], a[3]);
    ui_fog_picture(C.fog, here(), C.centre, C.width);
}

static void move(f32 dt) {
    f32 x = W.in->lx, y = W.in->ly; /* up is north */
    if (W.in->buttons & OSK_BTN_LEFT) x = -1.f;
    if (W.in->buttons & OSK_BTN_RIGHT) x = 1.f;
    if (W.in->buttons & OSK_BTN_UP) y = 1.f;
    if (W.in->buttons & OSK_BTN_DOWN) y = -1.f;
    f32 zoom = (f32)(((W.in->buttons & OSK_BTN_L) != 0) - ((W.in->buttons & OSK_BTN_R) != 0));
    if (C.local) {
        if (W.ctx->local) move_local(x, y, zoom, dt);
        return;
    }
    C.yaw = clampf(C.yaw + W.in->rx * LOOK_SPEED * dt, -YAW_RANGE, YAW_RANGE);
    C.down = clampf(C.down - W.in->ry * LOOK_SPEED * dt, MIN_PITCH, MAX_PITCH);
    const f32 sy = sinf(C.yaw), cy = cosf(C.yaw);
    const OskMapWorld *cam = ui_map_camera();
    const f32 *b = OSK_F4(cam->bounds), low = cam->height[0], range = cam->height[1] > low ? cam->height[1] - low : 1.f;
    const f32 h = clampf(C.eye[2] + zoom * ZOOM_SPEED * range * dt, low + GROUND, low + range + GROUND), back = (h - C.eye[2]) / tanf(C.down);
    const f32 pan = (MIN_PAN + (MAX_PAN - MIN_PAN) * (h - GROUND - low) / range) * dt;
    C.eye[2] = h;
    C.eye[0] = clampf(C.eye[0] + (x * cy + y * sy) * pan - sy * back, b[0], b[2]);
    C.eye[1] = clampf(C.eye[1] + (y * cy - x * sy) * pan - cy * back, b[1], b[3]);
}

static int show_pins(void) {
    int best = -1;
    f32 best_d = SELECT_DIST;
    const f32 flat = 1.f;
    for (u32 i = 0; i < C.n; i++) {
        Pin *p = &C.pin[i];
        f32 x, y;
        const f32 out = C.local ? 0.f : 0.03f, over = C.local ? 0.f : OSK_SCREEN_X0 / 960.f - out, up = C.local ? 0.f : OSK_SCREEN_Y0 / 544.f - out; /* to the edges of the screen */
        const int on = W.ctx->map_shown && project(p->pos, &x, &y) && x > over && x < 1.f - over && y > up && y < 1.f - up;
        const int goal = p->quest >= 0 || p->mark;
        p->away = !on && goal && W.ctx->map_shown;
        swf_set(W.p, p->clip, "_visible", swf_bool(on || p->away));
        if (p->away) {
            const f32 in = C.local ? 0.01f : 0.02f, lim[4] = {over + out + in, up + out + in * 2.f, 1.f - over - out - in, C.local ? 1.f - in * 2.f : BAR_SEEN - 0.01f};
            swf_set(W.p, p->clip, "_rotation", swf_num(at_edge(p->pos, lim, &x, &y)));
            swf_set(W.p, p->clip, "_x", swf_num(x * C.w));
            swf_set(W.p, p->clip, "_y", swf_num(y * C.h));
            continue;
        }
        if (!on) continue;
        if (goal) swf_set(W.p, p->clip, "_rotation", swf_num(0));
        swf_set(W.p, p->clip, "_x", swf_num(x * C.w));
        swf_set(W.p, p->clip, "_y", swf_num(y * C.h));
        if (p->place < 0 && p->quest < 0 && p->door < 0 && !p->mark)
            swf_set(W.p, p->clip, "_rotation", swf_num((C.local ? W.ctx->player_heading : W.ctx->map_heading - C.yaw) / RAD));
        f32 d = (x - C.at[0]) * (x - C.at[0]) + (y - C.at[1]) * (y - C.at[1]) * flat;
        if (d < best_d) best_d = d, best = (int)i;
    }
    select_pin(best);
    if (best < 0) return best;
    f32 x, y;
    project(C.pin[best].pos, &x, &y);
    SwfVal text = swf_path(W.p, of_map("MarkerDescriptionHolder"));
    swf_set(W.p, text, "_x", swf_num(x * C.w + C.x0));
    swf_set(W.p, text, "_y", swf_num(y * C.h + C.y0));
    return best;
}

static void place_mark(const Pin *p);
static void map_tick(f32 dt) {
    if (C.audio_fade < 1.f) {
        C.audio_fade += dt / MAP_LOOP_FADE_S;
        if (C.audio_fade > 1.f) C.audio_fade = 1.f;
    }
    if (C.travel >= 0) {
        W.out->ev.action = OSK_UI_ACT_FAST_TRAVEL;
        W.out->ev.slot = C.travel;
        swfm_go(OSK_UI_NONE);
        return;
    }
    if (C.remark) {
        C.remark = 0;
        pins();
    }
    if (W.ctx->map_shown) move(dt);
    if (!C.created) {
        for (int i = 0; i < 3; i++) swfm_call(of_map("CreateMarkers"), 0, NULL); /* ten each */
        if (swfm_getn(of_map("NextCreateIndex")) >= 0) return;
        C.created = 1;
        SwfVal all = swf_path(W.p, of_map("Markers"));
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
static void set_mark(const f32 *pos) {
    osk_ui_map_set_mark(pos);
    C.remark = 1;
}
static void place_answer(void *user, int button) {
    (void)user;
    if (button == 0) set_mark(C.mark_at);
}
static void move_answer(void *user, int button) {
    (void)user;
    if (button != 1) set_mark(button ? NULL : C.mark_at);
}

/* The player's own marker: on a pin, or (NULL) on the ground below the cursor. */
static void place_mark(const Pin *p) {
    static const char *const yes_no[] = {"Yes", "No"}, *const move_it[] = {"Move It", "Leave It", "Remove It"};
    f32 *at = C.mark_at;
    f32 ground[3]; /* as high as the nearest place */
    (void)you_at(ground);
    const f32 side = (2.f * C.at[0] - 1.f) * view_x(), up = (1.f - 2.f * C.at[1]) * view_y(); /* the way there, see project */
    const f32 along = cosf(C.down) + up * sinf(C.down), fall = sinf(C.down) - up * cosf(C.down);
    if (!p && fall < 0.05f) return; /* the sky */
    for (int i = 0; !p && i < 3; i++) {
        const f32 far = (C.eye[2] - ground[2]) / fall;
        at[0] = C.eye[0] + (sinf(C.yaw) * along + cosf(C.yaw) * side) * far;
        at[1] = C.eye[1] + (cosf(C.yaw) * along - sinf(C.yaw) * side) * far;
        at[2] = ground[2];
        const OskUiMarker *m = osk_ui_map_nearest(at, ui_map_world(), 0, NULL);
        if (m) osk_le32_copy(ground, m->at.pos, sizeof ground);
    }
    if (p) memcpy(at, p->pos, sizeof p->pos);
    if (p && p->place >= 0) osk_ui_box("You have not discovered this location yet.\nPlace marker?", yes_no, 2, place_answer, NULL);
    else if (osk_ui_map_mark()) osk_ui_box("Do you want to move your marker or remove it?", move_it, 3, move_answer, NULL);
    else set_mark(at);
}

static void map_click(const Pin *p) {
    static const char *const yes_no[] = {"Yes", "No"};
    char text[96];
    if (p->place < 0 || !p->known) {
        place_mark(p);
        return;
    }
    if (W.ctx->no_travel) {
        osk_ui_notice(W.ctx->no_travel);
        return;
    }
    snprintf(text, sizeof text, ui_say("Fast travel to %s?"), pin_name(p));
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
    else if ((pressed & OSK_BTN_SQUARE) && W.ctx->local && W.ctx->map_shown) show_map(!C.local);
    else if ((pressed & OSK_BTN_CROSS) && !C.local && C.selected < 0) place_mark(NULL);
    else if ((pressed & OSK_BTN_CROSS) && !C.local) swf_delegate(W.p, "ClickSelectedMarker", 0, NULL);
    else if (pressed & OSK_BTN_START) swfm_go(OSK_UI_PAUSE); /* the journal */
    else if ((pressed & OSK_BTN_TRIANGLE) && C.local) memcpy(C.centre, W.ctx->player_pos, sizeof C.centre);
    else if (pressed & OSK_BTN_TRIANGLE) {
        f32 at[3];
        (void)you_at(at);
        look_at(at);
    }
    return 1;
}
/* The game's cursor (cursormenu.swf), its tip in the middle of the screen: what is under it is what X picks. */
static void map_cursor(void) {
    static const f32 k_line[][5] = { /* from, to, how wide: screen pixels from its light part's tip, measured in the original's picture */
        {0.3f, 0.2f, 16.6f, 10.6f, 2.f}, {0.3f, 0.2f, 10.5f, 16.9f, 2.f},  /* the blade */
        {16.6f, 10.6f, 15.2f, 26.3f, 2.f}, {10.5f, 16.9f, 26.2f, 14.9f, 2.f}, /* past it, to the ends of the tail */
        {21.7f, 15.3f, 15.7f, 21.7f, 1.8f},
        {21.5f, 15.f, 26.2f, 15.f, 2.4f}, {15.2f, 21.3f, 14.9f, 26.3f, 2.4f}};
    static const SwfQuad blade = {.img = -1, .x = {480.f, 499.1f, 498.4f, 493.f}, .y = {272.f, 285.f, 290.7f, 291.3f}, .rgba = 0xFF141311u};
    if (!W.ctx->map_shown) return;
    ui_swf_quad(0, &blade);
    for (int pass = 0; pass < 2; pass++) /* the outline, the lines */
        for (u32 i = 0; i < sizeof k_line / sizeof *k_line; i++) {
            const f32 *l = k_line[i], e = pass ? 0.f : 1.1f, dx = l[2] - l[0], dy = l[3] - l[1], r = 1.f / sqrtf(dx * dx + dy * dy);
            const f32 ox = -dy * r * (l[4] * .5f + e), oy = dx * r * (l[4] * .5f + e), ex = dx * r * e, ey = dy * r * e;
            const f32 tip = !pass && i < 2 ? 0.f : 1.f, w = i < 2 ? .2f * tip : 1.f; /* the outline alone runs out into the tip */
            const f32 x0 = 480.f + tip * (l[0] + 2.5f - ex), y0 = 272.f + tip * (l[1] + 2.4f - ey), x1 = 482.5f + l[2] + ex, y1 = 274.4f + l[3] + ey;
            const SwfQuad q = {.img = -1, .x = {x0 + ox * w, x1 + ox, x1 - ox, x0 - ox * w}, .y = {y0 + oy * w, y1 + oy, y1 - oy, y0 - oy * w}, .rgba = pass ? 0xFFB2AEABu : 0xFF141311u};
            ui_swf_quad(0, &q);
        }
}
const SwfMenu swf_menu_map = {map_open, map_request, map_buttons, map_tick, map_close, NULL, map_cursor};
