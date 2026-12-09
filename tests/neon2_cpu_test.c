/* T-NEON2 CPU micro-optimisation tests (anim NEON blend/mat34/skin, quest refl_memo 256-entry + enable_gen). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "anim/anim.h"
#include "core/profile.h"
#include "core_check.h"
#include "gfx/gfx_merge.h"
#include "quest/quest.h"
#include "quest/quest_internal.h"
#include "script/script_vm.h"

static u32 s_rng = 0x13579BDFu;
static u32 xorshift32(void) {
    u32 x = s_rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    s_rng = x;
    return x;
}
static f32 randf(f32 lo, f32 hi) {
    return lo + (hi - lo) * ((f32)(xorshift32() & 0xFFFFFFu) / (f32)0x1000000u);
}

static void random_pose(OskAnimPose *p, u32 n) {
    memset(p, 0, sizeof *p);
    for (u32 i = 0; i < n; i++) {
        f32 qx = randf(-1.f, 1.f), qy = randf(-1.f, 1.f), qz = randf(-1.f, 1.f), qw = randf(-1.f, 1.f);
        f32 inv = 1.f / sqrtf(qx * qx + qy * qy + qz * qz + qw * qw + 1e-12f);
        p->qx[i] = qx * inv;
        p->qy[i] = qy * inv;
        p->qz[i] = qz * inv;
        p->qw[i] = qw * inv;
        p->tx[i] = randf(-200.f, 200.f);
        p->ty[i] = randf(-200.f, 200.f);
        p->tz[i] = randf(-200.f, 200.f);
        p->s[i] = randf(0.5f, 1.5f);
    }
}

static void test_anim_blend_and_skin(void) {
    static const u32 counts[] = {1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 63, 99};
    static const f32 weights[] = {0.0f, 0.25f, 0.5f, 0.73f, 1.0f};
    static OskAnimPose pa, pb, out_scalar, out_neon;
    f32 max_q_err = 0.f, max_t_err = 0.f, max_s_err = 0.f;

    for (u32 ci = 0; ci < sizeof counts / sizeof counts[0]; ci++) {
        u32 n = counts[ci];
        random_pose(&pa, n);
        random_pose(&pb, n);
        /* Force antipodal quaternion pair (dot < 0) and exact-same pair */
        if (n >= 2) {
            pb.qx[0] = -pa.qx[0]; pb.qy[0] = -pa.qy[0]; pb.qz[0] = -pa.qz[0]; pb.qw[0] = -pa.qw[0];
            pb.qx[1] = pa.qx[1];  pb.qy[1] = pa.qy[1];  pb.qz[1] = pa.qz[1];  pb.qw[1] = pa.qw[1];
        }
        for (u32 wi = 0; wi < sizeof weights / sizeof weights[0]; wi++) {
            f32 w = weights[wi];
            osk_anim_set_neon_opt(0);
            osk_anim_blend(&out_scalar, &pa, &pb, w, n);
            osk_anim_set_neon_opt(1);
            osk_anim_blend(&out_neon, &pa, &pb, w, n);
            /* Also test in-place aliasing out == a */
            OskAnimPose aliased = pa;
            osk_anim_blend(&aliased, &aliased, &pb, w, n);
            for (u32 i = 0; i < n; i++) {
                f32 eq = fmaxf(fmaxf(fabsf(out_neon.qx[i] - out_scalar.qx[i]), fabsf(out_neon.qy[i] - out_scalar.qy[i])),
                               fmaxf(fabsf(out_neon.qz[i] - out_scalar.qz[i]), fabsf(out_neon.qw[i] - out_scalar.qw[i])));
                f32 et = fmaxf(fabsf(out_neon.tx[i] - out_scalar.tx[i]),
                               fmaxf(fabsf(out_neon.ty[i] - out_scalar.ty[i]), fabsf(out_neon.tz[i] - out_scalar.tz[i])));
                f32 es = fabsf(out_neon.s[i] - out_scalar.s[i]);
                if (eq > max_q_err) max_q_err = eq;
                if (et > max_t_err) max_t_err = et;
                if (es > max_s_err) max_s_err = es;
                CHECK(eq < 1e-5f);
                CHECK(et < 1e-4f);
                CHECK(es < 1e-5f);
                CHECK(fabsf(aliased.qx[i] - out_neon.qx[i]) == 0.f);
                CHECK(fabsf(aliased.tx[i] - out_neon.tx[i]) == 0.f);
            }
        }
    }

    /* Build a synthetic 99-bone skeleton hierarchy (tree with branching depth <= 5) */
    enum { BONES = 99 };
    static OskSkelHeader sk_hdr;
    static s16 parents[BONES];
    static u16 pal[BONES];
    static OskAnimMat34 inv_bind[BONES], m_scalar[BONES], m_neon[BONES], s_scalar[BONES], s_neon[BONES];
    memset(&sk_hdr, 0, sizeof sk_hdr);
    sk_hdr.magic = OSK_SKEL_MAGIC;
    sk_hdr.version = OSK_SKEL_VERSION;
    sk_hdr.bone_count = BONES;
    for (u32 i = 0; i < BONES; i++) {
        parents[i] = (i == 0) ? -1 : (s16)((i - 1) / 3); /* branching tree, parent < child */
        pal[i] = (u16)((BONES - 1) - i); /* shuffled palette bone lookup */
        f32 qx = randf(-1.f, 1.f), qy = randf(-1.f, 1.f), qz = randf(-1.f, 1.f), qw = randf(-1.f, 1.f);
        f32 inv = 1.f / sqrtf(qx * qx + qy * qy + qz * qz + qw * qw + 1e-12f);
        qx *= inv; qy *= inv; qz *= inv; qw *= inv;
        f32 xx = qx * qx, yy = qy * qy, zz = qz * qz;
        f32 xy = qx * qy, xz = qx * qz, yz = qy * qz, wx = qw * qx, wy = qw * qy, wz = qw * qz;
        inv_bind[i][0] = 1 - 2 * (yy + zz); inv_bind[i][1] = 2 * (xy - wz);     inv_bind[i][2] = 2 * (xz + wy);     inv_bind[i][3] = randf(-50.f, 50.f);
        inv_bind[i][4] = 2 * (xy + wz);     inv_bind[i][5] = 1 - 2 * (xx + zz); inv_bind[i][6] = 2 * (yz - wx);     inv_bind[i][7] = randf(-50.f, 50.f);
        inv_bind[i][8] = 2 * (xz - wy);     inv_bind[i][9] = 2 * (yz + wx);     inv_bind[i][10] = 1 - 2 * (xx + yy); inv_bind[i][11] = randf(-50.f, 50.f);
    }
    OskAnimSkeleton sk;
    memset(&sk, 0, sizeof sk);
    sk.hdr = &sk_hdr;
    sk.bone_count = BONES;
    sk.parent = parents;

    random_pose(&pa, BONES);
    osk_anim_set_neon_opt(0);
    osk_anim_model_matrices(&sk, &pa, m_scalar);
    osk_anim_skin_matrices(m_scalar, pal, inv_bind, BONES, s_scalar);
    osk_anim_set_neon_opt(1);
    osk_anim_model_matrices(&sk, &pa, m_neon);
    osk_anim_skin_matrices(m_neon, pal, inv_bind, BONES, s_neon);

    f32 max_m_err = 0.f, max_skin_err = 0.f;
    for (u32 i = 0; i < BONES; i++) {
        for (u32 k = 0; k < 12; k++) {
            f32 em = fabsf(m_neon[i][k] - m_scalar[i][k]);
            f32 es = fabsf(s_neon[i][k] - s_scalar[i][k]);
            if (em > max_m_err) max_m_err = em;
            if (es > max_skin_err) max_skin_err = es;
            CHECK(em < 2e-3f);
            CHECK(es < 2e-3f);
        }
    }

    /* HOST microbenchmark: blend + model_matrices + skin_matrices (OFF vs ON) */
    const u32 iters = 50000;
    volatile f32 sink = 0.f;
    osk_anim_set_neon_opt(0);
    u64 t0 = osk_time_us();
    for (u32 it = 0; it < iters; it++) {
        osk_anim_blend(&out_scalar, &pa, &pb, 0.35f, BONES);
        osk_anim_model_matrices(&sk, &out_scalar, m_scalar);
        osk_anim_skin_matrices(m_scalar, pal, inv_bind, BONES, s_scalar);
        sink += s_scalar[BONES - 1][3];
    }
    u64 dt_off = osk_time_us() - t0;

    osk_anim_set_neon_opt(1);
    u64 t1 = osk_time_us();
    for (u32 it = 0; it < iters; it++) {
        osk_anim_blend(&out_neon, &pa, &pb, 0.35f, BONES);
        osk_anim_model_matrices(&sk, &out_neon, m_neon);
        osk_anim_skin_matrices(m_neon, pal, inv_bind, BONES, s_neon);
        sink += s_neon[BONES - 1][3];
    }
    u64 dt_on = osk_time_us() - t1;
    osk_anim_set_neon_opt(0);

    printf("T-NEON2 anim (%s, 99 bones): max err q=%.2e t=%.2e s=%.2e model=%.2e skin=%.2e\n",
           osk_anim_simd() ? "NEON" : "scalar", (double)max_q_err, (double)max_t_err, (double)max_s_err,
           (double)max_m_err, (double)max_skin_err);
    printf("BENCH HOST anim blend+model+skin (99 bones): OFF %.0f ns/char, ON %.0f ns/char (%.2fx) [sink=%.0f]\n",
           (double)dt_off * 1000.0 / iters, (double)dt_on * 1000.0 / iters,
           dt_on ? (double)dt_off / (double)dt_on : 0.0, (double)sink * 0.0);
}

