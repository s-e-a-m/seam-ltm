// GRAPPOLO's saved fields: whatever a project holds, the values stay sane.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "grappolo_state.h"

#include <limits>

using namespace Seam::grappolo;

TEST_CASE("defaults") {
    const State s;
    CHECK(s.mics == 4.0);
    CHECK(s.wantHub == 1.0);
    CHECK(s.manualDb == -23.0);
    CHECK(s.splDbC == 0.0);
}

TEST_CASE("the order of the fields is the file format") {
    State s;
    s.mics = 8; s.wantHub = 0; s.manualDb = -20; s.splDbC = 90;
    double v[kStateFields];
    toFields(s, v);
    CHECK(v[0] == 8.0); CHECK(v[1] == 0.0); CHECK(v[2] == -20.0); CHECK(v[3] == 90.0);
    const State r = fromFields(v);
    CHECK(r.mics == 8.0); CHECK(r.wantHub == 0.0); CHECK(r.manualDb == -20.0); CHECK(r.splDbC == 90.0);
}

TEST_CASE("values out of range or not finite") {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    State s;
    s.mics = nan; s.wantHub = nan; s.manualDb = nan; s.splDbC = nan;
    sanitize(s);
    CHECK(s.mics == 4.0); CHECK(s.wantHub == 1.0); CHECK(s.manualDb == -23.0); CHECK(s.splDbC == 0.0);
    s.mics = 5; s.wantHub = 7; s.manualDb = 10; s.splDbC = 200;
    sanitize(s);
    CHECK(s.mics == 4.0); CHECK(s.wantHub == 1.0); CHECK(s.manualDb == 0.0); CHECK(s.splDbC == 130.0);
    s.mics = 8; s.manualDb = -100; s.splDbC = -5;
    sanitize(s);
    CHECK(s.mics == 8.0); CHECK(s.manualDb == -60.0); CHECK(s.splDbC == 0.0);
}
