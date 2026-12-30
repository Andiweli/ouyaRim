/* engine/hud host tests (Agent G1): compass mapping, bar fade, element presence. */
#include "hud/hud.h"
#include "hud/hud_internal.h"
#include "core_check.h"

#include <math.h>
#include <string.h>

static int has_text(const OskHudList *l, const char *s) {
    for (u32 i = 0; i < l->text_count; i++)
        if (strstr(l->texts[i].text, s)) return 1;
    return 0;
}

static int text_x(const OskHudList *l, const char *s) {
    for (u32 i = 0; i < l->text_count; i++)
        if (strcmp(l->texts[i].text, s) == 0) return l->texts[i].x;
    return -1000;
}

/* The enemy meter: eased for the one being fought, at once for the next, who may well have the same name. */
static void test_enemy_meter(void) {
    OskHud h;
    OskHudInput in;
    osk_hud_init(&h);
    memset(&in, 0, sizeof in);
    in.enemy_name = "Bandit";
    in.enemy_ref = 0x111;
    in.enemy_health = 0.9f;
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 90.f); /* there at once */
    in.enemy_health = 0.2f;
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct < 90.f && h.enemy_pct > 80.f); /* drains */
    for (int i = 0; i < 60; i++) hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 20.f);
    in.enemy_ref = 0x222; /* another Bandit, unhurt */
    in.enemy_health = 1.f;
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 100.f);
    in.enemy_ref = 0x111; /* and back */
    in.enemy_health = 0.2f;
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 20.f);
    in.enemy_health = 0.5f; /* this one did drink a potion */
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct > 20.f && h.enemy_pct < 30.f);
    in.enemy_name = "Bandit Chief"; /* the same one under another name */
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct < 30.f);
    in.enemy_name = NULL;
    hud_enemy_meter(&h, &in, 1.f);
    in.enemy_name = "Bandit Chief"; /* gone and come back */
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 50.f);
    /* nobody says who: the name decides */
    osk_hud_init(&h);
    in.enemy_ref = 0;
    in.enemy_name = "Wolf";
    hud_enemy_meter(&h, &in, 1.f);
    in.enemy_health = 1.f;
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 52.f);
    in.enemy_name = "Bear";
    hud_enemy_meter(&h, &in, 1.f);
    CHECK(h.enemy_pct == 100.f);
}

int main(void) {
    test_enemy_meter();
    const f32 PI = 3.14159265f;
    /* compass: centre = facing, +-90 deg at the strip edges, behind = hidden */
    int c = osk_hud_compass_x(0.f, 0.f);
    CHECK(c == OSK_HUD_W / 2);
    CHECK(osk_hud_compass_x(0.f, PI * 0.5f - 0.01f) > c + 200);   /* east on the right */
    CHECK(osk_hud_compass_x(0.f, -PI * 0.5f + 0.01f) < c - 200);  /* west on the left */
    CHECK(osk_hud_compass_x(0.f, PI) == -1);
    CHECK(osk_hud_compass_x(PI * 0.5f, PI * 0.5f) == c);          /* facing east: E centred */
    CHECK(osk_hud_compass_x(3.0f, -3.0f) > c);                    /* wraps across south */

    OskHud h;
    osk_hud_init(&h);
    OskHudList l;
    OskHudInput in;
    memset(&in, 0, sizeof in);
    in.dt = 1.f / 30.f;
    in.av[0] = in.av[1] = in.av[2] = 1.f;
    in.crosshair = 1;
    osk_hud_build(&h, &in, &l);
    CHECK(has_text(&l, "N"));
    /* facing north: "N" at the compass centre (centred glyph) */
    int nx = text_x(&l, "N");
    CHECK(nx > c - 20 && nx < c + 8);
    CHECK(l.rect_count >= 4); /* crosshair + compass */
    u32 full_rects = l.rect_count;
    /* bars visible at first, fade after 3 s full */
    for (int i = 0; i < 30 * 5; i++) osk_hud_build(&h, &in, &l);
    CHECK(h.bar_alpha[0] < 0.01f && h.bar_alpha[2] < 0.01f);
    u32 faded_rects = l.rect_count;
    CHECK(faded_rects < full_rects);
    /* stamina drops: its bar comes back, the others stay hidden */
    in.av[2] = 0.6f;
    for (int i = 0; i < 10; i++) osk_hud_build(&h, &in, &l);
    CHECK(h.bar_alpha[2] > 0.9f && h.bar_alpha[0] < 0.01f);
    /* in combat all bars show */
    in.in_combat = 1;
    for (int i = 0; i < 10; i++) osk_hud_build(&h, &in, &l);
    CHECK(h.bar_alpha[0] > 0.9f && h.bar_alpha[1] > 0.9f);
    /* prompt / objective / enemy / dead / markers */
    in.prompt = "~ Open door";
    in.objective = "Talk to Alvor";
    in.enemy_name = "Wolf";
    in.enemy_health = 0.5f;
    OskHudMarker m[2] = {{0.2f, OSK_HUD_MARK_ENEMY, 0, 0, 0}, {PI, OSK_HUD_MARK_QUEST, 0, 0, 0}};
    in.markers = m;
    in.marker_count = 2;
    { /* far away a marker is small and faint, quest targets less so (0x861ae0) */
        OskHudMarker p = {.kind = OSK_HUD_MARK_LOCATION}, q = {.kind = OSK_HUD_MARK_QUEST};
        osk_hud_marker_far(&p, 0.f), osk_hud_marker_far(&q, 0.f);
        CHECK(p.alpha == 255 && p.size == 130 && q.alpha == 255 && q.size == 150);
        osk_hud_marker_far(&p, 9e8f), osk_hud_marker_far(&q, 9e8f);
        CHECK(p.alpha == 102 && p.size == 90 && q.alpha == 230 && q.size == 100);
        osk_hud_marker_far(&p, 5e7f);
        CHECK(p.alpha > 102 && p.alpha < 255 && p.size == 110);
    }
    u32 before = l.rect_count;
    osk_hud_build(&h, &in, &l);
    CHECK(has_text(&l, "Open door") && has_text(&l, "Alvor") && has_text(&l, "Wolf"));
    CHECK(l.rect_count > before);
    in.dead = 1;
    osk_hud_build(&h, &in, &l);
    CHECK(has_text(&l, "YOU DIED"));
    /* hidden: nothing */
    in.hidden = 1;
    osk_hud_build(&h, &in, &l);
    CHECK(l.rect_count == 0 && l.text_count == 0);
    /* every primitive on screen */
    in.hidden = 0;
    osk_hud_build(&h, &in, &l);
    for (u32 i = 0; i < l.rect_count; i++) {
        const OskHudRect *r = &l.rects[i];
        CHECK(r->x >= -4 && r->y >= 0 && r->x + r->w <= OSK_HUD_W + 4 && r->y + r->h <= OSK_HUD_H);
    }
    for (u32 i = 0; i < l.text_count; i++) CHECK(l.texts[i].x >= 0 && l.texts[i].y >= 0 && l.texts[i].y < OSK_HUD_H);
    printf("hud ok\n");
    return 0;
}
