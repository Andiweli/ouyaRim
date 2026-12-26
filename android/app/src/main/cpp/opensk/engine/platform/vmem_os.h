/* PRIVATE: per-platform half of vmem. */
#ifndef OSK_PLATFORM_VMEM_OS_H
#define OSK_PLATFORM_VMEM_OS_H

#include "platform/vmem.h"

OskResult osk_vmem_os_alloc(OskVmemType type, size_t rounded, void **base, s32 *uid);
void osk_vmem_os_free(void *base, s32 uid);

#endif
