// Sound metadata from the plugins: SNDR/SOPM/SNCT/SOUN descriptors and the INFO -> quest mapping used
// to select voice files.
#pragma once

#include <osk/audio.h>
#include "esm_reader.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace oskaud {

struct SoundDescriptor {
    OskSoundDesc d{};
    std::string editor_id;
    std::vector<std::string> files;  // normalised data-relative paths ("sound/fx/...")
};

struct SoundRecords {
    std::vector<SoundDescriptor> descriptors;  // sorted by form id
    std::vector<std::pair<u32, u32>> aliases;  // SOUN form id -> SNDR form id
    // (plugin load index << 24 | local id) of INFO -> quest editor id
    std::unordered_map<u32, std::string> info_quest;
    // issue #4: editor ids (lower case) of the default voice types (VTCK) of the playable races: the player's voice
    std::vector<std::string> player_voice_types;
};

// "data\\Sound\\FX\\a.wav" or "fx/a.wav" -> "sound/fx/a.wav"; "music/..." is kept.
std::string normalize_sound_path(const std::string &in);

SoundRecords read_sound_records(const osk::esm::LoadOrder &lo);

// Serialises the bank. Descriptor files for which `exists` returns false are dropped.
std::vector<u8> build_sound_bank(const SoundRecords &r, bool (*exists)(void *, const std::string &), void *user,
                                 size_t *missing_files);

}  // namespace oskaud
