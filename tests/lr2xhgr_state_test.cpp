// lr2xhgr state: version 2 (divergence 0–180°) and the migration of
// version-1 sessions (divergence 0–360°). Issue #21.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "lr2xhgr_state.h"

using namespace Seam::lr2xhgr;

namespace {
// A version-1 blob as setState reads it: 7 fields read, field 7 at its
// "absent" default.
void v1(double v[kStateFields], double divNorm) {
    const double d[kStateFields] = {divNorm, 0.6, 0.4, 0.7, 0.3, 0.5, 0.8, 1.0};
    for (int i = 0; i < kStateFields; ++i)
        v[i] = d[i];
}
} // namespace

TEST_CASE("v1 at 90 degrees loads as 90") {
    double v[kStateFields];
    v1(v, 90.0 / 360.0);
    const auto m = migrateState(v, 7);
    CHECK(v[0] == doctest::Approx(90.0 / 180.0));
    CHECK_FALSE(m.crossed);
    CHECK(v[7] == kStateVersion);
}

TEST_CASE("v1 at 300 degrees folds to 60 and says crossed") {
    double v[kStateFields];
    v1(v, 300.0 / 360.0);
    const auto m = migrateState(v, 7);
    CHECK(v[0] == doctest::Approx(60.0 / 180.0));
    CHECK(m.crossed);
}

TEST_CASE("v1 at exactly 180 stays 180") {
    double v[kStateFields];
    v1(v, 0.5);
    const auto m = migrateState(v, 7);
    CHECK(v[0] == doctest::Approx(1.0));
    CHECK_FALSE(m.crossed);
}

TEST_CASE("v1 at 360 folds to 0") {
    double v[kStateFields];
    v1(v, 1.0);
    const auto m = migrateState(v, 7);
    CHECK(v[0] == doctest::Approx(0.0));
    CHECK(m.crossed);
}

TEST_CASE("v1 keeps yaw pitch roll and trims") {
    double v[kStateFields];
    v1(v, 0.25);
    migrateState(v, 7);
    CHECK(v[1] == 0.6);
    CHECK(v[2] == 0.4);
    CHECK(v[3] == 0.7);
    CHECK(v[4] == 0.3);
    CHECK(v[5] == 0.5);
    CHECK(v[6] == 0.8);
}

TEST_CASE("v2 is unchanged") {
    double v[kStateFields] = {0.8, 0.6, 0.4, 0.7, 0.3, 0.5, 0.8, kStateVersion};
    const auto m = migrateState(v, kStateFields);
    CHECK(v[0] == 0.8);
    CHECK_FALSE(m.crossed);
}

TEST_CASE("a truncated state is version 1 with the caller's defaults") {
    // Three fields read; the rest keep what the caller put there.
    double v[kStateFields] = {0.25, 0.6, 0.4, 0.5, 0.5, 0.5, 0.5, 1.0};
    migrateState(v, 3);
    CHECK(v[0] == doctest::Approx(0.5));
    CHECK(v[3] == 0.5);
    CHECK(v[6] == 0.5);
    CHECK(v[7] == kStateVersion);
}

TEST_CASE("a state with no field keeps the default divergence") {
    // The default the caller pre-loads is already in version-2 terms.
    double v[kStateFields] = {0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 0.5, 1.0};
    migrateState(v, 0);
    CHECK(v[0] == 0.5);
}

TEST_CASE("v1 beyond 180 also turns the scene by 180 degrees of yaw") {
    // 300° is 60° with L and R crossed AND a 180° yaw (the mirror doctest in
    // lr2xhgr_dsp_test.cpp). The migration does the yaw; crossing the
    // cables is left to the routing. Yaw is normalized over 360°.
    double v[kStateFields];
    v1(v, 300.0 / 360.0);
    v[1] = 0.5; // yaw 0°
    migrateState(v, 7);
    CHECK(v[1] == doctest::Approx(0.0).epsilon(1e-12)); // 0° + 180° = +180°, the top of the range, wraps
    double w[kStateFields];
    v1(w, 300.0 / 360.0);
    w[1] = 0.25; // yaw -90°
    migrateState(w, 7);
    CHECK(w[1] == doctest::Approx(0.75)); // -90° + 180° = +90°
    double u[kStateFields];
    v1(u, 90.0 / 360.0);
    u[1] = 0.25;
    migrateState(u, 7);
    CHECK(u[1] == 0.25); // not folded: yaw untouched
}
