/* Vectors, matrices, quaternions, bounds and frustum culling.
 * Conventions: matrices are row-major float m[4][4] acting on COLUMN vectors (p' = M * p), the same
 * layout as OskFrameView and OskDrawItem::world (3x4 = the first 12 floats). Z is up.
 * Clip space is -w <= x,y,z <= w; frustum extraction with that rule is also conservative for
 * 0..w depth. NEON paths are used under __ARM_NEON; *_scalar variants are the reference. */
#ifndef OSK_CORE_MATH_H
#define OSK_CORE_MATH_H

#include <math.h>
#include <osk/types.h>

#define OSK_PI 3.14159265358979323846f

typedef struct OskVec3 { f32 x, y, z; } OskVec3;
typedef struct OskVec4 { f32 x, y, z, w; } OskVec4;
typedef struct OskQuat { f32 x, y, z, w; } OskQuat;
typedef struct OskMat4 { f32 m[4][4]; } OskMat4;
typedef struct OskAabb { OskVec3 min, max; } OskAabb;
typedef struct OskSphere { f32 x, y, z, r; } OskSphere;
/* Inside when dot(n, p) + d >= 0. */
typedef struct OskPlane { f32 nx, ny, nz, d; } OskPlane;
typedef struct OskFrustum { OskPlane p[6]; } OskFrustum; /* left,right,bottom,top,near,far */

