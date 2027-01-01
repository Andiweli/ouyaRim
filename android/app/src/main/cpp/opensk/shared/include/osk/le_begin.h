/* What follows, up to le_end.h, lies in files as little-endian: a big-endian CPU swaps each number as it reads a field.
 * (No include guard: used once in every header of a file format, after its own includes.) */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
#pragma scalar_storage_order little-endian
#endif
