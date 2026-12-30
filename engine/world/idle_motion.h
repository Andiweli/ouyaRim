/* Placed models that never rest: the turning parts of windmills, water wheels, Dwemer fans and gears, hawks on their rounds,
 * banners and flags in the wind. In the original each of these models carries a looping "SpecialIdle" sequence or controllers
 * that always run; the converter stores its rest state, so the
 * motion is put back here as a change of the draw matrix: no new data, shader or vertex work.
 * Header-only like world/billboard.h. asset/resource.c classifies a submesh once when its mesh loads
 * (OskResSubmeshInfo.idle), world.c asks for the matrix of what it draws.
 *
 * Wheels turn about the axis and with the period of the model's own keys. Where three gears sit on one axle they are one
 * submesh and turn as one. A hawk follows its path (idle_hawks.inc), its wings spread. Cloth: the original moves six bones; here the
 * whole cloth leans from its fixed edge as those bones do on average (four harmonics), without the ripples.
 * What turns casts its shadow as it turns (osk_world_build_shadow_casters). The shadow of cloth, and collision, keep the rest
 * state. */
#ifndef OSK_WORLD_IDLE_MOTION_H
#define OSK_WORLD_IDLE_MOTION_H

#include <math.h>

#include <osk/hash.h>
#include <osk/mesh.h>

typedef struct OskIdleRotor {
    const char *model;
    f32 pivot[3], axis[3]; /* object space; axis is a unit vector, the turn is right-handed about it */
    f32 period;            /* seconds a turn */
    f32 stuck;             /* seconds it stands still after each turn */
    u16 only;              /* only submeshes with one of these flags turn; 0 = the whole model */
} OskIdleRotor;

