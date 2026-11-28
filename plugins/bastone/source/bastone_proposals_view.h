//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the PROPOSALS zone (plan 4 of the hub)
//
// The three newest band tables strx proposed that BASTONE hears and that
// wait for the operator, `#12 · D · 14:32 · 646 s`, each with three boxes:
//   COMMON  fit the common block from this D table
//   DIFF    pair this table with the newest of the other kind (W with D), ask
//           for the position; DIFF again on either row fits the difference
//           block
//   IGNORE  the operator's no
// and a status row: the last outcome in words, and REFIT when the difference
// block is stale (the cut or the body moved since it was fitted).
// Gestures, not parameters: like strx's SAVE TABLE, they act on the GUI
// thread and the host never records them (doc/style/ui-style.md). The fit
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

#include <string>

namespace Seam::bastone {

class ProposalsView : public VSTGUI::CView {
public:
    static constexpr double kRow = 24.0, kCell = 20.0, kBox = 64.0, kGap = 8.0;

    ProposalsView(const VSTGUI::CRect& size, BASTONEProcessor* p, VSTGUI::CFontRef font,
                  const VSTGUI::CColor& text, const VSTGUI::CColor& structure, const VSTGUI::CColor& active)
        : VSTGUI::CView(size), proc_(p), font_(font), text_(text), structure_(structure), active_(active) {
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
                const bool lit = b == 1 && proc_ && proc_->exchange().armed(rows_[i].id);
                drawBox(c, boxRect(i, b), kLabels[b], lit);
            }
        }
        // The status row: the last outcome, and REFIT when it applies.
        const CRect st(r.left, r.top + 3 * kRow, r.right - (stale_ ? kBox + kGap : 0.0), r.top + 3 * kRow + kCell);
        c->setFontColor(status_.empty() ? dim : text_);
        const std::string line = status_.empty() && stale_ ? std::string("the difference block is stale: REFIT")
                                                           : status_;
        c->drawString(line.c_str(), st, kLeftText);
        if (stale_) drawBox(c, boxRect(3, 2), "REFIT", false);
        setDirty(false);
    }

    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where, const VSTGUI::CButtonState& buttons) override {
        using namespace VSTGUI;
        if (!buttons.isLeftButton() || !proc_) return kMouseEventNotHandled;
        receiver::Outcome o;
        bool hit = false;
        for (int i = 0; i < n_ && !hit; ++i)
            for (int b = 0; b < 3 && !hit; ++b) {
                if (!boxRect(i, b).pointInside(where)) continue;
                hit = true;
                const uint64_t id = rows_[i].id;
                auto& ex = proc_->exchange();
                const receiver::Context ctx = proc_->exchangeContext();
                if (b == 0) o = ex.applyCommon(id, ctx);
                else if (b == 1) o = ex.armed(id) ? ex.confirmDifference(ctx) : ex.armDifference(id, ctx);
                else o = ex.ignore(id);
            }
        if (!hit && stale_ && boxRect(3, 2).pointInside(where)) {
            hit = true;
            o = proc_->exchange().refitDifference(proc_->differenceDataValid(), proc_->differenceData(),
                                                  proc_->exchangeContext());
        }
        if (!hit) return kMouseEventNotHandled;
        proc_->applyOutcome(o);
        status_ = o.message;
        refresh();
        return kMouseEventHandled;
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
    void drawBox(VSTGUI::CDrawContext* c, const VSTGUI::CRect& box, const char* label, bool lit) {
        using namespace VSTGUI;
        c->setFrameColor(lit ? active_ : structure_);
        c->setLineWidth(1.0);
        c->drawRect(box, kDrawStroked);
        c->setFontColor(lit ? active_ : text_);
        c->drawString(label, box, kCenterText);
    }
    void refresh() {
        if (!proc_) return;
        n_ = proc_->exchange().pending(rows_);
        stale_ = proc_->differenceStale();
        invalid();
    }

    BASTONEProcessor* proc_;
    VSTGUI::CFontRef font_;
    VSTGUI::CColor text_, structure_, active_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
    receiver::Row rows_[3];
    int n_ = 0;
    bool stale_ = false;
    std::string status_;
};

} // namespace Seam::bastone