static void test_quest_refl_cache_and_enable_gen(void) {
    /* Synthetic REFL table with 200 sorted refs */
    enum { NREFS = 200 };
    static u8 refl_buf[sizeof(OskRecTableHeader) + NREFS * 4 + NREFS * sizeof(OskRecRefLoc) + 64];
    memset(refl_buf, 0, sizeof refl_buf);
    OskRecTableHeader *h = (OskRecTableHeader *)refl_buf;
    h->magic = OSK_RECORDS_MAGIC;
    h->version = OSK_RECORDS_VERSION;
    h->rec_type = OSK_FOURCC('R', 'E', 'F', 'L');
    h->count = NREFS;
    h->row_size = sizeof(OskRecRefLoc);
    h->keys_offset = sizeof(OskRecTableHeader);
    h->rows_offset = h->keys_offset + NREFS * 4;
    h->lists_offset = h->rows_offset + NREFS * sizeof(OskRecRefLoc);
    u32 *keys = (u32 *)(refl_buf + h->keys_offset);
    OskRecRefLoc *rows = (OskRecRefLoc *)(refl_buf + h->rows_offset);
    for (u32 i = 0; i < NREFS; i++) {
        keys[i] = 0x00050000u + i * 17u;
        rows[i].base = 0x00010000u + i;
        rows[i].scale = 1.f;
        rows[i].pos[0] = (f32)i * 10.f;
    }

    /* Minimal valid empty OSCI script index (1 name: "") */
    static u8 idx_buf[256];
    memset(idx_buf, 0, sizeof idx_buf);
    OskScrIndexHeader *ih = (OskScrIndexHeader *)idx_buf;
    ih->magic = OSK_SCR_MAGIC_INDEX;
    ih->version = OSK_SCR_VERSION;
    ih->name_count = 1;
    ih->name_off_off = (u32)sizeof(OskScrIndexHeader);
    ih->name_hash_off = ih->name_off_off + 4u;
    ih->class_off = ih->name_hash_off + (u32)sizeof(OskScrNameHash);
    ih->native_off = ih->class_off;
    u32 str_off = ih->native_off;
    u32 *name_offs = (u32 *)(idx_buf + ih->name_off_off);
    name_offs[0] = str_off;
    OskScrNameHash *nh = (OskScrNameHash *)(idx_buf + ih->name_hash_off);
    nh[0].hash = osk_scr_name_hash("", 0);
    nh[0].id = 0;
    idx_buf[str_off] = 0;
    ih->size = str_off + 4u;

    static u8 vm_mem[256 * 1024];
    OskScriptConfig vcfg;
    memset(&vcfg, 0, sizeof vcfg);
    vcfg.mem = vm_mem;
    vcfg.mem_size = sizeof vm_mem;
    vcfg.max_classes = 32;
    vcfg.max_instances = 64;
    vcfg.max_stacks = 8;
    vcfg.stack_values = 64;
    vcfg.max_frames = 8;
    vcfg.max_events = 32;
    vcfg.max_timers = 32;
    vcfg.max_strings = 128;
    vcfg.max_arrays = 32;
    OskScriptVM *vm = osk_script_vm_create(&vcfg, idx_buf, ih->size);
    CHECK(vm != NULL);

    OskQuestConfig qcfg;
    osk_quest_default_config(&qcfg);
    qcfg.vm = vm;
    qcfg.tables.refl = refl_buf;
    qcfg.max_refs = 256;
    qcfg.max_values = 256;
    size_t qsz = osk_quest_sys_mem_size(&qcfg);
    void *qmem = malloc(qsz);
    CHECK(qmem != NULL);
    qcfg.mem = qmem;
    qcfg.mem_size = qsz;
    OskQuestSys *qs = osk_quest_sys_create(&qcfg);
    CHECK(qs != NULL);

    /* Compare 8-entry memo (OFF) vs 256-entry direct-mapped cache (ON) on a 64-ref working set */
    enum { WORK = 64, ROUNDS = 40 };
    osk_quest_set_refl_cache_opt(0);
    u32 h0a, m0a, h0b, m0b;
    osk_quest_refl_cache_stats(qs, &h0a, &m0a);
    for (u32 r = 0; r < ROUNDS; r++) {
        for (u32 i = 0; i < WORK; i++) {
            const OskRecRefLoc *got = osk_q_refl(qs, keys[i]);
            CHECK(got == &rows[i]);
        }
    }
    osk_quest_refl_cache_stats(qs, &h0b, &m0b);
    u32 hits_off = h0b - h0a, misses_off = m0b - m0a;

    osk_quest_set_refl_cache_opt(1);
    u32 h1a, m1a, h1b, m1b;
    osk_quest_refl_cache_stats(qs, &h1a, &m1a);
    for (u32 r = 0; r < ROUNDS; r++) {
        for (u32 i = 0; i < WORK; i++) {
            const OskRecRefLoc *got = osk_q_refl(qs, keys[i]);
            CHECK(got == &rows[i]);
        }
    }
    osk_quest_refl_cache_stats(qs, &h1b, &m1b);
    u32 hits_on = h1b - h1a, misses_on = m1b - m1a;
    osk_quest_set_refl_cache_opt(0);

    printf("T-NEON2 refl_memo (64-ref x %u): OFF hits=%u misses=%u (%.1f%%), ON hits=%u misses=%u (%.1f%%)\n",
           (unsigned)ROUNDS, hits_off, misses_off, 100.0 * hits_off / (hits_off + misses_off),
           hits_on, misses_on, 100.0 * hits_on / (hits_on + misses_on));
    CHECK(hits_on > hits_off);
    CHECK(misses_on < misses_off / 2);

    /* Verify enable_gen starts non-zero and bumps on enable/disable mutations & save load */
    u32 g0 = osk_quest_enable_gen(qs);
    CHECK(g0 >= 1u);
    osk_quest_item_taken(qs, keys[0], rows[0].base, 1, 0, 4);
    u32 g1 = osk_quest_enable_gen(qs);
    CHECK(g1 != g0);
    CHECK(osk_quest_ref_enable_state(qs, keys[0]) == OSK_QREF_DISABLED);

    /* Save + load must also bump enable_gen */
    static u8 save_buf[65536];
    u32 saved = osk_quest_save(qs, save_buf, sizeof save_buf);
    CHECK(saved > 0);
    CHECK(osk_quest_load(qs, save_buf, saved) == OSK_OK);
    u32 g2 = osk_quest_enable_gen(qs);
    CHECK(g2 != g1);

    osk_quest_sys_destroy(qs);
    osk_script_vm_destroy(vm);
    free(qmem);
}

