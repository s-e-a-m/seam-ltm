// seam-host — 32-bit float WAV writer (format 3, interleaved). SDK-free.
#pragma once

#include <string>
#include <vector>

namespace seamhost {

// All channels must have the same length. false, with `error`, on failure.
bool writeWav(const std::string& path, const std::vector<std::vector<float>>& channels,
              double rate, std::string& error);

} // namespace seamhost
