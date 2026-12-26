#include "platform/platform.h"

#include <string.h>

const char *osk_platform_path(char *out, size_t out_size, const char *relative)
{
    const char *root = osk_data_root();
    size_t a = strlen(root), b = strlen(relative);
    if (a + b + 1 > out_size)
        return NULL;
    memcpy(out, root, a);
    memcpy(out + a, relative, b + 1);
    return out;
}
