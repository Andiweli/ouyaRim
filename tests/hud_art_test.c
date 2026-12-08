/* T-HUD: baked HUD (hud.osk) layout test on the real converted file. Skipped when the file is absent (it is built
 * from the user's own Skyrim data: OSK_HUD_OSK, default ~/OpenSK-Vita-data-hud/hud.osk). With OSK_HUD_PREVIEW set,
 * composites a sample frame (bars at 60/100/35 %, enemy, prompt, compass facing ~NE) to that path as a PPM over a
 * grey background so the layout can be compared with the original by eye (scratch output, never committed). */
#include "hud/hud.h"
#include <osk/hud.h>
#include "core_check.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static u8 *load(const char *path, u32 *size) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    u8 *p = (u8 *)malloc((size_t)n);
    if (p && fread(p, 1, (size_t)n, f) != (size_t)n) {
        free(p);
        p = NULL;
    }
    fclose(f);
    *size = (u32)n;
    return p;
}

static void composite(const u8 *file, const OskHudList *l, float *img) {
    const OskHudFile *h = (const OskHudFile *)file;
    const OskHudImage *ims = (const OskHudImage *)(file + h->images_off);
    for (u32 i = 0; i < l->quad_count; i++) {
        const OskHudQuad *q = &l->quads[i];
        const OskHudImage *im = &ims[q->image];
        const u8 *px = file + im->data_off;
        float mod[4] = {(q->rgba & 255) / 255.f, ((q->rgba >> 8) & 255) / 255.f, ((q->rgba >> 16) & 255) / 255.f,
                        (q->rgba >> 24) / 255.f};
        for (int y = (int)floorf(q->y); y < (int)ceilf(q->y + q->h); y++)
            for (int x = (int)floorf(q->x); x < (int)ceilf(q->x + q->w); x++) {
                if (x < 0 || y < 0 || x >= OSK_HUD_W || y >= OSK_HUD_H) continue;
                float u = q->u0 + (x + 0.5f - q->x) / q->w * (q->u1 - q->u0);
                float v = q->v0 + (y + 0.5f - q->y) / q->h * (q->v1 - q->v0);
                int tx = (int)(u * im->width), ty = (int)(v * im->height);
                if (tx < 0 || ty < 0 || tx >= im->width || ty >= im->height) continue;
                float c[4];
                if (im->format == OSK_HUD_IMG_A8) {
                    c[0] = c[1] = c[2] = 1.f;
                    c[3] = px[(size_t)ty * im->width + tx] / 255.f;
                } else {
                    for (int k = 0; k < 4; k++) c[k] = px[((size_t)ty * im->width + tx) * 4 + k] / 255.f;
                }
                float a = c[3] * mod[3];
                float *d = &img[((size_t)y * OSK_HUD_W + x) * 3];
                for (int k = 0; k < 3; k++) d[k] = c[k] * mod[k] * a + d[k] * (1.f - a);
            }
    }
    for (u32 i = 0; i < l->rect_count; i++) {
        const OskHudRect *r = &l->rects[i];
        float a = (r->rgba >> 24) / 255.f;
        for (int y = r->y; y < r->y + r->h; y++)
            for (int x = r->x; x < r->x + r->w; x++) {
                if (x < 0 || y < 0 || x >= OSK_HUD_W || y >= OSK_HUD_H) continue;
                float *d = &img[((size_t)y * OSK_HUD_W + x) * 3];
                for (int k = 0; k < 3; k++) d[k] = ((r->rgba >> (8 * k)) & 255) / 255.f * a + d[k] * (1.f - a);
            }
    }
}

