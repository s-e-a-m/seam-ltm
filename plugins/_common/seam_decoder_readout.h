//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_readout.h — the FOOTER readout of a decoder
//
// Four rows, BASTOOGE's three (bastooge_readout.h) with the body and the sub
// high-pass added, and a fourth for the hub:
//
//   W BELL 310 Hz · Q 0.92 · -2.9 dB
//   S.T.ONE · CUT 160 Hz · SUB OFF
//   NORMAL  |  TEST W  |  TEST X · BYPASS · DIPOLE WITHOUT HIGH-PASS
//   HUB bastone#1 · STONE 1  |  ... · STONE ? · UNDECLARED  |  HUB UNAVAILABLE
//
// The DSP numbers are the engine's, published by the audio thread after each
// block (the cut and the bell in force during a glide, not the parameter);
// the hub fields are the processor's. Each field is its own atomic: a read
// can mix two blocks, the next repaint is consistent. No VSTGUI here, so the
// copy is testable without the SDK.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_decoder.h"

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace Seam::decoder {

struct ReadoutValues {
    double cut = st::kMk2gCutDefault, f0 = 0.0, q = 0.0, gainDb = 0.0;
    int test = 0;
    bool bypass = false;
    int body = 1;
    bool subOn = false;
    double subHz = 80.0;
    int hub = 0;          // 0 unavailable, 1 registered
    uint32_t instance = 0, stone = 0;
};

struct Readout {
    std::atomic<double> cut{st::kMk2gCutDefault}, f0{0.0}, q{0.0}, gainDb{0.0}, subHz{80.0};
    std::atomic<int> test{0}, body{1}, hub{0};
    std::atomic<bool> bypass{false}, subOn{false};
    std::atomic<uint32_t> instance{0}, stone{0};

    // Audio thread (and setActive).
    void publish(const Engine& e) {
        const st::Bell b = e.bell();
        const auto r = std::memory_order_relaxed;
        cut.store(e.cut(), r); f0.store(b.f0, r); q.store(b.q, r); gainDb.store(b.gainDb, r);
        test.store((int)e.test(), r); bypass.store(e.bypass(), r); body.store((int)e.body(), r);
        subOn.store(e.subOn(), r); subHz.store(e.subHz(), r);
    }
    ReadoutValues load() const {
        const auto r = std::memory_order_relaxed;
        ReadoutValues v;
        v.cut = cut.load(r); v.f0 = f0.load(r); v.q = q.load(r); v.gainDb = gainDb.load(r);
        v.test = test.load(r); v.bypass = bypass.load(r); v.body = body.load(r);
        v.subOn = subOn.load(r); v.subHz = subHz.load(r);
        v.hub = hub.load(r); v.instance = instance.load(r); v.stone = stone.load(r);
        return v;
    }
};

// UTF-8; \xC2\xB7 is the middle dot.
inline void formatReadout(const ReadoutValues& v, char rows[4][96]) {
    std::snprintf(rows[0], 96, "W BELL %ld Hz \xC2\xB7 Q %.2f \xC2\xB7 %+.1f dB",
                  std::lround(v.f0), v.q, v.gainDb);
    const char* body = v.body == (int)st::Body::Stone ? "S.T.ONE" : "S.T.OOGE mk2g";
    if (v.subOn)
        std::snprintf(rows[1], 96, "%s \xC2\xB7 CUT %ld Hz \xC2\xB7 SUB %ld Hz", body,
                      std::lround(v.cut), std::lround(v.subHz));
    else
        std::snprintf(rows[1], 96, "%s \xC2\xB7 CUT %ld Hz \xC2\xB7 SUB OFF", body, std::lround(v.cut));
    static const char* kNames[5] = {"NORMAL", "TEST W", "TEST X", "TEST Y", "TEST Z"};
    const char* name = (v.test >= 0 && v.test <= 4) ? kNames[v.test] : kNames[0];
    const bool dipole = v.test >= (int)Test::X && v.test <= (int)Test::Z;
    if (!v.bypass)
        std::snprintf(rows[2], 96, "%s", name);
    else if (dipole)   // the cones take the bass unloaded
        std::snprintf(rows[2], 96, "%s \xC2\xB7 BYPASS \xC2\xB7 DIPOLE WITHOUT HIGH-PASS", name);
    else
        std::snprintf(rows[2], 96, "%s \xC2\xB7 BYPASS", name);
    if (v.hub == 0)
        std::snprintf(rows[3], 96, "HUB UNAVAILABLE");
    else if (v.stone == 0)
        std::snprintf(rows[3], 96, "HUB bastone#%u \xC2\xB7 STONE ? \xC2\xB7 UNDECLARED", (unsigned)v.instance);
    else
        std::snprintf(rows[3], 96, "HUB bastone#%u \xC2\xB7 STONE %u", (unsigned)v.instance, (unsigned)v.stone);
}

// One calibration section as the window lists it, the form in which it can be
// carried to an analogue circuit: PEAK 111 Hz · Q 2.00 · -6.0 dB.
inline void formatSection(const sections::Section& x, char* row, std::size_t n) {
    const char* t = x.type == sections::Type::LowShelf ? "LOW SHELF"
                  : x.type == sections::Type::HighShelf ? "HIGH SHELF" : "PEAK";
    std::snprintf(row, n, "%s %ld Hz \xC2\xB7 Q %.2f \xC2\xB7 %+.1f dB", t, std::lround(x.hz), x.q, x.gainDb);
}

} // namespace Seam::decoder
