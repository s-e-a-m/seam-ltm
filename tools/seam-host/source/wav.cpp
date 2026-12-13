// seam-host — float WAV writer. See wav.h.
#include "wav.h"

#include <cstdint>
#include <fstream>

namespace seamhost {

namespace {
void u16(std::ofstream& f, uint16_t v) {
    const char b[2] = {char(v & 0xff), char(v >> 8)};
    f.write(b, 2);
}
void u32(std::ofstream& f, uint32_t v) {
    const char b[4] = {char(v & 0xff), char(v >> 8 & 0xff), char(v >> 16 & 0xff), char(v >> 24)};
    f.write(b, 4);
}
} // namespace

bool writeWav(const std::string& path, const std::vector<std::vector<float>>& channels,
              double rate, std::string& error) {
    const uint16_t nch = uint16_t(channels.size());
    const size_t frames = channels.empty() ? 0 : channels[0].size();
    for (auto& c : channels)
        if (c.size() != frames) {
            error = "channels of different length for " + path;
            return false;
        }
    const uint32_t dataBytes = uint32_t(frames * nch * 4);
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) {
        error = "cannot write " + path;
        return false;
    }
    f.write("RIFF", 4);
    u32(f, 4 + 8 + 16 + 8 + dataBytes);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    u32(f, 16);
    u16(f, 3); // IEEE float
    u16(f, nch);
    u32(f, uint32_t(rate));
    u32(f, uint32_t(rate) * nch * 4);
    u16(f, uint16_t(nch * 4));
    u16(f, 32);
    f.write("data", 4);
    u32(f, dataBytes);
    for (size_t k = 0; k < frames; ++k)
        for (auto& c : channels) // little-endian host (macOS on x86_64/arm64)
            f.write(reinterpret_cast<const char*>(&c[k]), 4);
    f.close();
    if (!f) {
        error = "cannot write " + path;
        return false;
    }
    return true;
}

} // namespace seamhost
