/* T-GLITCH3 world map screen art (map.osk, shared/include/osk/map.h): the baked terrain image panned and zoomed under
 * the discovered map markers (hud.osk "marker_loc_<type>"), the active quest targets ("marker_quest") and the player
 * arrow, with the hovered marker's name and a hint bar. Everything is quads in draw order: the map image (with its
 * solid white square for tinted panels), hud.osk sprites (image ids OSK_UI_IMG_HUD + i) and menus.osk glyphs. No
 * allocation, IO or GPU work; the app uploads the image (osk_gfx_ui_image_bc1) and passes the file here once. */
#include "ui/menu_art.h"
#include "ui/ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include <osk/map.h>
#include <osk/texture.h>

#include "quest/quest.h"

#define MAP_MAX_MARKERS 1024
#define MAP_MAX_CHILDREN 64

static struct {
    int ok;
    OskMapHeader h;
    OskMapMarker mk[MAP_MAX_MARKERS];
    u32 child[MAP_MAX_CHILDREN];
    u32 nmk, nchild;
} M;

int osk_ui_set_map(const void *file, u32 size) {
    memset(&M, 0, sizeof M);
    if (!file) return 0;
    const OskMapHeader *h = (const OskMapHeader *)file;
    if (size < sizeof *h || h->magic != OSK_MAP_MAGIC || h->version != OSK_MAP_VERSION || h->header_size != sizeof *h ||
        h->format != OSK_TEX_UBC1 || h->layout != OSK_TEX_LAYOUT_SWIZZLED || !h->width || !h->height ||
        h->units_per_texel <= 0.f || (u64)h->marker_off + (u64)h->marker_count * sizeof(OskMapMarker) > size ||
        (u64)h->child_off + (u64)h->child_count * 4u > size ||
        (u64)h->image_off + (u64)h->image_size > size || h->image_size != (u32)(h->width / 4u) * (h->height / 4u) * 8u)
        return -1;
    M.h = *h;
    M.nmk = h->marker_count < MAP_MAX_MARKERS ? h->marker_count : MAP_MAX_MARKERS;
    memcpy(M.mk, (const u8 *)file + h->marker_off, M.nmk * sizeof(OskMapMarker));
    M.nchild = h->child_count < MAP_MAX_CHILDREN ? h->child_count : MAP_MAX_CHILDREN;
    memcpy(M.child, (const u8 *)file + h->child_off, M.nchild * 4u);
    M.ok = 1;
    return 0;
}

int ui_map_art_ready(void) { return M.ok && ui_menu_art() != NULL; }

int ui_map_covers(u32 world) {
    if (!M.ok || !world) return 0;
    if (world == M.h.world) return 1;
    for (u32 i = 0; i < M.nchild; i++)
        if (M.child[i] == world) return 1;
    return 0;
}

void ui_map_clamp(f32 c[2]) {
    if (!M.ok) return;
    c[0] = c[0] < M.h.usable[0] ? M.h.usable[0] : c[0] > M.h.usable[2] ? M.h.usable[2] : c[0];
    c[1] = c[1] < M.h.usable[1] ? M.h.usable[1] : c[1] > M.h.usable[3] ? M.h.usable[3] : c[1];
}

int ui_map_marker_type(u32 ref) {
    u32 lo = 0, hi = M.nmk;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (M.mk[mid].ref < ref) lo = mid + 1;
        else hi = mid;
    }
    return lo < M.nmk && M.mk[lo].ref == ref ? (int)M.mk[lo].type : -1;
}

/* a tinted panel: the map image's solid white square */
static void panel_quad(OskHudList *o, f32 x, f32 y, f32 w, f32 h, u32 rgba) {
    if (o->quad_count >= OSK_HUD_MAX_QUADS || w <= 0.f || h <= 0.f) return;
    const f32 W = M.h.width, H = M.h.height;
    const f32 sx = M.h.arrow_x + (f32)M.h.arrow_frames * M.h.arrow_size + 4.f, sy = M.h.arrow_y + 4.f;
    o->quads[o->quad_count++] = (OskHudQuad){x, y, w, h, sx / W, sy / H, sx / W, sy / H, rgba, OSK_UI_IMG_MAP};
}

