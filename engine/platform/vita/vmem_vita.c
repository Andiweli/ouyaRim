#include "platform/vmem_os.h"
#include "core/log.h"

#include <psp2/kernel/sysmem.h>

OskResult osk_vmem_os_alloc(OskVmemType type, size_t rounded, void **base, s32 *uid)
{
    static const SceKernelMemBlockType types[OSK_VMEM_TYPE_COUNT] = {
        SCE_KERNEL_MEMBLOCK_TYPE_USER_RW,
        SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
        SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW,
        SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW
    };
    static const char *const names[OSK_VMEM_TYPE_COUNT] = {
        "osk_main", "osk_main_nc", "osk_cdram", "osk_phycont"
    };
    SceUID id = sceKernelAllocMemBlock(names[type], types[type], rounded, NULL);
    if (id < 0) {
        OSK_LOGE("vmem: %s alloc of %lu bytes failed 0x%08x", names[type],
                 (unsigned long)rounded, (unsigned)id);
        return OSK_ERR_NOMEM;
    }
    int rc = sceKernelGetMemBlockBase(id, base);
    if (rc < 0) {
        sceKernelFreeMemBlock(id);
        OSK_LOGE("vmem: GetMemBlockBase failed 0x%08x", (unsigned)rc);
        return OSK_ERR_GENERIC;
    }
    *uid = id;
    return OSK_OK;
}

void osk_vmem_os_free(void *base, s32 uid)
{
    (void)base;
    sceKernelFreeMemBlock(uid);
}

OskResult osk_vmem_query_free(OskVmemFree *out)
{
    SceKernelFreeMemorySizeInfo info;
    info.size = sizeof info;
    int rc = sceKernelGetFreeMemorySize(&info);
    if (rc < 0) {
        out->user = out->cdram = out->phycont = 0;
        return OSK_ERR_GENERIC;
    }
    out->user = (u32)info.size_user;
    out->cdram = (u32)info.size_cdram;
    out->phycont = (u32)info.size_phycont;
    return OSK_OK;
}