int main(void) {
    char def[512];
    const char *path = getenv("OSK_HUD_OSK");
    if (!path) {
        snprintf(def, sizeof def, "%s/OpenSK-Vita-data-hud/hud.osk", getenv("HOME") ? getenv("HOME") : ".");
        path = def;
    }
    u32 size = 0;
    u8 *file = load(path, &size);
    if (!file) {
        printf("hud_art_test: %s not present, skipped\n", path);
        return 0;
    }
    CHECK(osk_hud_set_art(file, size) == 0);
    CHECK(osk_hud_art() == file);
    CHECK(osk_hud_set_art(file, 16) == -1); /* truncated */
    CHECK(osk_hud_art() == NULL);
    CHECK(osk_hud_set_art(file, size) == 0);

    static OskHud hud;
    static OskHudList list;
    osk_hud_init(&hud);
    OskHudMarker mk[2] = {{0.9f, OSK_HUD_MARK_QUEST, {0}}, {0.5f, OSK_HUD_MARK_ENEMY, {0}}};
    OskHudInput in;
    memset(&in, 0, sizeof in);
    in.dt = 1.f / 30.f;
    in.view_yaw = 0.7f;
    in.av[0] = 0.6f;
    in.av[1] = 1.f;
    in.av[2] = 0.35f;
    in.crosshair = 1;
    in.in_combat = 1;
    in.prompt = "~ Open Riverwood Trader";
    in.objective = "Talk to Lucan Valerius";
    in.enemy_name = "Bandit Outlaw";
    in.enemy_health = 0.45f;
    in.markers = mk;
    in.marker_count = 2;
    in.location = "Riverwood";
    for (int i = 0; i < 30; i++) osk_hud_build(&hud, &in, &list); /* bars fade in */
    CHECK(list.quad_count > 40);
    CHECK(list.text_count == 0);
    /* all quads on screen-ish and inside their images */
    for (u32 i = 0; i < list.quad_count; i++) {
        const OskHudQuad *q = &list.quads[i];
        CHECK(q->u0 >= 0.f && q->u1 <= 1.0001f && q->v0 >= 0.f && q->v1 <= 1.0001f);
        CHECK(q->x > -64.f && q->x + q->w < OSK_HUD_W + 64.f && q->y > -64.f && q->y + q->h < OSK_HUD_H + 64.f);
    }
    /* compass strip: facing changes the strip uv, the frame does not move */
    u32 n0 = list.quad_count;
    float u_first = 0.f;
    for (u32 i = 0; i < n0; i++)
        if (list.quads[i].image == 0 && list.quads[i].h < 20.f && list.quads[i].y < 80.f) {
            u_first = list.quads[i].u0;
            break;
        }
    in.view_yaw = 2.0f;
    osk_hud_build(&hud, &in, &list);
    float u_second = -1.f;
    for (u32 i = 0; i < list.quad_count; i++)
        if (list.quads[i].image == 0 && list.quads[i].h < 20.f && list.quads[i].y < 80.f) {
            u_second = list.quads[i].u0;
            break;
        }
    CHECK(fabsf(u_first - u_second) > 1e-3f);
    CHECK(osk_hud_text_width("$EverywhereMediumFont", 16.f, "Riverwood") > 30.f);
    in.view_yaw = 0.7f;
    osk_hud_build(&hud, &in, &list);
    const char *pv = getenv("OSK_HUD_PREVIEW");
    if (pv) {
        float *img = (float *)malloc(sizeof(float) * OSK_HUD_W * OSK_HUD_H * 3);
        for (int i = 0; i < OSK_HUD_W * OSK_HUD_H; i++) {
            img[i * 3 + 0] = 0.36f;
            img[i * 3 + 1] = 0.42f;
            img[i * 3 + 2] = 0.47f;
        }
        composite(file, &list, img);
        FILE *f = fopen(pv, "wb");
        if (f) {
            fprintf(f, "P6\n%d %d\n255\n", OSK_HUD_W, OSK_HUD_H);
            for (int i = 0; i < OSK_HUD_W * OSK_HUD_H * 3; i++) fputc((int)(fminf(1.f, img[i]) * 255.f + 0.5f), f);
            fclose(f);
        }
        free(img);
    }
    osk_hud_set_art(NULL, 0);
    free(file);
    printf("hud_art_test: %u quads\n", list.quad_count);
    return 0;
}
