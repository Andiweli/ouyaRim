#include "core/math.h"

#include <string.h>

#if defined(__ARM_NEON)
#include <arm_neon.h>
#include "core/neon_cmp.h"
#endif

OskMat4 osk_mat4_identity(void)
{
    OskMat4 r = { { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 }, { 0, 0, 0, 1 } } };
    return r;
}

void osk_mat4_mul_scalar(OskMat4 *out, const OskMat4 *a, const OskMat4 *b)
{
    OskMat4 r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r.m[i][j] = a->m[i][0] * b->m[0][j] + a->m[i][1] * b->m[1][j] +
                        a->m[i][2] * b->m[2][j] + a->m[i][3] * b->m[3][j];
    *out = r;
}

void osk_mat4_mul(OskMat4 *out, const OskMat4 *a, const OskMat4 *b)
{
#if defined(__ARM_NEON)
    float32x4_t b0 = vld1q_f32(b->m[0]), b1 = vld1q_f32(b->m[1]);
    float32x4_t b2 = vld1q_f32(b->m[2]), b3 = vld1q_f32(b->m[3]);
    float32x4_t a_row[4];
    for (int i = 0; i < 4; i++)
        a_row[i] = vld1q_f32(a->m[i]);
    for (int i = 0; i < 4; i++) {
        float32x2_t lo = vget_low_f32(a_row[i]), hi = vget_high_f32(a_row[i]);
        float32x4_t r = vmulq_lane_f32(b0, lo, 0);
        r = vmlaq_lane_f32(r, b1, lo, 1);
        r = vmlaq_lane_f32(r, b2, hi, 0);
        r = vmlaq_lane_f32(r, b3, hi, 1);
        vst1q_f32(out->m[i], r);
    }
#else
    osk_mat4_mul_scalar(out, a, b);
#endif
}

OskMat4 osk_mat4_translation(OskVec3 t)
{
    OskMat4 r = osk_mat4_identity();
    r.m[0][3] = t.x;
    r.m[1][3] = t.y;
    r.m[2][3] = t.z;
    return r;
}

OskMat4 osk_mat4_scaling(OskVec3 s)
{
    OskMat4 r = osk_mat4_identity();
    r.m[0][0] = s.x;
    r.m[1][1] = s.y;
    r.m[2][2] = s.z;
    return r;
}

OskMat4 osk_mat4_from_quat(OskQuat q, OskVec3 t)
{
    f32 x2 = q.x + q.x, y2 = q.y + q.y, z2 = q.z + q.z;
    f32 xx = q.x * x2, yy = q.y * y2, zz = q.z * z2;
    f32 xy = q.x * y2, xz = q.x * z2, yz = q.y * z2;
    f32 wx = q.w * x2, wy = q.w * y2, wz = q.w * z2;
    OskMat4 r = { { { 1 - (yy + zz), xy - wz, xz + wy, t.x },
                    { xy + wz, 1 - (xx + zz), yz - wx, t.y },
                    { xz - wy, yz + wx, 1 - (xx + yy), t.z },
                    { 0, 0, 0, 1 } } };
    return r;
}

OskMat4 osk_mat4_from_3x4(const f32 *m12)
{
    OskMat4 r = osk_mat4_identity();
    memcpy(r.m, m12, 12 * sizeof(f32));
    return r;
}

OskMat4 osk_mat4_transpose(const OskMat4 *m)
{
    OskMat4 r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            r.m[i][j] = m->m[j][i];
    return r;
}

int osk_mat4_inverse_affine(OskMat4 *out, const OskMat4 *m)
{
    OskVec3 r0 = osk_v3(m->m[0][0], m->m[0][1], m->m[0][2]);
    OskVec3 r1 = osk_v3(m->m[1][0], m->m[1][1], m->m[1][2]);
    OskVec3 r2 = osk_v3(m->m[2][0], m->m[2][1], m->m[2][2]);
    OskVec3 c0 = osk_v3_cross(r1, r2), c1 = osk_v3_cross(r2, r0), c2 = osk_v3_cross(r0, r1);
    f32 det = osk_v3_dot(r0, c0);
    if (fabsf(det) < 1e-20f)
        return 0;
    f32 id = 1.0f / det;
    OskVec3 t = osk_v3(m->m[0][3], m->m[1][3], m->m[2][3]);
    OskMat4 r = { { { c0.x * id, c1.x * id, c2.x * id, 0 },
                    { c0.y * id, c1.y * id, c2.y * id, 0 },
                    { c0.z * id, c1.z * id, c2.z * id, 0 },
                    { 0, 0, 0, 1 } } };
    for (int i = 0; i < 3; i++)
        r.m[i][3] = -(r.m[i][0] * t.x + r.m[i][1] * t.y + r.m[i][2] * t.z);
    *out = r;
    return 1;
}