static void test_merge_helpers(void) {
    u16 base_v = 0;
    CHECK(osk_merge_span_ok(1000, 1000, 100, 24, &base_v) && base_v == 0);
    CHECK(osk_merge_span_ok(1000, 1000 + 24 * 500, 100, 24, &base_v) && base_v == 500);
    CHECK(!osk_merge_span_ok(1000, 1008, 100, 24, &base_v));            /* misaligned to stride */
    CHECK(!osk_merge_span_ok(1000, 1000 + 24 * 65500, 100, 24, &base_v)); /* exceeds u16 vertex cap */
    CHECK(osk_merge_span_ok(1000, 1000 + 24 * 65436, 100, 24, &base_v) && base_v == 65436);

    static const u32 lens[] = {1, 3, 7, 8, 9, 15, 16, 17, 63, 257, 1024};
    static u16 src[1024], dst_neon[1024], dst_ref[1024];
    for (u32 li = 0; li < sizeof lens / sizeof lens[0]; li++) {
        u32 n = lens[li];
        for (u32 i = 0; i < n; i++) src[i] = (u16)(xorshift32() % 5000u);
        u16 bv = (u16)(li * 1337u + 17u);
        osk_merge_rebase_u16(dst_neon, src, n, bv);
        osk_merge_rebase_u16_scalar(dst_ref, src, n, bv);
        CHECK(memcmp(dst_neon, dst_ref, n * sizeof(u16)) == 0);
    }
    printf("T-NEON2 merge helpers (%s): rebase + span checks OK\n", OSK_MERGE_NEON ? "NEON" : "scalar");
}

int main(void) {
    test_anim_blend_and_skin();
    test_quest_refl_cache_and_enable_gen();
    test_merge_helpers();
    printf("neon2_cpu_test OK\n");
    return 0;
}
