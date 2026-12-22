// The beast races' tails (osk/tails.h) for osk-anim.
#pragma once
#include <osk/types.h>

#include <string>
#include <vector>

namespace oskanim {
class HkxBsa;
// Which tail clip goes with a body clip, by their names without folder and extension ("" = none, the idle one plays);
// *hold: its last pose. has(name): the game has a tail clip of that name.
std::string tail_clip_for(const std::string &body, bool (*has)(void *, const std::string &), void *user, bool *hold);
// osk-anim tails <Animations.bsa> <out.osk> <pak with the body clips and skeletons>...
int cmd_tails(const HkxBsa &bsa, const char *out, const std::vector<std::string> &paks);
}  // namespace oskanim
