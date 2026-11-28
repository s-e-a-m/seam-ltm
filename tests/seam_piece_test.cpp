// seam_piece.h: the piece/room block, eight sections set by hand that glide
// (plan 3 of the hub, the decoder engine).
// Agreement with a lone Svf is checked within 1e-12, not bit for bit: an
// optimiser may round one fused multiply-add differently when the same tick
// is inlined in two places (seen in Release). Exact equality is kept where it
// is the claim itself: the identities, and the engine against BASTOOGE.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_piece.h"
#include <cmath>

using namespace Seam::piece;
using Seam::sections::Type;

namespace {
struct Brown {   // white noise through a one-pole: a signal whose steps mean something
    uint32_t s = 11; double y = 0.0;
    double next() { s = s * 1664525u + 1013904223u; y = 0.95 * y + 0.05 * ((double)(s >> 8) / 8388608.0 - 1.0); return y; }
};
PieceSection sec(bool on, Type t, double hz, double q, double g) {
    PieceSection p; p.on = on; p.type = t; p.hz = hz; p.q = q; p.gainDb = g; return p;
}
}

TEST_CASE("piece: all off is the exact identity") {
    PieceBlock b; b.prepare(48000.0);
    CHECK_FALSE(b.anyOn());
    Brown n;
    for (int i = 0; i < 4096; ++i) { const double x = n.next(); CHECK(b.tick(x) == x); }
}

TEST_CASE("piece: prepare snaps to the targets") {
    PieceBlock b;
    b.setTarget(3, sec(true, Type::Peak, 1000.0, 1.0, 6.0));
    b.prepare(48000.0);
    CHECK(b.anyOn());
    CHECK(b.settled());
    Seam::Svf ref; ref.design(48000.0, Seam::Svf::Type::Bell, 1000.0, 1.0, 6.0);
    for (int i = 0; i < 4096; ++i) { const double x = i == 0 ? 1.0 : 0.0; CHECK(std::fabs(b.tick(x) - ref.tick(x)) < 1e-12); }
}

TEST_CASE("piece: type change is click-free") {
    const double fs = 48000.0;
    PieceBlock b;
    b.setTarget(0, sec(true, Type::Peak, 250.0, 1.0, 12.0));
    b.prepare(fs);
    Brown n;
    double prev = 0.0, before = 0.0, during = 0.0;
    for (int i = 0; i < 2 * 48000; ++i) {
        if (i == 48000) b.setTarget(0, sec(true, Type::LowShelf, 250.0, 1.0, 12.0));
        const double y = b.tick(n.next());
        const double d = std::fabs(y - prev);
        prev = y;
        if (i > 0 && i < 48000) before = std::max(before, d);
        if (i >= 48000) during = std::max(during, d);
    }
    CHECK(b.settled());
    CHECK(during <= 1.5 * before);
}

TEST_CASE("piece: off glides, then the section is skipped") {
    PieceBlock b;
    b.setTarget(5, sec(true, Type::HighShelf, 4000.0, 0.7, 6.0));
    b.prepare(48000.0);
    b.setTarget(5, sec(false, Type::HighShelf, 4000.0, 0.7, 6.0));
    Brown n;
    for (int i = 0; i < 9600; ++i) b.tick(n.next());   // 200 ms
    CHECK(b.settled());
    CHECK_FALSE(b.anyOn());
    for (int i = 0; i < 1024; ++i) { const double x = n.next(); CHECK(b.tick(x) == x); }
}

TEST_CASE("piece: gain automation glides") {
    const double fs = 48000.0;
    PieceBlock b;
    b.setTarget(2, sec(true, Type::Peak, 500.0, 2.0, 6.0));
    b.prepare(fs);
    b.setTarget(2, sec(true, Type::Peak, 500.0, 2.0, -6.0));
    int crossed = -1;
    for (int i = 0; i < 4800 && crossed < 0; ++i) {
        b.tick(0.0);
        if (b.runningGainDb(2) <= 0.0) crossed = i;
    }
    REQUIRE(crossed > 0);
    CHECK(crossed >= (int)(0.010 * fs));
    CHECK(crossed <= (int)(0.060 * fs));
}

TEST_CASE("piece: targets are clamped and NaN restores the default") {
    PieceBlock b;
    b.setTarget(0, sec(true, Type::Peak, 1e6, 100.0, 99.0));
    b.setTarget(1, sec(true, Type::Peak, std::nan(""), 1.0, 0.0));
    b.prepare(48000.0);
    CHECK(b.target(0).hz == kHzMax);
    CHECK(b.target(0).q == kQMax);
    CHECK(b.target(0).gainDb == kGainMax);
    CHECK(b.target(1).hz == kDefaultHz[1]);
}
