/* See script_check.h. */
#include "script/script_check.h"

#include <stdlib.h>
#include <string.h>
#include <osk/le.h>

/* `count` rows of `row` bytes at `off` lie inside the payload, on a 4-byte boundary. */
static int table_in(u32 size, u32 off, u32 count, u32 row) {
    return !count || (!(off & 3u) && off <= size && count <= (size - off) / row);
}

/* A string that starts before this offset ends inside the payload. */
static u32 strings_end(const u8 *b, u32 size) {
    while (size && b[size - 1]) size--;
    return size;
}

const char *osk_scr_check_index(const void *payload, u32 size) {
    const u8 *b = (const u8 *)payload;
    const OskScrIndexHeader *h = (const OskScrIndexHeader *)payload;
    if (!b || size < sizeof *h || h->magic != OSK_SCR_MAGIC_INDEX || h->version != OSK_SCR_VERSION) return "header";
    if (!table_in(size, h->name_off_off, h->name_count, 4) || !table_in(size, h->name_hash_off, h->name_count, sizeof(OskScrNameHash)) ||
        !table_in(size, h->class_off, h->class_count, sizeof(OskScrClassDir)) || !table_in(size, h->native_off, h->native_count, sizeof(OskScrNative)))
        return "tables";
    const OskLeU32 *off = (const OskLeU32 *)(b + h->name_off_off);
    const u32 end = strings_end(b, size);
    const OskScrNameHash *t = (const OskScrNameHash *)(b + h->name_hash_off);
    for (u32 i = 0; i < h->name_count; i++)
        if (off[i].v >= end || t[i].id >= h->name_count) return "names";
    return NULL;
}

/* The fewest operands each opcode reads (OskScrOp's order). */
static const u8 kArgs[OSK_SCR_OP_COUNT] = {
    0, 3, 3, 3, 3, 3, 3, 3, 3, 3, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 1, 2, 2, 3, 2, 3, 1, 3, 3, 3, 2, 2, 3, 3, 4, 4, 3,
};

static int func_ok(const OskScrClassHeader *h, const u8 *b, const OskScrFunc *f) {
    const u32 *code = (const u32 *)(b + h->code_off) + f->code_start, n = f->code_words;
    u32 few[64]; /* one bit a word: an instruction begins there */
    u32 *at = n <= sizeof few * 8u ? few : (u32 *)malloc((n / 32u + 1u) * sizeof *at);
    if (!at) return 1; /* no memory to look closer: as before */
    memset(at, 0, at == few ? sizeof few : (n / 32u + 1u) * sizeof *at);
    int ok = 1;
    for (int pass = 0; ok && pass < 2; pass++)
        for (u32 i = 0; ok && i < n;) {
            const u32 op = code[i] & 0xFFu, argc = (code[i] >> 8) & 0xFFu, aux = code[i] >> 16, *a = &code[i + 1];
            if (pass) {
                const u32 jump = op == OSK_SCR_OP_JMP ? a[0] : op == OSK_SCR_OP_JMPT || op == OSK_SCR_OP_JMPF ? a[1] : 0;
                const u32 to = OSK_SCR_OPERAND_INDEX(jump);
                ok = to == n || (to < n && (at[to >> 5] >> (to & 31u) & 1u)); /* (0 when it does not jump: always a start) */
                i += 1 + argc;
                continue;
            }
            at[i >> 5] |= 1u << (i & 31u);
            ok = op < OSK_SCR_OP_COUNT && argc >= kArgs[op] && argc < n - i;
            for (u32 k = 0; ok && k < argc; k++) {
                const u32 kind = OSK_SCR_OPERAND_KIND(a[k]), x = OSK_SCR_OPERAND_INDEX(a[k]);
                if (kind == OSK_SCR_OPK_REG) ok = x < f->reg_count;
                else if (kind == OSK_SCR_OPK_CONST) ok = x < h->const_count;
            }
            if (ok && (op == OSK_SCR_OP_CAST || op == OSK_SCR_OP_CALLMETHOD || op == OSK_SCR_OP_PROPGET || op == OSK_SCR_OP_PROPSET ||
                       op == OSK_SCR_OP_ARRAY_CREATE || (op == OSK_SCR_OP_CALLNATIVE && aux)))
                ok = aux < h->type_count;
            i += 1 + argc;
        }
    if (at != few) free(at);
    return ok;
}

