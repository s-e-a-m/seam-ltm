//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the PROPOSALS zone (plan 4 of the hub)
//
// The three newest band tables strx proposed that BASTONE hears, that wait
// for the operator and that a gesture can use (D and W: X, Y and Z stay in
// the sheet), `#12 · D · 14:32 · 646 s`, each with up to three boxes:
//   COMMON  fit the common block from this D table (on D rows only)
//   DIFF    pair this table with the newest of the other kind (W with D), ask
//           for the position; DIFF again on either row fits the difference
//           block
//   IGNORE  the operator's no
// and a status row: the last outcome in words, REFIT when the difference
// block is stale (the cut or the body moved since it was fitted), and RESET
// (2026-12-04), which empties both calibration blocks and puts the
// piece/room sections back to their defaults, as a plugin opened again with
// its SETUP kept. RESET arms on the first click, as DIFF does, and acts on
// the second: a calibration costs a measurement to make again.
// Gestures, not parameters: like strx's SAVE TABLE, they act on the GUI
// thread and the host never records them, and they light as every gesture
// box does (seam_gesture.h): on the press, and 200 ms after a release
// inside, which is when they act; DIFF stays armed in SliderActive while it
// waits for its second click (doc/style/ui-style.md). The fit
// runs here, at the click (seam_fit.h: eight sections in about 0.1 s); the
// new set reaches the audio thread through the processor's mailbox and is
// crossfaded in. The list refreshes four times a second while the window is
// open, and showing a table is what moves it to `shown` on the hub.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "bastone_processor.h"
#include "seam_gesture_view.h"

#include <string>

namespace Seam::bastone {

class ProposalsView : public VSTGUI::CView {
public:
    static constexpr double kRow = 24.0, kCell = 20.0, kBox = 64.0, kGap = 8.0;
    static constexpr int kRefit = 9, kReset = 10;    // the lights' indices; row i box b is 3i+b

    ProposalsView(const VSTGUI::CRect& size, BASTONEProcessor* p, VSTGUI::CFontRef font,
                  const VSTGUI::CColor& text, const VSTGUI::CColor& structure, const VSTGUI::CColor& active)
        : VSTGUI::CView(size), proc_(p), font_(font), text_(text),
          colors_{structure, text, active}, after_([this] { light_.expire(); invalid(); }) {
        if (font_) font_->remember();
        setMouseEnabled(true);
    }
    ~ProposalsView() override { if (font_) font_->forget(); }

    // The timer lives with the view on screen, as the analyser's
    // (bastone_views.h): created when attached, stopped when removed.
    bool attached(VSTGUI::CView* parent) override {
        const bool ok = CView::attached(parent);
        refresh();
        timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([this](VSTGUI::CVSTGUITimer*) { refresh(); }, 250);
        return ok;
    }
    bool removed(VSTGUI::CView* parent) override {
        if (timer_) { timer_->stop(); timer_ = nullptr; }
        after_.stop();
        light_.cancel();
        return CView::removed(parent);
    }
    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        c->setDrawMode(kAntiAliasing);
        if (font_) c->setFont(font_);
        const CRect r = getViewSize();
        CColor dim = text_;
        dim.alpha = 160;
        if (!proc_ || !proc_->hubAvailable()) {
            c->setFontColor(text_);
            c->drawString("HUB UNAVAILABLE", rowRect(0), kLeftText);
        } else if (n_ == 0) {
            c->setFontColor(dim);
            c->drawString("no band table waiting", rowRect(0), kLeftText);
        }
        static const char* kLabels[3] = {"COMMON", "DIFF", "IGNORE"};
        for (int i = 0; i < n_; ++i) {
            c->setFontColor(text_);
            c->drawString(receiver::rowText(rows_[i]).c_str(), rowRect(i), kLeftText);
            for (int b = 0; b < 3; ++b) {
                if (!hasBox(i, b)) continue;
                const bool armed = b == 1 && proc_ && proc_->exchange().armed(rows_[i].id);
                gesture::drawBox(c, boxRect(i, b), kLabels[b], colors_,
                                 light_.isLit(3 * i + b) ? gesture::Look::Lit
                                 : armed                 ? gesture::Look::Armed
                                                         : gesture::Look::Plain);
            }
        }
        // The status row: the last outcome, REFIT when it applies, RESET.
        const CRect st(r.left, r.top + 3 * kRow, r.right - (stale_ ? 2.0 : 1.0) * (kBox + kGap),
                       r.top + 3 * kRow + kCell);
        c->setFontColor(status_.empty() ? dim : text_);
        const std::string line = status_.empty() && stale_ ? std::string("the difference block is stale: REFIT")
                                                           : status_;
        c->saveGlobalState();
        c->setClipRect(st);
        c->drawString(line.c_str(), st, kLeftText);
        c->restoreGlobalState();
        if (stale_) gesture::drawBox(c, boxRect(3, 1), "REFIT", colors_,
                                     light_.isLit(kRefit) ? gesture::Look::Lit : gesture::Look::Plain);
        gesture::drawBox(c, boxRect(3, 2), "RESET", colors_,
                         light_.isLit(kReset) ? gesture::Look::Lit
                         : resetArmed_        ? gesture::Look::Armed
                                              : gesture::Look::Plain);
        setDirty(false);
    }

