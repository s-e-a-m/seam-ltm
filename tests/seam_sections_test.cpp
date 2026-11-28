// seam_sections.h: calibration sections, their cascade, and the crossfaded
// swap of a calibration block (plan 3 of the hub, the decoder engine).
// Agreement with a lone Svf is checked within 1e-12, not bit for bit: an
// optimiser may round one fused multiply-add differently when the same tick
// is inlined in two places (seen in Release). Exact equality is kept where it
// is the claim itself: the identities, and the engine against BASTOOGE.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_sections.h"
#include <cmath>
#include <limits>

using namespace Seam::sections;

static Set one(Type t, double hz, double q, double g) {
    Set s; s.count = 1; s.s[0] = {t, hz, q, g}; return s;
}

TEST_CASE("sanitize: bad sections dropped, the rest kept in order") {
    Set in; in.count = 6;
    in.s[0] = {Type::Peak, 111.0, 2.0, -6.0};
    in.s[1] = {(Type)0, 200.0, 1.0, 1.0};
    in.s[2] = {(Type)7, 200.0, 1.0, 1.0};
    in.s[3] = {Type::LowShelf, std::numeric_limits<double>::quiet_NaN(), 0.7, 3.0};
    in.s[4] = {Type::Peak, 400.0, 0.0, 3.0};
    in.s[5] = {Type::HighShelf, 16000.0, 50.0, 40.0};
    const Set out = sanitize(in);
    REQUIRE(out.count == 2);
    CHECK(out.s[0].type == Type::Peak);
    CHECK(out.s[0].hz == 111.0);
    CHECK(out.s[1].type == Type::HighShelf);
    CHECK(out.s[1].q == 20.0);
    CHECK(out.s[1].gainDb == 24.0);
}

TEST_CASE("sanitize: count clamped to kMax") {
    Set in; in.count = 40;
    for (int i = 0; i < kMax; ++i) in.s[i] = {Type::Peak, 100.0 + i, 1.0, 1.0};
    CHECK(sanitize(in).count == kMax);
    in.count = -3;
    CHECK(sanitize(in).count == 0);
}

TEST_CASE("cascade: empty is the exact identity") {
    Cascade c; c.design(Set{}, 48000.0);
    CHECK(c.empty());
    for (int i = 0; i < 100; ++i) { const double x = std::sin(0.1 * i); CHECK(c.tick(x) == x); }
}

TEST_CASE("cascade: a peak is an Svf bell") {
    Cascade c; c.design(one(Type::Peak, 111.0, 2.0, -6.0), 48000.0);
    Seam::Svf b; b.design(48000.0, Seam::Svf::Type::Bell, 111.0, 2.0, -6.0);
    for (int i = 0; i < 4096; ++i) { const double x = i == 0 ? 1.0 : 0.0; CHECK(std::fabs(c.tick(x) - b.tick(x)) < 1e-12); }
}

TEST_CASE("sections: frequency clamped below Nyquist") {
    Cascade c; c.design(one(Type::HighShelf, 20000.0, 0.7, 18.0), 44100.0);
    uint32_t r = 3; double in2 = 0.0, out2 = 0.0;
    for (int i = 0; i < 44100; ++i) {
        r = r * 1664525u + 1013904223u;
        const double x = (double)(r >> 8) / 8388608.0 - 1.0;
        const double y = c.tick(x);
        REQUIRE(std::isfinite(y));
        in2 += x * x; out2 += y * y;
    }
    CHECK(std::sqrt(out2 / in2) < 20.0);
}

TEST_CASE("calblock: the crossfade has no step") {
    const double fs = 48000.0, w = 2.0 * M_PI * 100.0 / fs;
    CalBlock b; b.prepare(fs);
    const Set target = one(Type::Peak, 111.0, 2.0, -6.0);
    Cascade lone;
    double prev = 0.0, worst = 0.0;
    const int swapAt = 4800, n = 48000;
    const double sineStep = 2.0 * std::sin(w / 2.0);   // max |x[n] - x[n-1]|
    for (int i = 0; i < n; ++i) {
        if (i == swapAt) { b.setTarget(target); lone.design(target, fs); }
        const double x = std::sin(w * i);
        const double y = b.tick(x);
        const double yl = i >= swapAt ? lone.tick(x) : 0.0;
        if (i > 0) worst = std::max(worst, std::fabs(y - prev));
        prev = y;
        if (i >= swapAt + 2400) { INFO("sample " << i); REQUIRE(std::fabs(y - yl) < 1e-12); }
    }
    CHECK(worst < 1.2 * sineStep);
    CHECK_FALSE(b.fading());
}

