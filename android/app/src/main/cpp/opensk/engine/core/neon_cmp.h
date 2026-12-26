/* T-NEON2: float NEON compares that stay in NEON on the Vita.
 *
 * VitaSDK GCC 15 arm_neon.h implements vcgtq_f32 / vcgeq_f32 / vcltq_f32 / vcleq_f32 (and the 64-bit forms) as GNU
 * vector compares ((uint32x4_t)(a > b)). Without -ffast-math, ARMv7 NEON is not IEEE (denormals flush to zero), so
 * GCC scalarises them: per lane a vcmpe.f32 + vmrs APSR_nzcv + conditional move, and every vmrs drains the decoupled
 * NEON/VFP pipeline on the Cortex-A9 (HARDWARE: the T-NEON cpu_skin kernel ran at 1.68 us/vertex). These wrappers
 * emit the real vcgt/vcge.f32 instruction on 32-bit ARM GCC; elsewhere (AArch64 host, clang, -ffast-math) they are
 * the plain intrinsics. The only semantic difference on the Vita is NEON's flush-to-zero of denormal inputs, which
 * none of the callers can observe (frustum distances, squared lengths, edge functions). */
#ifndef OSK_CORE_NEON_CMP_H
#define OSK_CORE_NEON_CMP_H

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include <arm_neon.h>

#if defined(__arm__) && defined(__GNUC__) && !defined(__clang__) && !defined(__FAST_MATH__)
static inline __attribute__((always_inline)) uint32x4_t osk_vcgtq_f32(float32x4_t a, float32x4_t b) {
    uint32x4_t r;
    __asm__("vcgt.f32 %q0, %q1, %q2" : "=w"(r) : "w"(a), "w"(b));
    return r;
}
static inline __attribute__((always_inline)) uint32x4_t osk_vcgeq_f32(float32x4_t a, float32x4_t b) {
    uint32x4_t r;
    __asm__("vcge.f32 %q0, %q1, %q2" : "=w"(r) : "w"(a), "w"(b));
    return r;
}
#else
static inline uint32x4_t osk_vcgtq_f32(float32x4_t a, float32x4_t b) { return vcgtq_f32(a, b); }
static inline uint32x4_t osk_vcgeq_f32(float32x4_t a, float32x4_t b) { return vcgeq_f32(a, b); }
#endif
/* a < b == b > a, a <= b == b >= a */
static inline __attribute__((always_inline)) uint32x4_t osk_vcltq_f32(float32x4_t a, float32x4_t b) {
    return osk_vcgtq_f32(b, a);
}
static inline __attribute__((always_inline)) uint32x4_t osk_vcleq_f32(float32x4_t a, float32x4_t b) {
    return osk_vcgeq_f32(b, a);
}

#endif /* NEON */
#endif