#define OSK_IDLE_ROTORS 13u
#define OSK_IDLE_DWE "meshes/dungeons/dwemer/pipes/"
static const OskIdleRotor osk_idle_rotors[OSK_IDLE_ROTORS] = {
    {"meshes/architecture/farmhouse/farmhousewindmill/farmhousewindmillfan.nif", {68.07f, 0.f, 0.f}, {1.f, 0.f, 0.f}, 13.333f, 0.f, 0},
    {"meshes/architecture/farmhouse/lumbermill01waterwheel01.nif", {459.22f, 0.f, -160.21f}, {1.f, 0.f, 0.f}, 16.667f, 0.f, 0},
    {"meshes/architecture/farmhouse/lumbermill01waterwheel02.nif", {459.22f, 0.f, -160.21f}, {-1.f, 0.f, 0.f}, 16.667f, 0.f, 0},
    {"meshes/architecture/solitude/farms/ssawwaterwheel.nif", {139.32f, -368.08f, 36.6f}, {0.f, -1.f, 0.f}, 16.667f, 0.f, 0},
    {"meshes/architecture/solitude/swindmill.nif", {1199.87f, -1301.56f, 1440.02f}, {0.70711f, -0.70711f, 0.f}, 13.333f, 0.f,
     OSK_SUBMESH_ANIMATED}, /* rotor and mill are one model */
    {OSK_IDLE_DWE "dwepipe1wayfan01.nif", {0.f, 0.f, 0.f}, {1.f, 0.f, 0.f}, 5.f, 0.f, OSK_SUBMESH_ANIMATED},
    {OSK_IDLE_DWE "dwepipegearassembly02.nif", {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, 8.f, 0.f, OSK_SUBMESH_ANIMATED},
    {OSK_IDLE_DWE "dwepipegearassemblyccw01.nif", {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, 8.f, 0.f, OSK_SUBMESH_ANIMATED},
    {OSK_IDLE_DWE "dwepipegearassemblycw01.nif", {0.f, 0.f, 0.f}, {0.f, -1.f, 0.f}, 8.f, 0.f, OSK_SUBMESH_ANIMATED},
    {OSK_IDLE_DWE "gears/dwepipegearanicw01.nif", {0.f, 0.f, 0.f}, {0.f, -1.f, 0.f}, 8.f, 4.667f, OSK_SUBMESH_ANIMATED}, /* it jams */
    {OSK_IDLE_DWE "dwepipegearassemblyextraccw01.nif", {0.f, 0.f, 80.8f}, {0.f, -1.f, 0.f}, 4.f, 0.f, OSK_SUBMESH_ANIMATED},
    {OSK_IDLE_DWE "dwepipegearassemblyextracw01.nif", {0.f, 0.f, 80.8f}, {0.f, 1.f, 0.f}, 4.f, 0.f, OSK_SUBMESH_ANIMATED},
    {"meshes/dungeons/dwemer/clutter/mrkmillgearassembly01.nif", {0.f, 0.f, 0.f}, {0.f, 1.f, 0.f}, 8.f, 0.f, OSK_SUBMESH_ANIMATED},
};

/* Classes: 0 rests, 1 .. OSK_IDLE_ROTORS turns, then cloth: hanging from its upper edge, or flying out along -x from its
 * pole. Every flag and banner of the game is one of two meshes (35 or 126 vertices; Whiterun's tall ones are two pieces of
 * 20), under many names and many more texture sets ("genericbannerred03@5b0a6d99.nif"), so the mesh tells them, not the name. */
enum { OSK_IDLE_HANG = 16, OSK_IDLE_FLY, OSK_IDLE_CART_FRONT, OSK_IDLE_CART_REAR, OSK_IDLE_HAWK, OSK_IDLE_HAWK_NEST };

/* The hawks: `rest` takes the model back to the body's own space, `sphere` holds the whole round (for culling, object space). */
typedef struct OskIdleHawk {
    const char *model;
    u8 idle;
    f32 rest[12], sphere[4];
} OskIdleHawk;
#define OSK_IDLE_HAWKS 3u
static const OskIdleHawk osk_idle_hawks[OSK_IDLE_HAWKS] = {
    {"meshes/critters/fchawk/fchawknonest.nif", OSK_IDLE_HAWK,
     {-.59317f, .70475f, -.3892f, 2096.866f, -.70572f, -.68782f, -.1699f, 2193.632f, -.38743f, .17389f, .90535f, 328.525f}, {1592.f, 1246.5f, 770.f, 2170.f}},
    {"meshes/critters/fchawk/fchawkwithnest.nif", OSK_IDLE_HAWK_NEST,
     {.99561f, .09361f, 0.f, 4.638f, -.09355f, .99497f, -.03591f, -.043f, -.00336f, .03575f, .99935f, -167.107f}, {456.5f, 80.5f, 904.f, 3380.f}},
    {"meshes/effects/fxbirdoprey02.nif", OSK_IDLE_HAWK_NEST,
     {.99561f, .09361f, 0.f, 4.638f, -.09355f, .99497f, -.03591f, -.043f, -.00336f, .03575f, .99935f, -167.107f}, {456.5f, 80.5f, 904.f, 3380.f}},
};
#include "world/idle_hawks.inc"

/* The model's hawk, or none. */
static inline const OskIdleHawk *osk_idle_hawk(u64 key) {
    static u64 keys[OSK_IDLE_HAWKS];
    if (!keys[OSK_IDLE_HAWKS - 1u])
        for (u32 i = 0; i < OSK_IDLE_HAWKS; i++) keys[i] = osk_path_key(osk_idle_hawks[i].model);
    for (u32 i = 0; i < OSK_IDLE_HAWKS; i++)
        if (keys[i] == key) return &osk_idle_hawks[i];
    return NULL;
}
/* M = where its body is at `time` seconds, times `rest`. */
static inline void osk_idle_hawk_at(f32 M[12], u8 idle, double time) {
    const int nest = idle == OSK_IDLE_HAWK_NEST;
    const s16(*key)[7] = nest ? k_hawk_nest : k_hawk_free;
    const int n = nest ? 151 : 63;
    const double t = fmod(time, n - 1);
    const int i = (int)t;
    const f32 u = (f32)(t - i);
    const s16 *k0 = key[i ? i - 1 : 0], *k1 = key[i], *k2 = key[i + 1], *k3 = key[i + 2 < n ? i + 2 : n - 1];
    f32 q[4], s = 0.f, P[12];
    for (int a = 0; a < 4; a++) q[a] = (f32)k1[3 + a] + ((f32)k2[3 + a] - (f32)k1[3 + a]) * u, s += q[a] * q[a];
    s = 2.f / s;
    const f32 x = q[0], y = q[1], z = q[2], w = q[3];
    P[0] = 1.f - s * (y * y + z * z), P[1] = s * (x * y - w * z), P[2] = s * (x * z + w * y);
    P[4] = s * (x * y + w * z), P[5] = 1.f - s * (x * x + z * z), P[6] = s * (y * z - w * x);
    P[8] = s * (x * z - w * y), P[9] = s * (y * z + w * x), P[10] = 1.f - s * (x * x + y * y);
    for (int a = 0; a < 3; a++) { /* (a smooth curve through the places) */
        const f32 p0 = k0[a], p1 = k1[a], p2 = k2[a], p3 = k3[a];
        P[a * 4 + 3] = p1 + .5f * u * (p2 - p0 + u * (2.f * p0 - 5.f * p1 + 4.f * p2 - p3 + u * (3.f * (p1 - p2) + p3 - p0)));
    }
    const f32 *R = osk_idle_hawks[nest].rest;
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++) M[r * 4 + c] = P[r * 4] * R[c] + P[r * 4 + 1] * R[4 + c] + P[r * 4 + 2] * R[8 + c];
        M[r * 4 + 3] += P[r * 4 + 3];
    }
}
/* c, r = the sphere an instance of the hawk `h` at `world` (scale k) is culled by. */
static inline void osk_idle_hawk_sphere(const OskIdleHawk *h, const f32 world[12], f32 k, f32 sphere[4]) {
    for (int a = 0; a < 3; a++) sphere[a] = world[a * 4] * h->sphere[0] + world[a * 4 + 1] * h->sphere[1] + world[a * 4 + 2] * h->sphere[2] + world[a * 4 + 3];
    sphere[3] = h->sphere[3] * k;
}

