/* Kernel memory blocks. Sizes are rounded up to the type's granularity and charged to a mem tag;
 * a tag with a budget refuses allocations that would exceed it. GPU mapping (sceGxmMapMemory) is
 * done by gfx. Host: aligned heap memory with the same rounding. Thread safe. */
#ifndef OSK_PLATFORM_VMEM_H
#define OSK_PLATFORM_VMEM_H

#include "core/mem.h"

typedef enum OskVmemType {
    OSK_VMEM_MAIN_CACHED = 0,   /* USER_RW, 4 KiB granularity */
    OSK_VMEM_MAIN_UNCACHED_GPU, /* USER_RW_UNCACHE, 4 KiB */
    OSK_VMEM_CDRAM,             /* USER_CDRAM_RW (video memory), 256 KiB */
    OSK_VMEM_PHYCONT,           /* USER_MAIN_PHYCONT_NC_RW, uncached contiguous, 1 MiB */
    OSK_VMEM_TYPE_COUNT
} OskVmemType;

typedef struct OskVmemBlock {
    void *base;  /* NULL when not allocated */
    size_t size; /* rounded size */
    s32 uid;     /* SceUID of the memblock (host: 0) */
    u8 type;     /* OskVmemType */
    u8 tag;      /* OskMemTag */
} OskVmemBlock;

typedef struct OskVmemFree {
    u32 user, cdram, phycont; /* bytes, from sceKernelGetFreeMemorySize */
} OskVmemFree;

size_t osk_vmem_alignment(OskVmemType type);
size_t osk_vmem_round(OskVmemType type, size_t size);
/* Charged to OSK_MEM_CORE. */
OskResult osk_vmem_alloc(OskVmemType type, size_t size, OskVmemBlock *out);
OskResult osk_vmem_alloc_tagged(OskVmemType type, size_t size, OskMemTag tag, OskVmemBlock *out);
void osk_vmem_free(OskVmemBlock *block);
size_t osk_vmem_used(OskVmemType type);
/* OSK_ERR_UNSUPPORTED on host. */
OskResult osk_vmem_query_free(OskVmemFree *out);

#endif
