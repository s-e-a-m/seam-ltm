//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_gesture — the light of a gesture box, without VSTGUI.
//
// A gesture box is a framed ALL CAPS label that does something on the GUI
// thread and is no parameter: SAVE TABLE and PROPOSE in strx, COMMON, DIFF,
// IGNORE and REFIT in BASTONE, FOLDER and NEW SHEET in lessness
// (doc/style/ui-style.md, "Gesture boxes"). One rule for all of them: the
// press lights the box in SliderActive, the act runs on a release inside it,
// and the light stays kLitMs after, so even a quick click is seen; a release
// outside does nothing. A view may hold several boxes: one Light per view,
// and the box index says which one is lit.
//
// This is the state; seam_gesture_view.h draws it and owns the one-shot
// timer that calls expire(). Tested in tests/seam_gesture_test.cpp.
// Written 2026-11-30 by the agent, from lessness_buttons.h, at Giuseppe's
// request that strx's boxes answer like BASTONE's.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include <cstdint>

namespace Seam::gesture {

constexpr uint32_t kLitMs = 200;

class Light {
public:
    // The press on box b: lights it; any after-light of an earlier box ends.
    bool press(int b) {
        box_ = b;
        pressed_ = true;
        waiting_ = false;
        return true;
    }
    // The release: the box to act on, or -1 (no press, or released outside).
    // Inside, the box stays lit until expire(): waiting() says to start the
    // timer.
    int release(bool inside) {
        if (!pressed_) return -1;
        pressed_ = false;
        if (!inside) { box_ = -1; return -1; }
        waiting_ = true;
        return box_;
    }
    // The timer's tick. A tick left over from an earlier release, after a new
    // press, changes nothing.
    void expire() {
        if (!waiting_) return;
        waiting_ = false;
        box_ = -1;
    }
    void cancel() { box_ = -1; pressed_ = false; waiting_ = false; }

    int lit() const { return box_; }
    bool isLit(int b) const { return box_ >= 0 && box_ == b; }
    bool waiting() const { return waiting_; }
    bool pressed() const { return pressed_; }

private:
    int box_ = -1;
    bool pressed_ = false, waiting_ = false;
};

} // namespace Seam::gesture
