#include "core/say.h"
static const char *as_it_is(const char *en) { return en; }
const char *(*osk_say)(const char *en) = as_it_is;
