//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · grappolo — the board: one column per microphone, and below it
// what the target is and what 0 dBFS stands for.
//
// What it says is decided in grappolo_view.h, pure and tested. This file
// fetches on a timer, on the GUI thread, and paints.
//──────────────────────────────────────────────────────────────────────────
#pragma once

#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cvstguitimer.h"
#include "vstgui/uidescription/iuidescription.h"

#include "grappolo_processor.h"
#include "grappolo_view.h"
#include "seam_hub_client.h"

#include <cstdio>
#include <string>
#include <vector>

namespace Seam {

// The target now: the hub's members read here, on the GUI thread.
inline grappolo::Target grappoloTarget(const grappolo::State& s) {
    std::vector<SeamHubMember> m;
    int n = 0;
    if (s.wantHub != 0.0 && HubClient::instance().available()) {
        m.resize(SEAM_HUB_MAX_MEMBERS);
        n = HubClient::instance().members(m.data(), SEAM_HUB_MAX_MEMBERS);
    }
    return grappolo::resolveTarget(s.wantHub != 0.0, s.manualDb, m.data(), n);
}

class GrappoloBoard : public VSTGUI::CView {
public:
    GrappoloBoard(const VSTGUI::CRect& size, GrappoloProcessor* processor,
                  const VSTGUI::IUIDescription* d)
        : VSTGUI::CView(size), processor_(processor),
          small_(d->getFont("InfoFont")), large_(d->getFont("TitleFont")) {
        d->getColor("TextLight", text_);
        d->getColor("Structure", structure_);
        d->getColor("SliderActive", turn_);
        d->getColor("Ready", good_);
        d->getColor("MeterInv", alarm_);
    }

    bool attached(VSTGUI::CView* parent) override {
        const bool r = CView::attached(parent);
        timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>(
            [this](VSTGUI::CVSTGUITimer*) { invalid(); }, 100);
        return r;
    }
    bool removed(VSTGUI::CView* parent) override {
        if (timer_) { timer_->stop(); timer_ = nullptr; }
        return CView::removed(parent);
    }

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        using namespace grappolo;
        CView::draw(c);
        const Snapshot& s = processor_->latest();
        const State settings = processor_->settings();
        const Target target = grappoloTarget(settings);
        const Board b = makeBoard(s, (int)settings.mics, target.db);
        const bool settled = s.seconds >= kSettleSec;

        c->setDrawMode(kAntiAliasing);
        const CRect r = getViewSize();
        const double w = r.getWidth() / kMaxMics;
        const double x0 = r.left + 0.5 * w * (kMaxMics - b.count);   // four stay centred
        for (int i = 0; i < b.count; ++i)
            drawCell(c, CRect(x0 + i * w, r.top, x0 + (i + 1) * w, r.top + 108), i, b.cell[i], settled);

        char line[160];
        if (settled)
            std::snprintf(line, sizeof line, "target %.1f dBFS \xC2\xB7 %s", tenth(target.db), target.text.c_str());
        else
            std::snprintf(line, sizeof line, "target %.1f dBFS \xC2\xB7 %s \xC2\xB7 reading %.0f of %.0f s",
                          tenth(target.db), target.text.c_str(), s.seconds, kSettleSec);
        const CRect foot(r.left, r.bottom - 18, r.right, r.bottom);
        c->setFont(small_);
        c->setFontColor(text_);
        c->drawString(line, foot, kLeftText);
        c->drawString(fullScaleText(target.db, settings.splDbC).c_str(), foot, kRightText);
        setDirty(false);
    }

private:
    void drawCell(VSTGUI::CDrawContext* c, const VSTGUI::CRect& r, int i,
                  const grappolo::Cell& cell, bool settled) {
        using namespace VSTGUI;
        using namespace grappolo;
        auto row = [&](double top, double height) { return CRect(r.left, r.top + top, r.right, r.top + top + height); };

        char head[16];
        std::snprintf(head, sizeof head, i == 0 ? "%d dBFS" : "%d dB", i + 1);
        c->setFont(small_);
        c->setFontColor(text_);
        c->drawString(head, row(0, 16), kCenterText);
        c->setFont(large_);
        c->drawString(cell.number.c_str(), row(18, 26), kCenterText);

        drawLight(c, CPoint(r.left + r.getWidth() / 2, r.top + 57), cell.light);

        c->setFont(small_);
        if (settled && !cell.number.empty())
            c->drawString(cell.polarity == Polarity::Same     ? "+"
                        : cell.polarity == Polarity::Inverted ? "\xE2\x88\x92" : "?",
                          row(70, 16), kCenterText);
        if (!cell.note.empty()) {
            if (cell.note == "INVERTED" || cell.note == "CLIP") {   // white on red
                CRect tag = row(88, 17);
                tag.inset(3, 0);
                c->setFillColor(alarm_);
                c->drawRect(tag, kDrawFilled);
            }
            c->drawString(cell.note.c_str(), row(88, 17), kCenterText);
        }
    }

    void drawLight(VSTGUI::CDrawContext* c, const VSTGUI::CPoint& p, grappolo::Light light) {
        using namespace VSTGUI;
        using grappolo::Light;
        const double k = 7.0;
        const CRect disc(p.x - k, p.y - k, p.x + k, p.y + k);
        if (light == Light::Good) {
            c->setFillColor(good_);
            c->drawEllipse(disc, kDrawFilled);
        } else if (light == Light::Wait) {
            c->setFrameColor(structure_);
            c->setLineWidth(1.0);
            c->drawEllipse(disc, kDrawStroked);
        } else if (light == Light::Up || light == Light::Down) {
            const double s = light == Light::Up ? -1.0 : 1.0;   // where the point is
            auto path = owned(c->createGraphicsPath());
            if (!path) return;
            path->beginSubpath(CPoint(p.x, p.y + s * k));
            path->addLine(CPoint(p.x - k, p.y - s * k));
            path->addLine(CPoint(p.x + k, p.y - s * k));
            path->closeSubpath();
            c->setFillColor(turn_);
            c->drawGraphicsPath(path, CDrawContext::kPathFilled);
        }
    }

    GrappoloProcessor* processor_;
    VSTGUI::SharedPointer<VSTGUI::CFontDesc> small_, large_;
    VSTGUI::CColor text_, structure_, turn_, good_, alarm_;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

} // namespace Seam
