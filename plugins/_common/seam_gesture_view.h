//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_gesture_view — how a gesture box looks, and the timer
// that ends its after-light (seam_gesture.h holds the state).
//
// Three looks, one per state (doc/style/ui-style.md, "Gesture boxes"):
//   plain   frame in Structure, label in the text colour
//   lit     filled in SliderActive, while pressed and kLitMs after
//   armed   frame and label in SliderActive: waiting for a second click
//           (BASTONE's DIFF)
// Written 2026-11-30 by the agent, from lessness_buttons.h.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "seam_gesture.h"

#include <functional>
#include <utility>

namespace Seam::gesture {

struct Colors { VSTGUI::CColor structure, text, active; };
enum class Look { Plain, Lit, Armed };

// `frame`, when given, replaces Structure in the plain look: strx's PROPOSE
// frames itself in MeterInv until its table is ready, then in Ready.
inline void drawBox(VSTGUI::CDrawContext* c, const VSTGUI::CRect& box, const char* label,
                    const Colors& k, Look look, const VSTGUI::CColor* frame = nullptr) {
    using namespace VSTGUI;
    if (look == Look::Lit) {
        c->setFillColor(k.active);
        c->drawRect(box, kDrawFilled);
    }
    c->setFrameColor(look != Look::Plain ? k.active : frame ? *frame : k.structure);
    c->setLineWidth(1.0);
    c->drawRect(box, kDrawStroked);
    c->setFontColor(look == Look::Armed ? k.active : k.text);
    c->drawString(label, box, kCenterText);
}

// One-shot: started on a release inside, it calls `done` once, kLitMs later.
// Stopped by a new press and by the owner's destructor.
class AfterLight {
public:
    explicit AfterLight(std::function<void()> done) : done_(std::move(done)) {}
    ~AfterLight() { stop(); if (timer_) timer_->forget(); }
    void start() {
        if (!timer_)
            timer_ = new VSTGUI::CVSTGUITimer([this](VSTGUI::CVSTGUITimer* t) { t->stop(); done_(); },
                                              kLitMs, /*doStart*/ false);
        timer_->stop();
        timer_->start();
    }
    void stop() { if (timer_) timer_->stop(); }

private:
    std::function<void()> done_;
    VSTGUI::CVSTGUITimer* timer_ = nullptr;
};

} // namespace Seam::gesture
