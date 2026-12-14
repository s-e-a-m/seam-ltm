// seam_decoder_flat.h: the gains FLAT puts in place of the corrective blocks
// (#23, docs/superpowers/specs/2026-12-14-bastone-flat-design.md).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder_flat.h"
#include "seam_fit.h"
#include <cmath>

using namespace Seam;
namespace flat = Seam::decoder::flat;

namespace {
const double kFs = 48000.0;
sections::Set one(sections::Type t, double hz, double q, double g) {
    sections::Set s; s.count = 1; s.s[0] = {t, hz, q, g}; return s;
}
struct Pieces { piece::PieceSection p[piece::kSections]; };
st::Bell bell160() { return st::bodyBell(st::Body::Stone, 160.0); }
double db(double lin) { return 20.0 * std::log10(lin); }
}

TEST_CASE("flat: nothing to remove is exactly unity") {
    Pieces pc;
    const flat::Gains g = flat::gains(sections::Set{}, sections::Set{}, pc.p, bell160(), 160.0, kFs);
    CHECK(g.w == 1.0);
    CHECK(g.f == 1.0);
}

TEST_CASE("flat: a broadband gain is its own flat gain") {
    Pieces pc;
    sections::Set c; c.gainDb = -6.0;
    CHECK(std::fabs(flat::gains(sections::Set{}, c, pc.p, bell160(), 160.0, kFs).f - std::pow(10.0, -6.0 / 20.0)) < 1e-12);
    sections::Set d; d.gainDb = -3.0;
    const flat::Gains g = flat::gains(d, sections::Set{}, pc.p, bell160(), 160.0, kFs);
    CHECK(std::fabs(g.w - std::pow(10.0, -3.0 / 20.0)) < 1e-12);
    // The common block is empty and nothing changes the face's balance but W's
    // own gain, which FLAT already applies as w: f stays at unity.
    CHECK(std::fabs(g.f - 1.0) < 1e-12);
}

TEST_CASE("flat: the section power matches the fit's response") {
    const fit::Section s[3] = {{1, 406.0, 2.0, -2.0}, {2, 65.5, 0.7, -15.0}, {3, 16000.0, 0.7, 18.0}};
    for (const auto& x : s)
        for (double f : {20.0, 100.0, 1000.0, 9000.0, 19000.0}) {
            const flat::detail::Prepared p = flat::detail::prepare((int)x.type, x.hz, x.q, x.gainDb, kFs);
            const double mine = 10.0 * std::log10(flat::detail::power(p, std::tan(M_PI * f / kFs)));
            CHECK(std::fabs(mine - fit::sectionDb(x, f, kFs)) < 1e-9);
        }
}

TEST_CASE("flat: the difference block's mean is weighted by the bell") {
    Pieces pc;
    const st::Bell b = bell160();
    const sections::Set atBell = one(sections::Type::Peak, b.f0, 2.0, 6.0);
    const sections::Set far = one(sections::Type::Peak, 5000.0, 2.0, 6.0);
    const double wa = flat::gains(atBell, sections::Set{}, pc.p, b, 160.0, kFs).w;
    const double wf = flat::gains(far, sections::Set{}, pc.p, b, 160.0, kFs).w;
    // The body bell is a cut (about -3 dB at 306 Hz for S.T.ONE at 160 Hz):
    // W carries less there, so a peak sitting on it weighs less than the
    // same peak far away (0.57 vs 0.86 dB; unweighted it would be the other
    // way round, 0.85 vs 0.78).
    REQUIRE(b.gainDb < -1.0);
    CHECK(db(wa) < db(wf) - 0.1);
    for (double w : {wa, wf}) { CHECK(w > 1.0); CHECK(w < std::pow(10.0, 6.0 / 20.0)); }
}

TEST_CASE("flat: the dipole cut weighs the face mean") {
    Pieces pc;
    // A cut in the region the dipole high-pass moves through: at cut 100 the
    // dipoles carry it, at 250 they hardly do.
    const sections::Set c = one(sections::Type::Peak, 150.0, 1.0, -12.0);
    const double f100 = flat::gains(sections::Set{}, c, pc.p, st::bodyBell(st::Body::Stone, 100.0), 100.0, kFs).f;
    const double f250 = flat::gains(sections::Set{}, c, pc.p, st::bodyBell(st::Body::Stone, 250.0), 250.0, kFs).f;
    CHECK(std::fabs(db(f100) - db(f250)) > 0.01);
}

TEST_CASE("flat: piece sections count only when on") {
    Pieces none, off, on;
    off.p[0].on = false; off.p[0].hz = 1000.0; off.p[0].gainDb = -6.0;
    on.p[0] = off.p[0]; on.p[0].on = true;
    const double fn = flat::gains(sections::Set{}, sections::Set{}, none.p, bell160(), 160.0, kFs).f;
    const double fo = flat::gains(sections::Set{}, sections::Set{}, off.p, bell160(), 160.0, kFs).f;
    const double f1 = flat::gains(sections::Set{}, sections::Set{}, on.p, bell160(), 160.0, kFs).f;
    CHECK(fo == fn);
    CHECK(f1 < fn);
}
