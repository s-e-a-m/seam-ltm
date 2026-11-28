// seam_subhp.h: the high-pass for a subwoofer (plan 3 of the hub).
// Agreement with a lone Svf is checked within 1e-12, not bit for bit: an
// optimiser may round one fused multiply-add differently when the same tick
// is inlined in two places (seen in Release). Exact equality is kept where it
// is the claim itself: the identities, and the engine against BASTOOGE.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_subhp.h"
#include <cmath>

using namespace Seam::subhp;

TEST_CASE("subhp: off is the exact identity") {
    SubHighpass s; s.prepare(48000.0);
    CHECK_FALSE(s.on());
    for (int i = 0; i < 4096; ++i) { const double x = std::sin(0.01 * i) + (i == 7); CHECK(s.tick(x) == x); }
}

TEST_CASE("subhp: on is LR4") {
    SubHighpass s; s.set(true, 80.0); s.prepare(48000.0);
    Seam::Svf a, b;
    a.design(48000.0, Seam::Svf::Type::Highpass, 80.0, std::sqrt(0.5));
    b.design(48000.0, Seam::Svf::Type::Highpass, 80.0, std::sqrt(0.5));
    for (int i = 0; i < 8192; ++i) { const double x = i == 0 ? 1.0 : 0.0; CHECK(std::fabs(s.tick(x) - b.tick(a.tick(x))) < 1e-12); }
}

TEST_CASE("subhp: -6 dB at the cut") {
    const double fs = 48000.0, w = 2.0 * M_PI * 80.0 / fs;
    SubHighpass s; s.set(true, 80.0); s.prepare(fs);
    double peak = 0.0;
    for (int i = 0; i < 4 * 48000; ++i) {
        const double y = s.tick(std::sin(w * i));
        if (i > 3 * 48000) peak = std::max(peak, std::fabs(y));
    }
    CHECK(peak == doctest::Approx(0.5).epsilon(0.01));
}

TEST_CASE("subhp: switching on is a 20 ms crossfade") {
    SubHighpass s; s.prepare(48000.0);
    s.set(true, 80.0);
    int full = -1;
    for (int i = 0; i < 4800 && full < 0; ++i) { s.tick(0.0); if (s.weight() == 1.0) full = i + 1; }
    CHECK(full >= 960 - 16);
    CHECK(full <= 960 + 16);
}

TEST_CASE("subhp: frequency clamped, NaN is the default") {
    SubHighpass s;
    s.set(true, 1000.0); CHECK(s.targetHz() == kHzMax);
    s.set(true, 5.0);    CHECK(s.targetHz() == kHzMin);
    s.set(true, std::nan("")); CHECK(s.targetHz() == kHzDefault);
}
