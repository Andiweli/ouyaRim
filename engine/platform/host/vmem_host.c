#include "platform/vmem_os.h"

#include <stdlib.h>

OskResult osk_vmem_os_alloc(OskVmemType type, size_t rounded, void **base, s32 *uid)
{
    if (posix_memalign(base, osk_vmem_alignment(type), rounded) != 0)
        return OSK_ERR_NOMEM;
    *uid = 0;
    return OSK_OK;
}

void osk_vmem_os_free(void *base, s32 uid)
{
    (void)uid;
    free(base);
}

OskResult osk_vmem_query_free(OskVmemFree *out)
{
    out->user = out->cdram = out->phycont = 0;
    return OSK_ERR_UNSUPPORTED;
}