OskMat4 osk_mat4_perspective(f32 fov_y, f32 aspect, f32 z_near, f32 z_far)
{
    f32 f = 1.0f / tanf(fov_y * 0.5f);
    f32 id = 1.0f / (z_near - z_far);
    OskMat4 r = { { { f / aspect, 0, 0, 0 },
                    { 0, f, 0, 0 },
                    { 0, 0, (z_far + z_near) * id, 2.0f * z_far * z_near * id },
                    { 0, 0, -1, 0 } } };
    return r;
}

OskMat4 osk_mat4_look_at(OskVec3 eye, OskVec3 target, OskVec3 up)
{
    OskVec3 f = osk_v3_normalize(osk_v3_sub(target, eye));
    OskVec3 s = osk_v3_normalize(osk_v3_cross(f, up));
    OskVec3 u = osk_v3_cross(s, f);
    OskMat4 r = { { { s.x, s.y, s.z, -osk_v3_dot(s, eye) },
                    { u.x, u.y, u.z, -osk_v3_dot(u, eye) },
                    { -f.x, -f.y, -f.z, osk_v3_dot(f, eye) },
                    { 0, 0, 0, 1 } } };
    return r;
}

void osk_transform_points_3x4_scalar(OskVec3 *dst, const f32 *m, const OskVec3 *src, u32 n)
{
    for (u32 i = 0; i < n; i++) {
        f32 x = src[i].x, y = src[i].y, z = src[i].z;
        dst[i].x = m[0] * x + m[1] * y + m[2] * z + m[3];
        dst[i].y = m[4] * x + m[5] * y + m[6] * z + m[7];
        dst[i].z = m[8] * x + m[9] * y + m[10] * z + m[11];
    }
}

void osk_transform_points_3x4(OskVec3 *dst, const f32 *m, const OskVec3 *src, u32 n)
{
#if defined(__ARM_NEON)
    float32x4_t r0 = vld1q_f32(m), r1 = vld1q_f32(m + 4), r2 = vld1q_f32(m + 8);
    u32 blocks = n / 4;
    for (u32 b = 0; b < blocks; b++) {
        float32x4x3_t p = vld3q_f32(&src->x); /* x[4], y[4], z[4] */
        float32x4x3_t o;
        __builtin_prefetch(src + 16);
#define OSK_ROW(row)                                                             \
    vmlaq_lane_f32(vmlaq_lane_f32(vmlaq_lane_f32(vdupq_lane_f32(vget_high_f32(row), 1), \
                                                 p.val[0], vget_low_f32(row), 0), \
                                  p.val[1], vget_low_f32(row), 1),               \
                   p.val[2], vget_high_f32(row), 0)
        o.val[0] = OSK_ROW(r0);
        o.val[1] = OSK_ROW(r1);
        o.val[2] = OSK_ROW(r2);
#undef OSK_ROW
        vst3q_f32(&dst->x, o);
        src += 4;
        dst += 4;
    }
    n &= 3u;
#endif
    osk_transform_points_3x4_scalar(dst, m, src, n);
}

OskQuat osk_quat_from_axis_angle(OskVec3 axis, f32 radians)
{
    OskVec3 a = osk_v3_normalize(axis);
    f32 s = sinf(radians * 0.5f);
    OskQuat q = { a.x * s, a.y * s, a.z * s, cosf(radians * 0.5f) };
    return q;
}

