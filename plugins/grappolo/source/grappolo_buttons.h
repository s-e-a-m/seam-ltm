//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · grappolo — RESET and SAVE TABLE, two gesture boxes, and under
// them the outcome of the last save, for six seconds.
//
// Neither is a parameter: both are acts of the operator on the GUI thread
// (doc/style/ui-style.md, "Gesture boxes").
//──────────────────────────────────────────────────────────────────────────
#pragma once

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/uidescription/iuidescription.h"

#include "grappolo_board.h"
#include "grappolo_export.h"
#include "seam_gesture_view.h"

#include <ctime>
#include <string>
#include <utility>

namespace Seam {

class GrappoloButtons : public VSTGUI::CView {
public:
    static constexpr double kBoxW = 110.0, kBoxH = 26.0, kGap = 10.0;

    GrappoloButtons(const VSTGUI::CRect& size, GrappoloProcessor* processor,
                    const VSTGUI::IUIDescription* d, std::string directory)
        : VSTGUI::CView(size), processor_(processor), font_(d->getFont("InfoFont")),
          directory_(std::move(directory)), after_([this] { light_.expire(); invalid(); }) {
        d->getColor("Structure", colors_.structure);
        d->getColor("TextLight", colors_.text);
        d->getColor("SliderActive", colors_.active);
        setMouseEnabled(true);
    }

    bool removed(VSTGUI::CView* parent) override {
        after_.stop();
        light_.cancel();
        if (receipt_) { receipt_->stop(); receipt_ = nullptr; }
        status_.clear();
        return CView::removed(parent);
    }

    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where,
                                          const VSTGUI::CButtonState& buttons) override {
        const int b = buttons.isLeftButton() ? boxAt(where) : -1;
        if (b < 0) return VSTGUI::kMouseEventNotHandled;
        after_.stop();
        light_.press(b);
        invalid();
        return VSTGUI::kMouseEventHandled;
    }
    VSTGUI::CMouseEventResult onMouseUp(VSTGUI::CPoint& where, const VSTGUI::CButtonState&) override {
        if (!light_.pressed()) return VSTGUI::kMouseEventNotHandled;
        const int b = light_.release(boxAt(where) == light_.lit());
        if (b == 0) processor_->requestReset();
        if (b == 1) save();
        if (b >= 0) after_.start();
        invalid();
        return VSTGUI::kMouseEventHandled;
    }
    VSTGUI::CMouseEventResult onMouseCancel() override {
        after_.stop();
        light_.cancel();
        invalid();
        return VSTGUI::kMouseEventHandled;
    }

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        c->setDrawMode(kAntiAliasing);
        c->setFont(font_);
        static const char* kLabels[2] = {"RESET", "SAVE TABLE"};
        for (int b = 0; b < 2; ++b)
            gesture::drawBox(c, boxRect(b), kLabels[b], colors_,
                             light_.isLit(b) ? gesture::Look::Lit : gesture::Look::Plain);
        const CRect r = getViewSize();
        c->setFontColor(colors_.text);
        c->drawString(status_.c_str(), CRect(r.left, r.top + kBoxH + 4, r.right, r.bottom), kCenterText);
        setDirty(false);
    }

private:
    VSTGUI::CRect boxRect(int b) const {
        const VSTGUI::CRect r = getViewSize();
        const double x = r.left + (r.getWidth() - 2 * kBoxW - kGap) / 2 + b * (kBoxW + kGap);
        return VSTGUI::CRect(x, r.top, x + kBoxW, r.top + kBoxH);
    }
    int boxAt(const VSTGUI::CPoint& p) const {
        for (int b = 0; b < 2; ++b) if (boxRect(b).pointInside(p)) return b;
        return -1;
    }

    void save() {
        using namespace grappolo;
        const Snapshot s = processor_->latest();
        const State settings = processor_->settings();
        SaveContext c;
        c.sampleRate = s.sampleRate;
        c.target = grappoloTarget(settings);
        c.splDbC = settings.splDbC;
        const std::time_t now = std::time(nullptr);
#if defined(_WIN32)
        localtime_s(&c.when, &now);
#else
        localtime_r(&now, &c.when);
#endif
        std::string path, error;
        if (writeTable(directory_, s, makeBoard(s, (int)settings.mics, c.target.db), c, &path, &error)) {
            status_ = "saved " + path.substr(path.find_last_of('/') + 1);
            if (s.seconds < kSettleSec) status_ += " - TOO EARLY, NO READINGS IN IT";
        } else {
            status_ = error;
        }
        if (receipt_) receipt_->stop();
        receipt_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
            [this](VSTGUI::CVSTGUITimer* t) { t->stop(); status_.clear(); invalid(); }, 6000);
    }

    GrappoloProcessor* processor_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> font_;
    std::string directory_, status_;
    gesture::Colors colors_;
    gesture::Light light_;
    gesture::AfterLight after_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> receipt_;
};

} // namespace Seam
