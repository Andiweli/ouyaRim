// LZ4 decoder (frame format 1.6 and its raw blocks) for the archives of Skyrim Special Edition. Decoding only, own code after
// the public format description, every read and write checked: a damaged archive gives an error, never a crash.
#pragma once

#include <osk/types.h>

#include <string>
#include <vector>

namespace oska {

// One raw block, written from out[at] on; out[0, at) may hold earlier blocks, matches reach back into them. `at` moves behind
// what was written, never past `size`. False when the block is damaged.
bool lz4_block(const u8 *src, size_t n, u8 *out, size_t &at, size_t size, std::string *err = nullptr);
// A whole frame that holds exactly `size` bytes. Checksums are skipped, not verified.
bool lz4_frame(const u8 *src, size_t n, size_t size, std::vector<u8> &out, std::string *err = nullptr);

}  // namespace oska