/* The prisoners' carts (the only ones that drive): their wheels turn by the way gone, see asset/cart_wheels.h. Object space;
 * a wheel reaches from OSK_CART_WHEEL_X outwards on both sides. */
#define OSK_CART_MODEL "meshes/furniture/prisonercarriage/prisonercarriage01.nif"
#define OSK_CART_WHEEL_X 62.5f
static const struct { f32 y, z, radius; } osk_cart_axles[2] = {{0.f, 48.4f, 48.5f}, {-214.9f, 58.1f, 58.f}};

/* 1 + the rotor that the mesh `key` has, 0 = none. */
static inline u32 osk_idle_rotor(u64 key) {
    static u64 keys[OSK_IDLE_ROTORS];
    if (!keys[OSK_IDLE_ROTORS - 1u])
        for (u32 i = 0; i < OSK_IDLE_ROTORS; i++) keys[i] = osk_path_key(osk_idle_rotors[i].model);
    for (u32 i = 0; i < OSK_IDLE_ROTORS; i++)
        if (keys[i] == key) return i + 1u;
    return 0;
}

/* The class of a submesh of the mesh `key` (osk_path_key of its model). For the loader. */
static inline u8 osk_idle_class(u64 key, const OskSubmesh *sm) {
    if ((sm->flags & OSK_SUBMESH_ANIMATED) && key == osk_path_key(OSK_CART_MODEL))
        return sm->sphere[1] > -100.f ? OSK_IDLE_CART_FRONT : OSK_IDLE_CART_REAR;
    const OskIdleHawk *hawk = sm->flags & OSK_SUBMESH_ANIMATED ? osk_idle_hawk(key) : NULL; /* (its nest stays) */
    if (hawk) return hawk->idle;
    if (sm->flags & OSK_SUBMESH_SKIN_BAKED) {
        if ((sm->vertex_count == 35u && sm->index_count == 144u) || (sm->vertex_count == 20u && sm->index_count == 72u)) return OSK_IDLE_HANG;
        if (sm->vertex_count == 126u && sm->index_count == 624u) return OSK_IDLE_FLY;
    }
    const u32 k = osk_idle_rotor(key);
    return k && (!osk_idle_rotors[k - 1u].only || (sm->flags & osk_idle_rotors[k - 1u].only)) ? (u8)k : 0;
}