static void image_quad(OskHudList *o, f32 x, f32 y, f32 w, f32 h, f32 u0, f32 v0, f32 u1, f32 v1, u32 rgba) {
    if (o->quad_count >= OSK_HUD_MAX_QUADS) return;
    o->quads[o->quad_count++] = (OskHudQuad){x, y, w, h, u0, v0, u1, v1, rgba, OSK_UI_IMG_MAP};
}

/* hud.osk sprite centred on (x, y) */
static int hud_sprite(OskHudList *o, const OskHudView *hv, const char *name, f32 x, f32 y, u32 rgba) {
    const OskHudSprite *s = hv->hdr ? osk_hud_view_sprite(hv, name) : NULL;
    if (!s) return 0;
    osk_hud_view_sprite_at(hv, o, s, x - s->w * 0.5f - s->x, y - s->h * 0.5f - s->y, rgba);
    return 1;
}

static u32 alpha_rgba(u32 rgba, f32 a) {
    u32 al = (u32)((f32)(rgba >> 24) * (a < 0.f ? 0.f : a > 1.f ? 1.f : a) + 0.5f);
    return (rgba & 0x00ffffffu) | (al << 24);
}

int ui_map_build(OskHudList *o, const OskUiContext *c, const f32 centre[2], f32 zoom, int show_all, int cursor) {
    const OskHudView *mv = ui_menu_art();
    if (!M.ok || !mv) return 0;
    OskHudView hv;
    memset(&hv, 0, sizeof hv);
    if (osk_hud_art()) osk_hud_view_init(&hv, osk_hud_art(), osk_hud_art_size(), OSK_UI_IMG_HUD);
    const f32 sw = UI_SCREEN_W, sh = UI_SCREEN_H, hx = sw * 0.5f, hy = sh * 0.5f;
#define SX(wx) (hx + ((wx) - centre[0]) / zoom)
#define SY(wy) (hy - ((wy) - centre[1]) / zoom)
    /* backdrop (outside the image) + the visible part of the map image */
    panel_quad(o, 0, 0, sw, sh, 0xff1a1714u);
    {
        const f32 W = M.h.width, H = M.h.height, upt = M.h.units_per_texel;
        const f32 ix0 = M.h.origin[0], iy1 = M.h.origin[1], ix1 = ix0 + W * upt, iy0 = iy1 - H * upt;
        f32 vx0 = centre[0] - hx * zoom, vx1 = centre[0] + hx * zoom, vy0 = centre[1] - hy * zoom, vy1 = centre[1] + hy * zoom;
        vx0 = vx0 < ix0 ? ix0 : vx0, vx1 = vx1 > ix1 ? ix1 : vx1, vy0 = vy0 < iy0 ? iy0 : vy0, vy1 = vy1 > iy1 ? iy1 : vy1;
        if (vx1 > vx0 && vy1 > vy0)
            image_quad(o, SX(vx0), SY(vy1), (vx1 - vx0) / zoom, (vy1 - vy0) / zoom, (vx0 - ix0) / (W * upt),
                       (iy1 - vy1) / (H * upt), (vx1 - ix0) / (W * upt), (iy1 - vy0) / (H * upt), 0xffffffffu);
    }
    /* map markers: discovered (or all with SHOW ALL), the one nearest the cursor gets its name */
    const OskUiMarker *mk;
    u32 nm = osk_ui_map_markers(&mk), shown = 0;
    const OskUiMarker *hover = NULL;
    f32 hover_d2 = 30.f * 30.f, hover_x = 0, hover_y = 0;
    for (u32 i = 0; i < nm; i++) {
        const OskUiMarker *m = &mk[i];
        if (!ui_map_covers(m->world) || (!m->discovered && !show_all)) continue;
        const f32 x = SX(m->pos[0]), y = SY(m->pos[1]);
        if (x < -16.f || x > sw + 16.f || y < -16.f || y > sh + 16.f) continue;
        const int type = ui_map_marker_type(m->ref);
        char name[24];
        snprintf(name, sizeof name, "marker_loc_%d", type < 0 ? 0 : type);
        const u32 col = m->discovered ? 0xffffffffu : 0x80ffffffu;
        if (!hud_sprite(o, &hv, name, x, y, col)) panel_quad(o, x - 3.f, y - 3.f, 6.f, 6.f, alpha_rgba(0xffe0e0e0u, m->discovered ? 1.f : .5f));
        shown++;
        const f32 dx = x - hx, dy = y - hy;
        if (dx * dx + dy * dy < hover_d2) hover_d2 = dx * dx + dy * dy, hover = m, hover_x = x, hover_y = y;
    }
    /* quest targets in this map's space */
    if (c->quests) {
        OskQuestTarget t[8];
        u32 nt = osk_quest_active_targets(c->quests, t, 8);
        for (u32 i = 0; i < nt; i++) {
            if (t[i].cell || !ui_map_covers(t[i].world)) continue;
            const f32 x = SX(t[i].pos[0]), y = SY(t[i].pos[1]);
            if (x < -16.f || x > sw + 16.f || y < -16.f || y > sh + 16.f) continue;
            if (!hud_sprite(o, &hv, "marker_quest", x, y, t[i].active ? 0xffffffffu : 0xb0ffffffu))
                panel_quad(o, x - 4.f, y - 4.f, 8.f, 8.f, 0xff30c0ffu);
        }
    }
    /* player arrow (the baked frames, 0 = north, clockwise) */
    if (!c->interior_cell && ui_map_covers(c->world_form) && M.h.arrow_frames) {
        f32 hd = fmodf(c->player_heading, 6.2831853f);
        if (hd < 0.f) hd += 6.2831853f;
        const u32 f = (u32)floorf(hd / 6.2831853f * M.h.arrow_frames + 0.5f) % M.h.arrow_frames;
        const f32 W = M.h.width, H = M.h.height, s = M.h.arrow_size;
        const f32 u0 = (M.h.arrow_x + f * s) / W, v0 = M.h.arrow_y / H;
        image_quad(o, SX(c->player_pos[0]) - s * 0.5f, SY(c->player_pos[1]) - s * 0.5f, s, s, u0, v0, u0 + s / W, v0 + s / H,
                   0xffffffffu);
    }
    if (cursor) { /* free-look cursor */
        panel_quad(o, hx - 9.f, hy - 1.f, 18.f, 2.f, 0xc0f0f0f0u);
        panel_quad(o, hx - 1.f, hy - 9.f, 2.f, 18.f, 0xc0f0f0f0u);
    }
    if (hover) {
        const f32 tw = osk_hud_view_text_width(mv, 18.f, hover->name) + 16.f;
        panel_quad(o, hover_x - tw * 0.5f, hover_y - 44.f, tw, 24.f, 0xb0000000u);
        osk_hud_view_text_font(mv, o, "$EverywhereMediumFont", 18.f, hover_x - tw * 0.5f, hover_y - 42.f, tw, 2,
                               hover->discovered ? 0xffffffffu : 0xffa0a0a0u, hover->name);
    }
    /* bottom bar: location / time left, controls right */
    panel_quad(o, 0, sh - 40.f, sw, 40.f, 0xa0000000u);
    panel_quad(o, 0, sh - 41.f, sw, 1.f, 0x60ffffffu);
    char loc[48], line[96];
    osk_ui_location_label(loc, sizeof loc, c);
    snprintf(line, sizeof line, "%s%s", loc, c->interior_cell ? "  (last exterior)" : "");
    osk_hud_view_text_font(mv, o, "$EverywhereMediumFont", 15.f, 24.f, sh - 31.f, 400.f, 0, 0xffffffffu, line);
    snprintf(line, sizeof line, "L/R Zoom   Left Stick Pan   Square Centre   Triangle %s   Circle Back",
             show_all ? "Discovered" : "Show All");
    osk_hud_view_text_font(mv, o, "$EverywhereMediumFont", 15.f, 400.f, sh - 31.f, sw - 424.f, 1, 0xc0ffffffu, line);
    if (!shown && !osk_ui_records_ready())
        osk_hud_view_text_font(mv, o, "$EverywhereMediumFont", 18.f, 0, 24.f, sw, 2, 0xffffffffu, "Loading map markers...");
#undef SX
#undef SY
    return 1;
}
