/* engine/hud: baked Skyrim HUD (T-HUD). Lays out the sprites and fonts `osk-hud bake` extracted from the user's own
 * interface/exported/hudmenu.gfx (shared/include/osk/hud.h) the way the original HUD movie does:
 * - compass: frame + direction strip scrolled by the heading inside the movie's mask window; markers on the strip;
 * - health (shrinks to the centre), magicka (empties to the left), stamina (empties to the right): the "empty" art
 *   with the matching span of the "full" art on top; fade out when full like the original;
 * - enemy bar + brackets + name; shout meter under the compass; crosshair (target variant when a prompt shows);
 * - activation: object name centred under the crosshair, the button icon + verb to its left (movie layout);
 * - objective changes and notices as top-left messages that fade; location banner top-right; subtitles.
 * Text uses the baked Futura Condensed glyph atlases (fontconfig.txt symbols). Platform-free, no allocation. */
#include <osk/hud.h>

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "hud/hud.h"
#include "hud/hud_internal.h"

#define PI_F 3.14159265f

static struct {
    const u8 *base;
    u32 size;
    const OskHudFile *hdr;
    const OskHudImage *images;
    const OskHudSprite *sprites;
    const OskHudFont *fonts;
    const OskHudGlyph *glyphs;
} A;

int osk_hud_set_art(const void *file, u32 size) {
    memset(&A, 0, sizeof A);
    if (!file) return 0;
    const OskHudFile *h = (const OskHudFile *)file;
    if (size < sizeof *h || h->magic != OSK_HUD_FILE_MAGIC || h->version != OSK_HUD_FILE_VERSION) return -1;
    if ((u64)h->images_off + (u64)h->image_count * sizeof(OskHudImage) > size ||
        (u64)h->sprites_off + (u64)h->sprite_count * sizeof(OskHudSprite) > size ||
        (u64)h->fonts_off + (u64)h->font_count * sizeof(OskHudFont) > size ||
        (u64)h->glyphs_off + (u64)h->glyph_count * sizeof(OskHudGlyph) > size)
        return -1;
    const OskHudImage *im = (const OskHudImage *)((const u8 *)file + h->images_off);
    for (u32 i = 0; i < h->image_count; i++) {
        u64 need = (u64)im[i].width * im[i].height * (im[i].format == OSK_HUD_IMG_A8 ? 1u : 4u);
        if (im[i].data_size < need || (u64)im[i].data_off + im[i].data_size > size) return -1;
    }
    const OskHudFont *f = (const OskHudFont *)((const u8 *)file + h->fonts_off);
    for (u32 i = 0; i < h->font_count; i++)
        if ((u64)f[i].first_glyph + f[i].glyph_count > h->glyph_count || f[i].image >= h->image_count) return -1;
    const OskHudSprite *sp = (const OskHudSprite *)((const u8 *)file + h->sprites_off);
    for (u32 i = 0; i < h->sprite_count; i++)
        if (sp[i].image >= h->image_count) return -1;
    A.base = (const u8 *)file;
    A.size = size;
    A.hdr = h;
    A.images = im;
    A.sprites = sp;
    A.fonts = f;
    A.glyphs = (const OskHudGlyph *)((const u8 *)file + h->glyphs_off);
    return 0;
}

const void *osk_hud_art(void) { return A.base; }

int hud_art_active(void) { return A.hdr != NULL; }

static const OskHudSprite *sprite(const char *name) {
    /* sorted by name (osk-hud bake): binary search */
    u32 lo = 0, hi = A.hdr->sprite_count;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        int c = strncmp(A.sprites[mid].name, name, OSK_HUD_NAME_LEN);
        if (c == 0) return &A.sprites[mid];
        if (c < 0) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

static const OskHudFont *font(const char *sym, f32 px) {
    const OskHudFont *best = NULL;
    f32 bd = 1e9f;
    for (u32 i = 0; i < A.hdr->font_count; i++) {
        const OskHudFont *f = &A.fonts[i];
        f32 d = fabsf((f32)f->size_px - px) + (strncmp(f->name, sym, OSK_HUD_NAME_LEN) ? 100.f : 0.f);
        if (d < bd) {
            bd = d;
            best = f;
        }
    }
    return best;
}

static const OskHudGlyph *glyph(const OskHudFont *f, u32 code) {
    const OskHudGlyph *g = A.glyphs + f->first_glyph;
    u32 lo = 0, hi = f->glyph_count;
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;
        if (g[mid].code == code) return &g[mid];
        if (g[mid].code < code) lo = mid + 1;
        else hi = mid;
    }
    return NULL;
}