const char *osk_scr_check_class(const void *payload, u32 size) {
    const u8 *b = (const u8 *)payload;
    const OskScrClassHeader *h = (const OskScrClassHeader *)payload;
    if (!b || size < sizeof *h || h->magic != OSK_SCR_MAGIC_CLASS || h->version != OSK_SCR_VERSION || h->size > size) return "header";
    size = h->size;
    if (!table_in(size, h->var_off, h->var_count, sizeof(OskScrVar)) || !table_in(size, h->prop_off, h->prop_count, sizeof(OskScrProp)) ||
        !table_in(size, h->state_off, h->state_count, sizeof(OskScrState)) || !table_in(size, h->func_off, h->func_count, sizeof(OskScrFunc)) ||
        !table_in(size, h->const_off, h->const_count, sizeof(OskScrValue)) || !table_in(size, h->str_off, h->str_count, 4) ||
        !table_in(size, h->type_off, h->type_count, sizeof(OskScrTypeRef)) || !table_in(size, h->code_off, h->code_words, 4))
        return "tables";
    if ((u32)h->var_base + h->var_count > 0xFFFFu) return "variables";
    const OskScrTypeRef *t = (const OskScrTypeRef *)(b + h->type_off);
    for (u32 i = 0; i < h->type_count; i++)
        if (t[i].type >= OSK_SCR_T_COUNT || t[i].elem >= OSK_SCR_T_COUNT) return "types";
    const OskScrVar *v = (const OskScrVar *)(b + h->var_off);
    for (u32 i = 0; i < h->var_count; i++)
        if (v[i].type >= h->type_count || v[i].init.type > OSK_SCR_T_STRING) return "variables";
    const OskScrProp *p = (const OskScrProp *)(b + h->prop_off);
    for (u32 i = 0; i < h->prop_count; i++)
        if (p[i].type >= h->type_count || (p[i].getter != OSK_SCR_NONE && p[i].getter >= h->func_count) ||
            (p[i].setter != OSK_SCR_NONE && p[i].setter >= h->func_count))
            return "properties";
    const OskScrValue *c = (const OskScrValue *)(b + h->const_off);
    for (u32 i = 0; i < h->const_count; i++)
        if (c[i].type > OSK_SCR_T_BOOL) return "constants";
    const OskLeU32 *str = (const OskLeU32 *)(b + h->str_off);
    const u32 end = h->str_count ? strings_end(b, size) : 0;
    for (u32 i = 0; i < h->str_count; i++)
        if (str[i].v >= end) return "strings";
    const OskScrState *s = (const OskScrState *)(b + h->state_off);
    for (u32 i = 0; i < h->state_count; i++) {
        if (!table_in(size, s[i].method_off, s[i].method_count, sizeof(OskScrMethod))) return "states";
        const OskScrMethod *m = (const OskScrMethod *)(b + s[i].method_off);
        for (u32 k = 0; k < s[i].method_count; k++)
            if (m[k].func >= h->func_count) return "states";
    }
    const OskScrFunc *f = (const OskScrFunc *)(b + h->func_off);
    for (u32 i = 0; i < h->func_count; i++) {
        if (f[i].code_start > h->code_words || f[i].code_words > h->code_words - f[i].code_start || f[i].param_count > f[i].reg_count ||
            !table_in(size, f[i].reg_type_off, f[i].reg_count, 4))
            return "functions";
        const OskLeU32 *rt = (const OskLeU32 *)(b + f[i].reg_type_off);
        for (u32 k = 0; k < f[i].reg_count; k++)
            if (rt[k].v >= h->type_count) return "functions";
        if (!func_ok(h, b, &f[i])) return "code";
    }
    return NULL;
}

static int bound_value_ok(const u8 *b, u32 size, u32 end, const OskScrValue *v) {
    if (v->type >= OSK_SCR_T_COUNT) return 0;
    if (v->type == OSK_SCR_T_STRING) return v->v.u < end;
    if (v->type != OSK_SCR_T_ARRAY) return 1;
    if (!v->v.u || !table_in(size, v->v.u, 1, sizeof(OskScrBindArray))) return 0;
    const OskScrBindArray *a = (const OskScrBindArray *)(b + v->v.u);
    if (a->elem >= OSK_SCR_T_COUNT || !table_in(size, v->v.u + (u32)sizeof *a, a->count, sizeof(OskScrValue))) return 0;
    const OskScrValue *e = (const OskScrValue *)(a + 1);
    for (u32 i = 0; i < a->count; i++)
        if (e[i].type >= OSK_SCR_T_ARRAY || (e[i].type == OSK_SCR_T_STRING && e[i].v.u >= end)) return 0;
    return 1;
}

const char *osk_scr_check_bindings(const void *payload, u32 size) {
    const u8 *b = (const u8 *)payload;
    const OskScrBindHeader *h = (const OskScrBindHeader *)payload;
    if (!b || size < sizeof *h || h->magic != OSK_SCR_MAGIC_BIND || h->version != OSK_SCR_VERSION || h->size > size) return "header";
    if (!table_in(size, h->form_off, h->form_count, sizeof(OskScrBindForm))) return "forms";
    const u32 end = strings_end(b, size);
    const OskScrBindForm *f = (const OskScrBindForm *)(b + h->form_off);
    for (u32 i = 0; i < h->form_count; i++) {
        if (!table_in(size, f[i].attach_off, f[i].attach_count, sizeof(OskScrBindAttach)) ||
            !table_in(size, f[i].frag_off, f[i].frag_count, sizeof(OskScrBindFrag)))
            return "forms";
        const OskScrBindAttach *a = (const OskScrBindAttach *)(b + f[i].attach_off);
        for (u32 k = 0; k < f[i].attach_count; k++) {
            if (!table_in(size, a[k].prop_off, a[k].prop_count, sizeof(OskScrBindProp))) return "scripts";
            const OskScrBindProp *p = (const OskScrBindProp *)(b + a[k].prop_off);
            for (u32 j = 0; j < a[k].prop_count; j++)
                if (!bound_value_ok(b, size, end, &p[j].value)) return "values";
        }
    }
    return NULL;
}