    // The press lights a box; the act runs on a release inside the same box.
    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override {
        using namespace VSTGUI;
        if (!buttons.isLeftButton() || !proc_) return kMouseEventNotHandled;
        const int k = boxAt(where);
        if (k < 0) return kMouseEventNotHandled;
        after_.stop();
        light_.press(k);
        // The id under the press: the rows refresh four times a second, and
        // the release must act on the table that was pressed.
        pressedId_ = k >= kRefit ? 0 : rows_[k / 3].id;
        invalid();
        return kMouseEventHandled;              // so the release comes here
    }

    VSTGUI::CMouseEventResult onMouseUp(VSTGUI::CPoint& where, const VSTGUI::CButtonState&) override {
        using namespace VSTGUI;
        if (!light_.pressed() || !proc_) return kMouseEventNotHandled;
        const int k = light_.release(boxAt(where) == light_.lit());
        if (k >= 0) {
            act(k);
            after_.start();
        }
        invalid();
        return kMouseEventHandled;
    }

    VSTGUI::CMouseEventResult onMouseCancel() override {
        after_.stop();
        light_.cancel();
        invalid();
        return VSTGUI::kMouseEventHandled;
    }

private:
    VSTGUI::CRect rowRect(int i) const {
        const VSTGUI::CRect r = getViewSize();
        return VSTGUI::CRect(r.left, r.top + i * kRow, r.right - 3 * (kBox + kGap), r.top + i * kRow + kCell);
    }
    // Box b of row i: COMMON, DIFF, IGNORE from the left of the right edge.
    VSTGUI::CRect boxRect(int i, int b) const {
        const VSTGUI::CRect r = getViewSize();
        const double x = r.right - (3 - b) * kBox - (2 - b) * kGap;
        return VSTGUI::CRect(x, r.top + i * kRow, x + kBox, r.top + i * kRow + kCell);
    }
    // COMMON only on a D row; DIFF and IGNORE on every row.
    bool hasBox(int i, int b) const { return b != 0 || receiver::Receiver::commonable(rows_[i]); }
    // The light's index of the box under p (3i+b, or kRefit), or -1.
    int boxAt(const VSTGUI::CPoint& p) const {
        for (int i = 0; i < n_; ++i)
            for (int b = 0; b < 3; ++b)
                if (hasBox(i, b) && boxRect(i, b).pointInside(p)) return 3 * i + b;
        if (stale_ && boxRect(3, 1).pointInside(p)) return kRefit;
        if (boxRect(3, 2).pointInside(p)) return kReset;
        return -1;
    }
    void act(int k) {
        if (k == kReset) {
            resetArmed_ = !resetArmed_;
            if (resetArmed_) proc_->exchange().disarm();
            status_ = resetArmed_ ? "RESET again to empty COMMON, DIFF and piece/room" : proc_->resetCalibration();
            refresh();
            return;
        }
        resetArmed_ = false;
        auto& ex = proc_->exchange();
        const receiver::Context ctx = proc_->exchangeContext();
        receiver::Outcome o;
        if (k == kRefit) {
            if (!stale_) return;
            o = ex.refitDifference(proc_->differenceDataValid(), proc_->differenceData(), ctx);
        } else {
            const int b = k % 3;
            const uint64_t id = pressedId_;
            if (id == 0) return;
            if (b == 0) o = ex.applyCommon(id, ctx);
            else if (b == 1) o = ex.armed(id) ? ex.confirmDifference(ctx) : ex.armDifference(id, ctx);
            else o = ex.ignore(id);
        }
        proc_->applyOutcome(o);
        status_ = o.message;
        refresh();
    }
    void refresh() {
        if (!proc_) return;
        n_ = proc_->exchange().pending(rows_);
        stale_ = proc_->differenceStale();
        invalid();
    }

    BASTONEProcessor* proc_;
    VSTGUI::CFontRef font_;
    VSTGUI::CColor text_;
    gesture::Colors colors_;
    gesture::Light light_;
    gesture::AfterLight after_;
    uint64_t pressedId_ = 0;
    bool resetArmed_ = false;     // RESET waits for its second click
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    receiver::Row rows_[3];
    int n_ = 0;
    bool stale_ = false;
    std::string status_;
};

} // namespace Seam::bastone