static void quad(OskHudList *o, u32 image, f32 x, f32 y, f32 w, f32 h, f32 u, f32 v, f32 uw, f32 vh, u32 rgba) {
    if (o->quad_count >= OSK_HUD_MAX_QUADS || w <= 0.f || h <= 0.f || !(rgba >> 24)) return;
    const OskHudImage *im = &A.images[image];
    OskHudQuad *q = &o->quads[o->quad_count++];
    q->x = x, q->y = y, q->w = w, q->h = h;
    q->u0 = u / im->width, q->v0 = v / im->height;
    q->u1 = (u + uw) / im->width, q->v1 = (v + vh) / im->height;
    q->rgba = rgba, q->image = image;
}

static u32 alpha_mul(u32 rgba, f32 a) {
    if (a < 0.f) a = 0.f;
    if (a > 1.f) a = 1.f;
    return (rgba & 0x00FFFFFFu) | ((u32)((f32)(rgba >> 24) * a + 0.5f) << 24);
}

/* Draws sprite `s` (or its horizontal sub-span [sx0, sx1) in sprite pixels) at its layout position + offset. */
static void spr(OskHudList *o, const OskHudSprite *s, f32 dx, f32 dy, f32 sx0, f32 sx1, f32 alpha) {
    if (!s || !s->w) return;
    if (sx0 < 0.f) sx0 = 0.f;
    if (sx1 > s->w) sx1 = s->w;
    if (sx1 <= sx0) return;
    quad(o, s->image, s->x + dx + sx0, s->y + dy, sx1 - sx0, s->h, s->u + sx0, s->v, sx1 - sx0, s->h,
         alpha_mul(0xFFFFFFFFu, alpha));
}

static void spr_full(OskHudList *o, const OskHudSprite *s, f32 alpha) { if (s) spr(o, s, 0, 0, 0, s->w, alpha); }

f32 osk_hud_text_width(const char *fname, f32 px, const char *s) {
    if (!A.hdr || !s) return 0.f;
    const OskHudFont *f = font(fname, px);
    if (!f) return 0.f;
    f32 w = 0.f;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        const OskHudGlyph *g = glyph(f, *p);
        if (g) w += g->advance_q4 / 16.f;
    }
    return w;
}

/* Text in box (x, y, w): align 0 left, 1 right, 2 centre; baseline = top + 2 px gutter + ascent (Flash layout).
 * Returns the x of the first glyph's pen. */
static f32 text_box(OskHudList *o, const char *fname, f32 px, f32 x, f32 y, f32 w, int align, u32 rgba, const char *s) {
    if (!s || !*s) return x;
    const OskHudFont *f = font(fname, px);
    if (!f) return x;
    f32 tw = osk_hud_text_width(fname, px, s);
    f32 pen = x + 1.5f;
    if (align == 1) pen = x + w - 1.5f - tw;
    if (align == 2) pen = x + (w - tw) * 0.5f;
    pen = floorf(pen + 0.5f);
    f32 base = floorf(y + 1.5f + f->ascent + 0.5f);
    f32 start = pen;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        const OskHudGlyph *g = glyph(f, *p);
        if (!g) continue;
        if (g->w) quad(o, f->image, pen + g->x_off, base + g->y_off, g->w, g->h, g->u, g->v, g->w, g->h, rgba);
        pen += g->advance_q4 / 16.f;
    }
    return start;
}

int osk_hud_text(OskHudList *o, const char *fname, f32 px, f32 x, f32 y, f32 w, int align, u32 rgba, const char *s) {
    if (!A.hdr) return -1;
    text_box(o, fname, px, x, y, w, align, rgba, s);
    return 0;
}

