#include "platform/vmem.h"
#include "platform/vmem_os.h"
#include "core/log.h"

#include <stdatomic.h>

static atomic_size_t s_used[OSK_VMEM_TYPE_COUNT];

size_t osk_vmem_alignment(OskVmemType type)
{
    switch (type) {
    case OSK_VMEM_CDRAM: return 256u * 1024u;
    case OSK_VMEM_PHYCONT: return 1024u * 1024u;
    default: return 4096u;
    }
}

size_t osk_vmem_round(OskVmemType type, size_t size)
{
    size_t a = osk_vmem_alignment(type);
    return OSK_ALIGN_UP(size, a);
}

OskResult osk_vmem_alloc_tagged(OskVmemType type, size_t size, OskMemTag tag, OskVmemBlock *out)
{
    out->base = NULL;
    out->size = 0;
    out->uid = -1;
    out->type = (u8)type;
    out->tag = (u8)tag;
    if ((unsigned)type >= OSK_VMEM_TYPE_COUNT || !size || size > 0x40000000u)
        return OSK_ERR_GENERIC;
    size_t rounded = osk_vmem_round(type, size);
    if (osk_mem_try_reserve(tag, rounded) != OSK_OK) {
        OSK_LOGE("vmem: %lu bytes exceed the budget of tag %s", (unsigned long)rounded,
                 osk_mem_tag_name(tag));
        return OSK_ERR_NOMEM;
    }
    OskResult r = osk_vmem_os_alloc(type, rounded, &out->base, &out->uid);
    if (r != OSK_OK) {
        osk_mem_track(tag, -(ptrdiff_t)rounded);
        out->base = NULL;
        return r;
    }
    out->size = rounded;
    atomic_fetch_add(&s_used[type], rounded);
    return OSK_OK;
}

OskResult osk_vmem_alloc(OskVmemType type, size_t size, OskVmemBlock *out)
{
    return osk_vmem_alloc_tagged(type, size, OSK_MEM_CORE, out);
}

void osk_vmem_free(OskVmemBlock *block)
{
    if (!block || !block->base)
        return;
    osk_vmem_os_free(block->base, block->uid);
    atomic_fetch_sub(&s_used[block->type], block->size);
    osk_mem_track((OskMemTag)block->tag, -(ptrdiff_t)block->size);
    block->base = NULL;
    block->size = 0;
    block->uid = -1;
}

size_t osk_vmem_used(OskVmemType type)
{
    return atomic_load(&s_used[type]);
}
