#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "lr2xhgr_dsp.h"
#include "m2xhgr_dsp.h"
#include "seam_rotation.h"

#include <array>
#include <cmath>
#include <random>
#include <vector>

using Seam::lr2xhgr::mix;
using Seam::lr2xhgr::mixRotate;

namespace {
using Frame = std::array<double, 4>;

// The plugin's path on random stereo noise: two Haar banks, then
// mixRotate. `swap` feeds R to the left bank and L to the right.
std::vector<Frame> render(double half, double yaw, double pitch, double roll, bool swap = false) {
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> u(-1, 1);
    Seam::m2xhgr::Bank bl, br;
    bl.reset();
    br.reset();
    std::vector<Frame> out(2048);
    for (auto& f : out) {
        const double l = u(rng), r = u(rng);
        double la[4], ra[4];
        bl.decompose(swap ? r : l, la);
        br.decompose(swap ? l : r, ra);
        mixRotate(half, yaw, pitch, roll, 1.0, 1.0, 1.0, la, ra, f.data());
    }
    return out;
}

double maxDiff(const std::vector<Frame>& a, const std::vector<Frame>& b) {
    double m = 0;
    for (size_t i = 0; i < a.size(); ++i)
        for (int k = 0; k < 4; ++k)
            m = std::max(m, std::fabs(a[i][k] - b[i][k]));
    return m;
}

constexpr double kDeg = M_PI / 180.0;
} // namespace

TEST_CASE("pitch and roll rotate the whole scene") {
    // A scene rotation: rotating the output equals rotating the scene.
    const double half = 35.0 * kDeg;
    const auto still = render(half, 0, 0, 0);
    for (auto [y, p, r] : {std::array<double, 3>{0.3, 0.7, -0.4}, {0.0, 1.2, 0.0}, {0.0, 0.0, 2.0}}) {
        const auto moved = render(half, y, p, r);
        std::vector<Frame> rotated(still.size());
        for (size_t i = 0; i < still.size(); ++i)
            Seam::rotateYPR(y, p, r, still[i][0], still[i][1], still[i][2], still[i][3],
                            rotated[i][0], rotated[i][1], rotated[i][2], rotated[i][3]);
        CHECK_MESSAGE(maxDiff(moved, rotated) < 1e-12, "yaw " << y << " pitch " << p << " roll " << r);
    }
}

TEST_CASE("a divergence above 180 is 360 minus it with L and R swapped and a 180 yaw") {
    // Why the range stops at 180 degrees (issue #21): what lies beyond is a
    // mirror, which no rotation makes; swapping the inputs does.
    for (double d : {200.0, 300.0, 340.0}) {
        const auto beyond = render(d / 2 * kDeg, 0, 0, 0);
        const auto mirrored = render((360 - d) / 2 * kDeg, M_PI, 0, 0, /*swap*/ true);
        CHECK_MESSAGE(maxDiff(beyond, mirrored) < 1e-12, "d " << d);
    }
}

TEST_CASE("lr2xhgr mix: one gain scales BOTH banks (the sharing rule)") {
    // Zero divergence and zero rotation: mix reduces to the gained sum.
    const double la[4] = {0.0, 1.0, 0.0, 0.0};   // A1 only, left bank
    const double ra[4] = {0.0, 3.0, 0.0, 0.0};   // A1 only, right bank
    double out[4];
    mix(0.0, /*g1*/0.5, /*g2*/1.0, /*g3*/1.0, la, ra, out);

    // Shared trim: (1 + 3) * 0.5 = 2.0. A per-bank bug (gain on L only) would
    // give 1*0.5 + 3 = 3.5.
    CHECK(out[1] == doctest::Approx(2.0));
    CHECK(out[0] == doctest::Approx(0.0));
}

TEST_CASE("lr2xhgr mix: A0 (W) is never gained, sums straight through") {
    const double la[4] = {2.0, 0.0, 0.0, 0.0};
    const double ra[4] = {5.0, 0.0, 0.0, 0.0};
    double out[4];
    mix(0.3, 0.5, 0.5, 0.5, la, ra, out);
    CHECK(out[0] == doctest::Approx(7.0));   // 2 + 5, untouched by trims or rotation
}