static void text_anchor(OskHudList *o, const char *anchor, const char *fname, u32 rgba_override, f32 alpha,
                        const char *s) {
    const OskHudSprite *a = sprite(anchor);
    if (!a || !s || !*s) return;
    u32 col;
    memcpy(&col, &a->fill_x0, 4);
    if (rgba_override) col = rgba_override;
    text_box(o, fname, a->aux[2], a->x, a->y, a->aux[0], (int)a->aux[3], alpha_mul(col, alpha * (f32)(col >> 24) / 255.f), s);
}

int osk_hud_anchor_text(OskHudList *o, const char *anchor, u32 rgba, const char *s) {
    if (!A.hdr || !sprite(anchor)) return -1;
    text_anchor(o, anchor, "$EverywhereMediumFont", rgba, 1.f, s);
    return 0;
}

/* ---- quest update notes (HUDMenu QuestNotification, movie at 24 fps; timings from the clips' timelines):
 * - title: ShowQuestUpdate lays the letters out centred on QuestUpdateBaseInstance (letter width = line metrics width
 *   of the 55 px letter field - 5, spaces 15 stage px; first letter clip at -W/2 - EndPosition 104) and starts one
 *   AnimatedLetter per frame. The letter clips are scaled ~0.56 while the spacing uses the unscaled widths, which gives
 *   the original's wide letter spacing;
 *   each plays 65 frames: alpha 0 -> 1 over 15, hold, FadeOut at frame 50 -> 0 at 65.
 * - objectives (after the title's letters are gone): ObjectiveLine OutToPositionOne slides up 84.2 stage px while
 *   fading in over 24 frames, holds to frame 115, then PostionOneToOut fades out over 10 frames. Lines two and three
 *   rest 27.5 / 55 stage px lower (PositionTwo / PositionThree). */
#define MEDIUM "$EverywhereMediumFont"
#define NOTE_FPS 24.f
#define LETTER_FRAMES 65.f
#define OBJ_FRAMES 126.f

static f32 letter_alpha(f32 f) {
    if (f < 0.f || f >= LETTER_FRAMES - 1.f) return 0.f;
    if (f < 15.f) return f / 15.f;
    if (f < 49.f) return 1.f;
    return 1.f - (f - 49.f) / 15.f;
}

static f32 title_frames(const char *t) { return t[0] ? (f32)strlen(t) - 1.f + LETTER_FRAMES : 0.f; }

static void note_title(OskHudList *o, const char *title, f32 frame) {
    const OskHudSprite *L = sprite("text_quest_letter");
    const OskHudFont *f = L ? font(MEDIUM, L->aux[2]) : NULL;
    if (!f) return;
    const f32 sc = A.hdr->stage_scale > 0.f ? A.hdr->stage_scale : 0.75f;
    char up[OSK_HUD_TEXT_LEN * 2];
    u32 n = 0;
    for (; title[n] && n < sizeof up - 1; n++) up[n] = (char)(title[n] >= 'a' && title[n] <= 'z' ? title[n] - 32 : title[n]);
    up[n] = 0;
    f32 w[OSK_HUD_TEXT_LEN * 2], total = 0.f;
    for (u32 k = 0; k < n; k++) {
        const OskHudGlyph *g = glyph(f, (unsigned char)up[k]);
        f32 adv = g && f->size_px > 0.f ? g->advance_q4 / 16.f * 55.f / f->size_px : 0.f; /* at the field's 55 px */
        w[k] = (up[k] == ' ' || adv <= 0.f) ? 15.f : adv - 5.f;
        total += w[k];
    }
    f32 cx = -0.5f * total - 104.f; /* stage px in QuestUpdateBaseInstance; the authored clip sits at x -23 */
    for (u32 k = 0; k < n; k++) {
        if (k) cx += 0.5f * (w[k - 1] + w[k]);
        f32 a = letter_alpha(frame - (f32)k);
        if (a <= 0.f || up[k] == ' ') continue;
        char one[2] = {up[k], 0};
        text_box(o, MEDIUM, L->aux[2], L->x + (cx + 23.f) * sc, L->y, L->aux[0], 2, alpha_mul(0xFFFFFFFFu, a), one);
    }
}