static inline OskVec3 osk_v3(f32 x, f32 y, f32 z) { OskVec3 v = { x, y, z }; return v; }
static inline OskVec4 osk_v4(f32 x, f32 y, f32 z, f32 w) { OskVec4 v = { x, y, z, w }; return v; }
static inline OskVec3 osk_v3_add(OskVec3 a, OskVec3 b) { return osk_v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline OskVec3 osk_v3_sub(OskVec3 a, OskVec3 b) { return osk_v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline OskVec3 osk_v3_scale(OskVec3 a, f32 s) { return osk_v3(a.x * s, a.y * s, a.z * s); }
static inline OskVec3 osk_v3_mul(OskVec3 a, OskVec3 b) { return osk_v3(a.x * b.x, a.y * b.y, a.z * b.z); }
static inline f32 osk_v3_dot(OskVec3 a, OskVec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline OskVec3 osk_v3_cross(OskVec3 a, OskVec3 b)
{
    return osk_v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static inline f32 osk_v3_length(OskVec3 a) { return sqrtf(osk_v3_dot(a, a)); }
static inline OskVec3 osk_v3_normalize(OskVec3 a)
{
    f32 len = osk_v3_length(a);
    return len > 1e-20f ? osk_v3_scale(a, 1.0f / len) : osk_v3(0, 0, 0);
}
static inline OskVec3 osk_v3_lerp(OskVec3 a, OskVec3 b, f32 t)
{
    return osk_v3_add(a, osk_v3_scale(osk_v3_sub(b, a), t));
}
static inline OskVec3 osk_v3_min(OskVec3 a, OskVec3 b)
{
    return osk_v3(a.x < b.x ? a.x : b.x, a.y < b.y ? a.y : b.y, a.z < b.z ? a.z : b.z);
}
static inline OskVec3 osk_v3_max(OskVec3 a, OskVec3 b)
{
    return osk_v3(a.x > b.x ? a.x : b.x, a.y > b.y ? a.y : b.y, a.z > b.z ? a.z : b.z);
}

/* ---- matrices ---- */
OskMat4 osk_mat4_identity(void);
void osk_mat4_mul(OskMat4 *out, const OskMat4 *a, const OskMat4 *b); /* out = a * b; may alias */
void osk_mat4_mul_scalar(OskMat4 *out, const OskMat4 *a, const OskMat4 *b);
OskMat4 osk_mat4_translation(OskVec3 t);
OskMat4 osk_mat4_scaling(OskVec3 s);
OskMat4 osk_mat4_from_quat(OskQuat q, OskVec3 translation);
OskMat4 osk_mat4_from_3x4(const f32 *m12);
OskMat4 osk_mat4_transpose(const OskMat4 *m);
/* Inverse of an affine matrix (last row 0,0,0,1). Returns 0 if singular. */
int osk_mat4_inverse_affine(OskMat4 *out, const OskMat4 *m);
/* Right-handed, view looks down -Z, depth -w..w. */
OskMat4 osk_mat4_perspective(f32 fov_y, f32 aspect, f32 z_near, f32 z_far);
/* World -> view for a camera at `eye` looking at `target`. */
OskMat4 osk_mat4_look_at(OskVec3 eye, OskVec3 target, OskVec3 up);

static inline OskVec4 osk_mat4_mul_v4(const OskMat4 *m, OskVec4 v)
{
    OskVec4 r;
    r.x = m->m[0][0] * v.x + m->m[0][1] * v.y + m->m[0][2] * v.z + m->m[0][3] * v.w;
    r.y = m->m[1][0] * v.x + m->m[1][1] * v.y + m->m[1][2] * v.z + m->m[1][3] * v.w;
    r.z = m->m[2][0] * v.x + m->m[2][1] * v.y + m->m[2][2] * v.z + m->m[2][3] * v.w;
    r.w = m->m[3][0] * v.x + m->m[3][1] * v.y + m->m[3][2] * v.z + m->m[3][3] * v.w;
    return r;
}

/* Affine point transform (w = 1, projective row ignored). */
static inline OskVec3 osk_mat4_transform_point(const OskMat4 *m, OskVec3 p)
{
    return osk_v3(m->m[0][0] * p.x + m->m[0][1] * p.y + m->m[0][2] * p.z + m->m[0][3],
                  m->m[1][0] * p.x + m->m[1][1] * p.y + m->m[1][2] * p.z + m->m[1][3],
                  m->m[2][0] * p.x + m->m[2][1] * p.y + m->m[2][2] * p.z + m->m[2][3]);
}

/* Affine transform of n points; dst may equal src. `m34` is 12 floats, row-major. */
void osk_transform_points_3x4(OskVec3 *dst, const f32 *m34, const OskVec3 *src, u32 n);
void osk_transform_points_3x4_scalar(OskVec3 *dst, const f32 *m34, const OskVec3 *src, u32 n);
static inline void osk_transform_points(OskVec3 *dst, const OskMat4 *m, const OskVec3 *src, u32 n)
{
    osk_transform_points_3x4(dst, &m->m[0][0], src, n);
}

/* ---- quaternions ---- */
static inline OskQuat osk_quat_identity(void) { OskQuat q = { 0, 0, 0, 1 }; return q; }
OskQuat osk_quat_from_axis_angle(OskVec3 axis, f32 radians);
OskQuat osk_quat_mul(OskQuat a, OskQuat b); /* rotate by b, then by a */
OskQuat osk_quat_normalize(OskQuat q);
OskQuat osk_quat_nlerp(OskQuat a, OskQuat b, f32 t); /* shortest path */
OskVec3 osk_quat_rotate(OskQuat q, OskVec3 v);

/* ---- bounds ---- */
static inline OskAabb osk_aabb_empty(void)
{
    OskAabb b = { { 3.402823466e38f, 3.402823466e38f, 3.402823466e38f },
                  { -3.402823466e38f, -3.402823466e38f, -3.402823466e38f } };
    return b;
}
static inline void osk_aabb_add_point(OskAabb *b, OskVec3 p)
{
    b->min = osk_v3_min(b->min, p);
    b->max = osk_v3_max(b->max, p);
}
static inline void osk_aabb_union(OskAabb *b, const OskAabb *o)
{
    b->min = osk_v3_min(b->min, o->min);
    b->max = osk_v3_max(b->max, o->max);
}
/* Bounds of an affinely transformed box. */
OskAabb osk_aabb_transform(const OskAabb *b, const f32 *m34);
OskSphere osk_sphere_from_aabb(const OskAabb *b);

/* ---- frustum ---- */
void osk_frustum_from_view_proj(OskFrustum *f, const OskMat4 *view_proj);
static inline f32 osk_plane_distance(const OskPlane *p, OskVec3 v)
{
    return p->nx * v.x + p->ny * v.y + p->nz * v.z + p->d;
}
/* 1 = potentially visible. */
int osk_frustum_test_sphere(const OskFrustum *f, const OskSphere *s);
int osk_frustum_test_aabb(const OskFrustum *f, const OskAabb *b);
/* Bit i set = s[i] potentially visible. */
u32 osk_sphere_vs_frustum_x4(const OskFrustum *f, const OskSphere s[4]);
u32 osk_sphere_vs_frustum_x4_scalar(const OskFrustum *f, const OskSphere s[4]);
/* visible[i] = 0/1 for each of n spheres; returns the number visible. */
u32 osk_frustum_cull_spheres(const OskFrustum *f, const OskSphere *s, u32 n, u8 *visible);

/* T-INTROVIS: Skyrim REFR rotation (rx, ry, rz in radians, as placed refs store it) <-> 3x3 row-major R acting on
 * column vectors (world = R * local), the same matrix the converter bakes into ref transforms (tools/oskc/world_math.h).
 * rz alone is a heading: 0 = +Y, clockwise (local +Y -> world (sin rz, cos rz)). */
static inline void osk_refr_rot3(const f32 rot[3], f32 r[9])
{
    f32 cx = cosf(rot[0]), sx = sinf(rot[0]), cy = cosf(rot[1]), sy = sinf(rot[1]), cz = cosf(rot[2]), sz = sinf(rot[2]);
    r[0] = cy * cz; r[1] = cy * sz; r[2] = -sy;
    r[3] = sx * sy * cz - cx * sz; r[4] = sx * sy * sz + cx * cz; r[5] = sx * cy;
    r[6] = cx * sy * cz + sx * sz; r[7] = cx * sy * sz - sx * cz; r[8] = cx * cy;
}
static inline void osk_refr_rot_from3(const f32 r[9], f32 rot[3])
{
    f32 s = -r[2] > 1.f ? 1.f : -r[2] < -1.f ? -1.f : -r[2];
    rot[1] = asinf(s);
    rot[0] = atan2f(r[5], r[8]);
    rot[2] = atan2f(r[1], r[0]);
}

#endif