OskQuat osk_quat_mul(OskQuat a, OskQuat b)
{
    OskQuat q = { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
                  a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                  a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
                  a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
    return q;
}

OskQuat osk_quat_normalize(OskQuat q)
{
    f32 len = sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (len < 1e-20f)
        return osk_quat_identity();
    f32 s = 1.0f / len;
    OskQuat r = { q.x * s, q.y * s, q.z * s, q.w * s };
    return r;
}

OskQuat osk_quat_nlerp(OskQuat a, OskQuat b, f32 t)
{
    f32 dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    f32 sign = dot < 0 ? -1.0f : 1.0f;
    OskQuat q = { a.x + (b.x * sign - a.x) * t, a.y + (b.y * sign - a.y) * t,
                  a.z + (b.z * sign - a.z) * t, a.w + (b.w * sign - a.w) * t };
    return osk_quat_normalize(q);
}

OskVec3 osk_quat_rotate(OskQuat q, OskVec3 v)
{
    OskVec3 u = osk_v3(q.x, q.y, q.z);
    OskVec3 t = osk_v3_scale(osk_v3_cross(u, v), 2.0f);
    return osk_v3_add(osk_v3_add(v, osk_v3_scale(t, q.w)), osk_v3_cross(u, t));
}

OskAabb osk_aabb_transform(const OskAabb *b, const f32 *m)
{
    OskVec3 c = osk_v3_scale(osk_v3_add(b->min, b->max), 0.5f);
    OskVec3 e = osk_v3_scale(osk_v3_sub(b->max, b->min), 0.5f);
    OskVec3 nc, ne;
    osk_transform_points_3x4_scalar(&nc, m, &c, 1);
    ne.x = fabsf(m[0]) * e.x + fabsf(m[1]) * e.y + fabsf(m[2]) * e.z;
    ne.y = fabsf(m[4]) * e.x + fabsf(m[5]) * e.y + fabsf(m[6]) * e.z;
    ne.z = fabsf(m[8]) * e.x + fabsf(m[9]) * e.y + fabsf(m[10]) * e.z;
    OskAabb r = { osk_v3_sub(nc, ne), osk_v3_add(nc, ne) };
    return r;
}

OskSphere osk_sphere_from_aabb(const OskAabb *b)
{
    OskVec3 c = osk_v3_scale(osk_v3_add(b->min, b->max), 0.5f);
    OskSphere s = { c.x, c.y, c.z, osk_v3_length(osk_v3_sub(b->max, c)) };
    return s;
}

void osk_frustum_from_view_proj(OskFrustum *f, const OskMat4 *vp)
{
    for (int i = 0; i < 6; i++) {
        int row = i / 2;
        f32 sign = (i & 1) ? -1.0f : 1.0f;
        OskPlane p = { vp->m[3][0] + sign * vp->m[row][0], vp->m[3][1] + sign * vp->m[row][1],
                       vp->m[3][2] + sign * vp->m[row][2], vp->m[3][3] + sign * vp->m[row][3] };
        f32 len = sqrtf(p.nx * p.nx + p.ny * p.ny + p.nz * p.nz);
        if (len > 1e-20f) {
            f32 s = 1.0f / len;
            p.nx *= s;
            p.ny *= s;
            p.nz *= s;
            p.d *= s;
        }
        f->p[i] = p;
    }
}

int osk_frustum_test_sphere(const OskFrustum *f, const OskSphere *s)
{
    OskVec3 c = osk_v3(s->x, s->y, s->z);
    int inside = 1;
    for (int i = 0; i < 6; i++)
        inside &= osk_plane_distance(&f->p[i], c) >= -s->r;
    return inside;
}

int osk_frustum_test_aabb(const OskFrustum *f, const OskAabb *b)
{
    for (int i = 0; i < 6; i++) {
        const OskPlane *p = &f->p[i];
        /* corner furthest along the plane normal */
        OskVec3 v = osk_v3(p->nx >= 0 ? b->max.x : b->min.x, p->ny >= 0 ? b->max.y : b->min.y,
                           p->nz >= 0 ? b->max.z : b->min.z);
        if (osk_plane_distance(p, v) < 0)
            return 0;
    }
    return 1;
}

u32 osk_sphere_vs_frustum_x4_scalar(const OskFrustum *f, const OskSphere s[4])
{
    u32 mask = 0;
    for (int i = 0; i < 4; i++)
        mask |= (u32)osk_frustum_test_sphere(f, &s[i]) << i;
    return mask;
}

#if defined(__ARM_NEON)
static inline u32 cull4(const OskFrustum *f, const OskSphere *s)
{
    float32x4x4_t v = vld4q_f32(&s->x); /* x[4], y[4], z[4], r[4] */
    float32x4_t neg_r = vnegq_f32(v.val[3]);
    uint32x4_t inside = vdupq_n_u32(0xffffffffu);
    for (int i = 0; i < 6; i++) {
        float32x4_t plane = vld1q_f32(&f->p[i].nx);
        float32x4_t d = vdupq_lane_f32(vget_high_f32(plane), 1);
        d = vmlaq_lane_f32(d, v.val[0], vget_low_f32(plane), 0);
        d = vmlaq_lane_f32(d, v.val[1], vget_low_f32(plane), 1);
        d = vmlaq_lane_f32(d, v.val[2], vget_high_f32(plane), 0);
        inside = vandq_u32(inside, osk_vcgeq_f32(d, neg_r));
    }
    static const uint32_t bits[4] = { 1, 2, 4, 8 };
    uint32x4_t m = vandq_u32(inside, vld1q_u32(bits));
    uint32x2_t h = vorr_u32(vget_low_u32(m), vget_high_u32(m));
    return vget_lane_u32(h, 0) | vget_lane_u32(h, 1);
}
#endif

u32 osk_sphere_vs_frustum_x4(const OskFrustum *f, const OskSphere s[4])
{
#if defined(__ARM_NEON)
    return cull4(f, s);
#else
    return osk_sphere_vs_frustum_x4_scalar(f, s);
#endif
}

u32 osk_frustum_cull_spheres(const OskFrustum *f, const OskSphere *s, u32 n, u8 *visible)
{
    u32 count = 0, i = 0;
#if defined(__ARM_NEON)
    for (; i + 4 <= n; i += 4) {
        __builtin_prefetch(s + i + 12);
        u32 mask = cull4(f, s + i);
        for (u32 k = 0; k < 4; k++) {
            u32 bit = (mask >> k) & 1u;
            visible[i + k] = (u8)bit;
            count += bit;
        }
    }
#endif
    for (; i < n; i++) {
        u32 bit = (u32)osk_frustum_test_sphere(f, &s[i]);
        visible[i] = (u8)bit;
        count += bit;
    }
    return count;
}
