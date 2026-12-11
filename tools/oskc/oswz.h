// LZ4 block packer for osk/oswz.h.
#pragma once
#include <vector>

#include <osk/types.h>

std::vector<u8> lz4_pack(const u8 *in, size_t size);
std::vector<u8> oswz_pack(const std::vector<u8> &oswf);  // header + block