static void note_objectives(OskHudList *o, const OskHudNote *nt, f32 frame) {
    const OskHudSprite *T = sprite("text_objective");
    if (!T || frame < 0.f || frame >= OBJ_FRAMES) return;
    const f32 sc = A.hdr->stage_scale > 0.f ? A.hdr->stage_scale : 0.75f;
    f32 a = frame < 24.f ? frame / 24.f : frame < 116.f ? 1.f : 1.f - (frame - 116.f) / 10.f;
    f32 dy = frame < 24.f ? 84.2f * (1.f - frame / 24.f) : 0.f;
    for (u32 k = 0; k < nt->obj_count; k++)
        text_box(o, MEDIUM, T->aux[2], T->x, T->y + (dy + 27.5f * (f32)k) * sc, T->aux[0], 2, alpha_mul(0xFFFFFFFFu, a),
                 nt->obj[k]);
}

static void quest_notes(OskHud *h, f32 dt, OskHudList *o) {
    while (h->note_count) {
        const OskHudNote *nt = &h->notes[0];
        f32 frame = h->note_t * NOTE_FPS, tf = title_frames(nt->title);
        f32 end = tf + (nt->obj_count ? OBJ_FRAMES : 0.f);
        if (frame < end) {
            if (frame < tf) note_title(o, nt->title, frame);
            else note_objectives(o, nt, frame - tf);
            h->note_t += dt;
            return;
        }
        memmove(&h->notes[0], &h->notes[1], sizeof h->notes[0] * (h->note_count - 1));
        h->note_count--;
        h->note_t = 0.f;
    }
}

int osk_hud_quest_update(OskHud *h, const char *quest_name, const char *status, const char *const *objectives,
                         u32 objective_count) {
    int has_title = quest_name && *quest_name;
    if (!has_title && !objective_count) return 0;
    OskHudNote *nt = NULL;
    if (!has_title && h->note_count) { /* objectives-only: join the last queued note that has room (not one on screen) */
        OskHudNote *last = &h->notes[h->note_count - 1];
        if ((h->note_count > 1 || h->note_t == 0.f) && last->obj_count + objective_count <= OSK_HUD_NOTE_OBJ) nt = last;
    }
    if (!nt) {
        if (h->note_count >= OSK_HUD_NOTES) return -1;
        nt = &h->notes[h->note_count++];
        memset(nt, 0, sizeof *nt);
        if (has_title) {
            if (status && *status) snprintf(nt->title, sizeof nt->title, "%s: %s", status, quest_name);
            else snprintf(nt->title, sizeof nt->title, "%s", quest_name);
        }
    }
    for (u32 k = 0; k < objective_count && nt->obj_count < OSK_HUD_NOTE_OBJ; k++)
        if (objectives[k] && *objectives[k]) snprintf(nt->obj[nt->obj_count++], sizeof nt->obj[0], "%s", objectives[k]);
    return 0;
}

static f32 wrap_pi(f32 a) {
    while (a > PI_F) a -= 2.f * PI_F;
    while (a < -PI_F) a += 2.f * PI_F;
    return a;
}

/* Meter: empty art, then the fill span of the full art for `frac`. */
static void meter(OskHudList *o, const char *name, f32 frac, f32 alpha) {
    char n0[OSK_HUD_NAME_LEN], n1[OSK_HUD_NAME_LEN];
    snprintf(n0, sizeof n0, "%s_empty", name);
    snprintf(n1, sizeof n1, "%s_full", name);
    const OskHudSprite *e = sprite(n0), *f = sprite(n1);
    if (!e || !f || alpha <= 0.01f) return;
    frac = frac < 0.f ? 0.f : frac > 1.f ? 1.f : frac;
    spr_full(o, e, alpha);
    f32 x0 = f->fill_x0, x1 = f->fill_x1, len = (x1 - x0) * frac;
    switch (f->fill_mode) {
    case OSK_HUD_FILL_LEFT: x1 = x0 + len; break;
    case OSK_HUD_FILL_RIGHT: x0 = x1 - len; break;
    case OSK_HUD_FILL_CENTER: {
        f32 c = (x0 + x1) * 0.5f;
        x0 = c - len * 0.5f;
        x1 = c + len * 0.5f;
        break;
    }
    default: break;
    }
    spr(o, f, 0, 0, x0, x1, alpha);
}


