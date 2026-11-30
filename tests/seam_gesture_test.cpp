// SEAM-LTM · seam_gesture_test — the light of a gesture box (ui-style.md,
// "Gesture boxes"): lit on the press, the act on a release inside, lit for
// kLitMs after it, nothing done on a release outside.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_gesture.h"

using Seam::gesture::Light;

TEST_CASE("gesture: press lights only the pressed box") {
    Light l;
    CHECK(l.lit() == -1);
    CHECK(l.press(1));
    CHECK(l.lit() == 1);
    CHECK_FALSE(l.isLit(0));
    CHECK(l.isLit(1));
}

TEST_CASE("gesture: release inside acts and stays lit until expiry") {
    Light l;
    l.press(0);
    CHECK(l.release(true) == 0);
    CHECK(l.lit() == 0);           // the 200 ms after the release
    CHECK(l.waiting());            // the owner starts its one-shot timer
    l.expire();
    CHECK(l.lit() == -1);
    CHECK_FALSE(l.waiting());
}

TEST_CASE("gesture: release outside does nothing and unlights") {
    Light l;
    l.press(2);
    CHECK(l.release(false) == -1);
    CHECK(l.lit() == -1);
    CHECK_FALSE(l.waiting());
}

TEST_CASE("gesture: a release with no press does nothing") {
    Light l;
    CHECK(l.release(true) == -1);
    CHECK(l.lit() == -1);
}

TEST_CASE("gesture: a new press during the after-light moves the light") {
    Light l;
    l.press(0);
    l.release(true);
    l.press(1);
    CHECK(l.lit() == 1);
    CHECK_FALSE(l.waiting());      // the pending expiry must not unlight box 1 mid-press
    l.expire();                    // a stale tick from the first release
    CHECK(l.lit() == 1);
    CHECK(l.release(true) == 1);
}

TEST_CASE("gesture: cancel unlights") {
    Light l;
    l.press(0);
    l.cancel();
    CHECK(l.lit() == -1);
    CHECK(l.release(true) == -1);
}
