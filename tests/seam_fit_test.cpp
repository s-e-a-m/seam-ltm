// SEAM-LTM · seam_fit_test — the fit of plan 4 of the hub.
//
// The section response first: the fit evaluates each section in closed form
// (the analog prototype at the prewarped frequency, seam_fit.h), and that is
// only worth fitting with if it is what the decoder's Svf actually plays.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_fit.h"
#include "seam_svf.h"
#include "ref/seam_fit_ref.h"

#include <chrono>

#include <cmath>
#include <cstdio>
#include <string>

using namespace Seam;

namespace {

// The Svf's magnitude at f, in dB: a sine of two seconds, read by quadrature
// over the second second. At 48 and 96 kHz every test frequency has a whole
// number of samples per period, so the correlation is exact.
double svfDb(int type, double fc, double q, double g, double f, double fs) {
    Svf s;
    const Svf::Type t = type == 2 ? Svf::Type::LowShelf : type == 3 ? Svf::Type::HighShelf : Svf::Type::Bell;
    s.design(fs, t, fc, q, g);
    const int n = (int)fs;
    double a = 0.0, b = 0.0;
    for (int i = 0; i < 2 * n; ++i) {
        const double ph = 2.0 * M_PI * f * i / fs;
        const double y = s.tick(std::sin(ph));
        if (i >= n) { a += y * std::sin(ph); b += y * std::cos(ph); }
    }
    return 20.0 * std::log10(2.0 * std::sqrt(a * a + b * b) / n);
}

} // namespace

TEST_CASE("fit: section response is the SVF's") {
    const double fss[] = {48000.0, 96000.0};
    const double fcs[] = {63.0, 1000.0, 16000.0};
    const double qs[] = {0.5, 2.0, 8.0};
    const double gs[] = {-12.0, 6.0};
    const double fs_[] = {40.0, 250.0, 2000.0, 12000.0};
    double worst = 0.0;
    for (int type = 1; type <= 3; ++type)
        for (double fs : fss) for (double fc : fcs) for (double q : qs) for (double g : gs)
            for (double f : fs_) {
                const double want = svfDb(type, fc, q, g, f, fs);
                const double got = fit::sectionDb({type, fc, q, g}, f, fs);
                worst = std::max(worst, std::fabs(want - got));
                CHECK(std::fabs(want - got) < 0.01);
            }
    MESSAGE("worst |Svf - closed form| = " << worst << " dB");
}

TEST_CASE("fit: a block is the sum of its sections") {
    const fit::Section s[2] = {{1, 400.0, 2.0, -6.0}, {3, 8000.0, 0.7, 4.0}};
    for (double f : {50.0, 400.0, 3000.0, 15000.0})
        CHECK(std::fabs(fit::blockDb(s, 2, f, 48000.0) -
                        (fit::sectionDb(s[0], f, 48000.0) + fit::sectionDb(s[1], f, 48000.0))) < 1e-12);
    CHECK(fit::blockDb(s, 0, 1000.0, 48000.0) == 0.0);
}

// The five points the Python reference pins (tools/test_seam_fit.py).
TEST_CASE("fit: pinned points for the Python reference") {
    const struct { int type; double fc, q, g, f, fs; } p[5] = {
        {1, 400.0, 2.0, -6.0, 300.0, 48000.0}, {2, 120.0, 0.7, -8.0, 60.0, 48000.0},
        {3, 9000.0, 0.7, 5.0, 12000.0, 48000.0}, {1, 16000.0, 4.0, 3.0, 15000.0, 44100.0},
        {2, 65.5, 0.7, -15.0, 100.0, 96000.0}};
    for (const auto& x : p)
        std::printf("pinned %d %.1f %.2f %.1f %.1f %.1f -> %.12f\n", x.type, x.fc, x.q, x.g, x.f, x.fs,
                    fit::sectionDb({x.type, x.fc, x.q, x.g}, x.f, x.fs));
}

// The C++ solver against the Python reference (tools/seam_fit.py), on every
// case the reference writes, cold or from a block in force: same count and
// types in order, the response at the band centres, the residuals and the
// headroom within 0.01 dB.
TEST_CASE("fit: C++ agrees with the Python reference") {
    for (const auto& c : seam_fit_ref::kCases) {
        const std::string name = c.name;
        CAPTURE(name);
        fit::Settings st{c.maxCount, c.lo, c.hi, c.room, c.threshold};
        fit::Section init[16];
        for (int k = 0; k < c.initCount; ++k) init[k] = {c.initType[k], c.initHz[k], c.initQ[k], c.initG[k]};
        const fit::Result r = fit::solve(c.hz, c.target, c.weight, 31, c.fs, st, init, c.initCount);
        if (c.error) {
            CHECK(r.error != nullptr);
            CHECK(r.count == 0);
            continue;
        }
        CHECK(r.error == nullptr);
        REQUIRE(r.count == c.count);
        for (int k = 0; k < r.count; ++k) CHECK(r.s[k].type == c.type[k]);
        for (int i = 0; i < 31; ++i)
            CHECK(std::fabs(fit::blockDb(r.s, r.count, c.hz[i], c.fs) - c.response[i]) < 0.01);
        CHECK(std::fabs(r.rmsDb - c.rms) < 0.01);
        CHECK(std::fabs(r.maxDb - c.max) < 0.01);
        CHECK(std::fabs(fit::headroomDb(r.s, r.count, c.fs) - c.headroom) < 0.01);
    }
}

TEST_CASE("fit: eight sections within budget") {
    for (const auto& c : seam_fit_ref::kCases) {
        if (std::string(c.name) != "common_mk2g") continue;
        // Threshold 0: the fit grows to its maximum, the worst case.
        fit::Settings st{c.maxCount, c.lo, c.hi, c.room, 0.0};
        const auto t0 = std::chrono::steady_clock::now();
        const fit::Result r = fit::solve(c.hz, c.target, c.weight, 31, c.fs, st);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        MESSAGE("common_mk2g: " << r.count << " sections in " << ms << " ms");
        CHECK(ms < 2000.0);
    }
}