TEST_CASE("calblock: the latest waiting set wins") {
    CalBlock b; b.prepare(48000.0);
    b.setTarget(one(Type::Peak, 100.0, 1.0, 1.0));
    CHECK(b.fading());
    b.setTarget(one(Type::Peak, 200.0, 1.0, 1.0));
    b.setTarget(one(Type::Peak, 300.0, 1.0, 1.0));
    for (int i = 0; i < 2 * 2400 + 10; ++i) b.tick(0.0);
    CHECK_FALSE(b.fading());
    REQUIRE(b.current().count == 1);
    CHECK(b.current().s[0].hz == 300.0);
}

TEST_CASE("calblock: prepare installs the current set at once") {
    CalBlock b; b.prepare(48000.0);
    b.setTarget(one(Type::Peak, 1000.0, 1.0, 6.0));
    for (int i = 0; i < 3000; ++i) b.tick(0.0);
    b.prepare(48000.0);
    CHECK_FALSE(b.fading());
    Cascade c; c.design(one(Type::Peak, 1000.0, 1.0, 6.0), 48000.0);
    for (int i = 0; i < 512; ++i) { const double x = i == 0 ? 1.0 : 0.0; CHECK(std::fabs(b.tick(x) - c.tick(x)) < 1e-12); }
}

// Final review of plan 3: a host that re-sends the same state while playing
// (a preset recalled again, a project reloaded) must not fade through a cold
// cascade, which swells a narrow low section by up to 13 dB.
TEST_CASE("calblock: the same set re-sent changes nothing") {
    const double fs = 48000.0, w = 2.0 * M_PI * 50.0 / fs;
    for (const Set& s : {one(Type::Peak, 50.0, 20.0, -24.0), Set{}}) {
        CalBlock a, b;
        a.setTarget(s); b.setTarget(s);
        a.prepare(fs); b.prepare(fs);
        bool same = true;
        for (int i = 0; i < 48000; ++i) {
            if (i == 24000) b.setTarget(s);
            const double x = std::sin(w * i);
            if (a.tick(x) != b.tick(x)) same = false;
        }
        CHECK(same);
        CHECK_FALSE(b.fading());
    }
}

TEST_CASE("calblock: the same set re-sent during a fade keeps that fade") {
    CalBlock b; b.prepare(48000.0);
    const Set s = one(Type::Peak, 100.0, 1.0, 3.0);
    b.setTarget(s);
    for (int i = 0; i < 1000; ++i) b.tick(0.0);
    b.setTarget(s);                     // same as the target being faded to
    for (int i = 0; i < 1400 + 1; ++i) b.tick(0.0);
    CHECK_FALSE(b.fading());            // ended on time: no second fade queued
}

// Plan 4: a calibration set carries a broadband gain, the headroom offset of
// the common block (spec, Design 5, *The fit*: "normalised so its highest
// gain is 0 dB"). It is part of the set, so it crossfades with it.
TEST_CASE("sections: block gain") {
    Set g; g.gainDb = -6.0;
    CalBlock b; b.setTarget(g); b.prepare(48000.0);
    CHECK(std::fabs(b.tick(1.0) - std::pow(10.0, -6.0 / 20.0)) < 1e-15);
    Set a; Set c; c.gainDb = -0.5;
    CHECK(same(a, a));
    CHECK_FALSE(same(a, c));
    Set wild; wild.gainDb = 1e9;
    CHECK(sanitize(wild).gainDb == 24.0);
    wild.gainDb = std::numeric_limits<double>::quiet_NaN();
    CHECK(sanitize(wild).gainDb == 0.0);
}

TEST_CASE("calibration: gain change crossfades") {
    CalBlock b; b.prepare(48000.0);
    Set g; g.gainDb = -12.0;
    b.setTarget(g);
    const double lo = std::pow(10.0, -12.0 / 20.0);
    const double slope = (1.0 - lo) / 2400.0;
    double prev = 1.0;
    for (int i = 0; i < 3000; ++i) {
        const double y = b.tick(1.0);
        CHECK(y <= prev + 1e-15);
        CHECK(prev - y <= slope + 1e-12);
        prev = y;
    }
    CHECK(std::fabs(prev - lo) < 1e-12);
}