void hud_art_build(OskHud *h, const OskHudInput *in, OskHudList *o, const f32 bar_alpha[3]) {
    /* ---- compass */
    const OskHudSprite *strip = sprite("compass_strip");
    spr_full(o, sprite("compass_frame"), 1.f);
    if (strip) {
        f32 wx0 = strip->aux[0], wx1 = strip->aux[1], centre = (wx0 + wx1) * 0.5f;
        f32 ppr = A.hdr->compass_px_per_rad, period = 2.f * PI_F * ppr, north = A.hdr->compass_north_x;
        f32 yaw = wrap_pi(in->view_yaw);
        if (yaw < 0.f) yaw += 2.f * PI_F;
        /* strip coordinate under screen x: t(x) = north + yaw*ppr + (x - centre), wrapped into [north, north+period) */
        f32 t0 = north + yaw * ppr + (wx0 - centre);
        while (t0 < north) t0 += period;
        while (t0 >= north + period) t0 -= period;
        f32 x = wx0;
        while (x < wx1 - 0.01f) {
            f32 run = wx1 - x, avail = north + period - t0;
            if (run > avail) run = avail;
            quad(o, strip->image, x, strip->y, run, strip->h, strip->u + t0, strip->v, run, strip->h, 0xFFFFFFFFu);
            x += run;
            t0 = north;
        }
        /* markers (HUDMenu.UpdateCompassMarkers): x = lerp of the heading across the mask window; quest markers
         * outside the window stay pinned to its edge; others are hidden */
        for (u32 m = 0; m < in->marker_count && m < OSK_HUD_MAX_MARKERS; m++) {
            f32 d = wrap_pi(in->markers[m].bearing - in->view_yaw);
            f32 mx = centre + d * ppr;
            const char *nm = in->markers[m].kind == OSK_HUD_MARK_ENEMY ? "marker_enemy"
                             : in->markers[m].kind == OSK_HUD_MARK_DOOR ? "marker_questdoor" : "marker_quest";
            int quest = in->markers[m].kind == OSK_HUD_MARK_QUEST || in->markers[m].kind == OSK_HUD_MARK_DOOR;
            if (mx < wx0 || mx > wx1) {
                if (!quest) continue;
                mx = mx < wx0 ? wx0 : wx1;
            }
            const OskHudSprite *ms = sprite(nm);
            if (ms) quad(o, ms->image, floorf(mx + ms->aux[0] + 0.5f), ms->y, ms->w, ms->h, ms->u, ms->v, ms->w, ms->h, 0xFFFFFFFFu);
        }
    }
    /* shout meter: the blue glints at the compass ends while the shout recharges (8 baked steps) */
    if (in->has_shout && in->shout < 0.999f) {
        int k = (int)(in->shout * 7.f + 0.5f);
        char nm[16];
        snprintf(nm, sizeof nm, "shout_%d", k < 0 ? 0 : k > 7 ? 7 : k);
        spr_full(o, sprite(nm), 1.f);
    }
    /* ---- enemy */
    if (in->enemy_name) {
        meter(o, "enemy", in->enemy_health, 1.f);
        spr_full(o, sprite("enemy_brackets"), 1.f);
        text_anchor(o, "text_enemy", MEDIUM, 0, 1.f, in->enemy_name);
    }
    /* ---- crosshair */
    if (in->crosshair && !in->dead) spr_full(o, sprite(in->prompt && in->prompt[0] == '~' ? "crosshair_target" : "crosshair"), 1.f);
    /* ---- activation prompt "~ Verb Name" (HUDMenu.SetCrosshairTarget): RolloverText holds two centred lines, the
     * verb then the name; RolloverButton_tf (a 100 stage-px box, right-aligned button art) goes to
     * RolloverText._x + getLineMetrics(0).x - 103, i.e. its right edge 5 stage px left of the first line. */
    if (in->prompt && !in->dead) {
        const char *p = in->prompt;
        const OskHudSprite *ra = sprite("text_rollover"), *aa = sprite("text_activate");
        if (p[0] == '~' && ra && aa) {
            p++;
            while (*p == ' ') p++;
            char verb[32];
            int n = 0;
            while (*p && *p != ' ' && n < (int)sizeof verb - 1) verb[n++] = *p++;
            verb[n] = 0;
            while (*p == ' ') p++;
            const OskHudFont *f = font(MEDIUM, ra->aux[2]);
            f32 line_h = f ? f->line_height : ra->aux[2] * 1.2f;
            f32 x1 = text_box(o, MEDIUM, ra->aux[2], ra->x, ra->y, ra->aux[0], 2, 0xFFFFFFFFu, verb);
            if (*p) text_box(o, MEDIUM, ra->aux[2], ra->x, ra->y + line_h, ra->aux[0], 2, 0xFFFFFFFFu, p);
            const OskHudSprite *b = sprite("btn_PS3_A");
            if (b) {
                f32 right = x1 - 1.5f - 5.f * A.hdr->stage_scale; /* pen started 1.5 px inside the gutter */
                f32 by = aa->y + (aa->aux[1] - b->h) * 0.5f;
                quad(o, b->image, floorf(right - b->w + 0.5f), floorf(by + 0.5f), b->w, b->h, b->u, b->v, b->w, b->h,
                     0xFFFFFFFFu);
            }
        } else if (p[0] != '~') {
            text_anchor(o, "text_rollover", MEDIUM, 0, 1.f, p); /* notices ("Picked up ...") */
        }
    }
    /* ---- bars */
    meter(o, "magicka", in->av[1], bar_alpha[1]);
    meter(o, "health", in->av[0], bar_alpha[0]);
    meter(o, "stamina", in->av[2], bar_alpha[2]);
    /* ---- sneak eye above the crosshair: SneakAnimInstance 'invisible' .. 'visible' by detection, the status text
     * under it; the meter fades in / out over 5 frames of the 24 fps movie */
    {
        f32 target = in->sneaking && !in->dead ? 1.f : 0.f, rate = in->dt * 24.f / 5.f;
        h->sneak_a = h->sneak_a < target ? fminf(target, h->sneak_a + rate) : fmaxf(target, h->sneak_a - rate);
        if (h->sneak_a > 0.f) {
            f32 dl = in->detection < 0.f ? 0.f : in->detection > 1.f ? 1.f : in->detection;
            char n[16];
            snprintf(n, sizeof n, "sneak_%d", (int)(dl * 8.f + 0.5f));
            spr_full(o, sprite(n), h->sneak_a);
            if (in->sneak_label) text_anchor(o, "text_sneak", MEDIUM, 0, h->sneak_a, in->sneak_label);
        }
    }
    /* ---- quest updates (centre top: animated title, then the objectives; replaces the old top-left objective line) */
    quest_notes(h, in->dt, o);
    /* ---- location banner (top right, 3 s + 1 s fade) */
    const char *loc = in->location ? in->location : "";
    if (strncmp(loc, h->last_location, sizeof h->last_location - 1)) {
        snprintf(h->last_location, sizeof h->last_location, "%s", loc);
        h->loc_t = *loc ? 0.f : 1e9f;
    } else {
        h->loc_t += in->dt;
    }
    if (*loc && h->loc_t < 4.f) {
        f32 a = h->loc_t < 3.f ? 1.f : 4.f - h->loc_t;
        char up[OSK_HUD_TEXT_LEN];
        size_t i = 0;
        for (; loc[i] && i < sizeof up - 1; i++) up[i] = (char)(loc[i] >= 'a' && loc[i] <= 'z' ? loc[i] - 32 : loc[i]);
        up[i] = 0;
        text_anchor(o, "text_location", MEDIUM, 0, a, up);
    }
    /* ---- subtitles */
    if (in->subtitle) text_anchor(o, "text_subtitle", MEDIUM, 0, 1.f, in->subtitle);
    if (in->dead) text_box(o, MEDIUM, 24.f, 0.f, OSK_HUD_H / 2 - 20, OSK_HUD_W, 2, 0xFFFFFFFFu, "You Died");
}