/* out = world * (the motion of class `idle` at `time` seconds; for the wheels of a cart `time` is the way it has gone, units). */
static inline void osk_idle_world(f32 out[12], const f32 world[12], u8 idle, double time) {
    f32 M[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    if (idle >= 1u && idle <= OSK_IDLE_ROTORS) {
        const OskIdleRotor *r = &osk_idle_rotors[idle - 1u];
        const f32 a = fminf((f32)fmod(time, r->period + r->stuck) / r->period, 1.f) * 6.2831853f, c = cosf(a), s = sinf(a), k = 1.f - c;
        const f32 x = r->axis[0], y = r->axis[1], z = r->axis[2];
        M[0] = c + x * x * k, M[1] = x * y * k - z * s, M[2] = x * z * k + y * s;
        M[4] = y * x * k + z * s, M[5] = c + y * y * k, M[6] = y * z * k - x * s;
        M[8] = z * x * k - y * s, M[9] = z * y * k + x * s, M[10] = c + z * z * k;
        for (int i = 0; i < 3; i++) /* about the pivot */
            M[i * 4 + 3] = r->pivot[i] - (M[i * 4] * r->pivot[0] + M[i * 4 + 1] * r->pivot[1] + M[i * 4 + 2] * r->pivot[2]);
    } else if (idle == OSK_IDLE_CART_FRONT || idle == OSK_IDLE_CART_REAR) { /* forward is +y: the top of the wheel goes there */
        const f32 y = osk_cart_axles[idle - OSK_IDLE_CART_FRONT].y, z = osk_cart_axles[idle - OSK_IDLE_CART_FRONT].z;
        const f32 a = -(f32)fmod(time / osk_cart_axles[idle - OSK_IDLE_CART_FRONT].radius, 6.283185307179586), c = cosf(a), s = sinf(a);
        M[5] = c, M[6] = -s, M[7] = y - (c * y - s * z);
        M[9] = s, M[10] = c, M[11] = z - (s * y + c * z);
    } else if (idle == OSK_IDLE_HAWK || idle == OSK_IDLE_HAWK_NEST) {
        osk_idle_hawk_at(M, idle, time);
    } else if (idle == OSK_IDLE_HANG || idle == OSK_IDLE_FLY) {
        /* How far the cloth leans per unit of distance from its fixed edge: amplitude, phase of harmonics 1 .. 4 */
        static const f32 hang[3][4][2] = {{{.0081f, -1.14f}, {.0036f, -1.48f}, {.0093f, -.72f}, {.0083f, -1.51f}},
                                          {{.0063f, -1.42f}, {.0082f, -2.78f}, {.0060f, .23f}, {.0099f, -.71f}},
                                          {{0.f, 0.f}, {0.f, 0.f}, {0.f, 0.f}, {0.f, 0.f}}};
        static const f32 fly[3][4][2] = {{{.0493f, .15f}, {.0601f, -3.f}, {.0262f, .88f}, {.0274f, 2.16f}},
                                         {{.0391f, -2.37f}, {.0742f, .9f}, {.0241f, -.78f}, {.0031f, -.43f}},
                                         {{.0559f, 2.69f}, {.3172f, -.76f}, {.0848f, 3.07f}, {.0771f, -1.03f}}};
        static const f32 period[2][2] = {{10.f, 3.333f}, {5.9f, 2.5f}}; /* calm, windy: the game has both, mixed */
        const int out_x = idle == OSK_IDLE_FLY, col = out_x ? 0 : 2; /* distance from the edge = -x or -z */
        const f32(*h)[4][2] = out_x ? fly : hang;
        /* the place gives speed and phase: neighbours are not in step */
        const double place = fmod(fabs((double)world[3] * .0137 + (double)world[7] * .0091), 1.);
        const f32 p = period[out_x][place > .6];
        const f32 a = (f32)(fmod(time, p) / p + place) * 6.2831853f;
        for (int i = 0; i < 3; i++) {
            f32 lean = 0.f;
            for (int k = 0; k < 4; k++)
                if (h[i][k][0] > 0.f) lean += h[i][k][0] * cosf(a * (f32)(k + 1) + h[i][k][1]);
            M[i * 4 + col] -= lean;
        }
    }
    for (int r = 0; r < 3; r++) {
        for (int c = 0; c < 4; c++)
            out[r * 4 + c] = world[r * 4] * M[c] + world[r * 4 + 1] * M[4 + c] + world[r * 4 + 2] * M[8 + c];
        out[r * 4 + 3] += world[r * 4 + 3];
    }
}

#endif /* OSK_WORLD_IDLE_MOTION_H */
