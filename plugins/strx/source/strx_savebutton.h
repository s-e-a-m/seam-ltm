#pragma once
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/ccolor.h"
#include "strx_processor.h"
#include "strx_export.h"
#include "strx_proposal.h"
#include "seam_hub_client.h"
#include "seam_gesture_view.h"
#include "vstgui/lib/cvstguitimer.h"

#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>

namespace Seam {

// SAVE TABLE — writes the current band table to a file, on the GUI thread.
//
// Not a parameter, and deliberately. A save is a momentary action, and a
// momentary parameter is unreliable through a host: some coalesce the whole
// press and release into one point and the rising edge never arrives (see
// ltglide, where a momentary trigger had to be abandoned for this reason).
// Nothing about writing a file needs the processor, the host, or automation:
// the frame is already cached on this thread, so the click does the work here
// and the audio thread never learns that it happened.
//
// The last outcome stays on screen until the next save, rather than fading:
// it is the receipt, and the operator wants to be able to look up at it.
//
// PROPOSE (plan 4 of the hub) is the same gesture plus one step: it writes
// the file exactly as SAVE TABLE, then posts the table as a `band-table`
// proposal, which the decoders hear and show as pending. The file stays the
// operator's record either way (spec, Design 5). Both name in the file the
// decoder the table was measured through (strx_hub_digest.h, decoderLine).
//
// Both boxes answer as every gesture box of the suite (seam_gesture.h): lit
// in SliderActive on the press, the act on a release inside, lit 200 ms after.
// PROPOSE's frame says whether the table is worth proposing yet
// (readyToPropose): MeterInv while a band from 63 Hz up is still settling or
// no pink field sounds, Ready when every one has settled. It is a light, not
// a lock: PROPOSE works either way.
class StrxSaveButton : public VSTGUI::CView {
public:
    static constexpr double kBoxWidth = 110.0;   // two boxes and the receipt in 560 px

    StrxSaveButton(const VSTGUI::CRect& size, StrxProcessor* processor,
                   VSTGUI::CFontRef font, const std::string& directory,
                   const gesture::Colors& colors, const VSTGUI::CColor& ready,
                   const VSTGUI::CColor& notReady)
        : VSTGUI::CView(size), processor_(processor), font_(font), directory_(directory),
          colors_(colors), readyColor_(ready), notReadyColor_(notReady),
          after_([this] { light_.expire(); invalid(); }) {
        if (font_) font_->remember();
        setMouseEnabled(true);
        status_ = "writes to " + directory_;
    }

    ~StrxSaveButton() override { if (font_) font_->forget(); }

    // The readiness is polled while the view is on screen, four times a
    // second, and redrawn only when it changes.
    bool attached(VSTGUI::CView* parent) override {
        const bool ok = CView::attached(parent);
        pollReady();
        readyTimer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([this](VSTGUI::CVSTGUITimer*) { pollReady(); }, 250);
        return ok;
    }
    bool removed(VSTGUI::CView* parent) override {
        if (readyTimer_) { readyTimer_->stop(); readyTimer_ = nullptr; }
        after_.stop();
        light_.cancel();
        return CView::removed(parent);
    }

    VSTGUI::CMouseEventResult onMouseDown(VSTGUI::CPoint& where,
                                          const VSTGUI::CButtonState& buttons) override {
        using namespace VSTGUI;
        if (!buttons.isLeftButton()) return kMouseEventNotHandled;
        const int b = boxAt(where);
        if (b < 0) return kMouseEventNotHandled;
        after_.stop();
        light_.press(b);
        invalid();
        return kMouseEventHandled;              // so the release comes here
    }

    VSTGUI::CMouseEventResult onMouseUp(VSTGUI::CPoint& where, const VSTGUI::CButtonState&) override {
        using namespace VSTGUI;
        if (!light_.pressed()) return kMouseEventNotHandled;
        const int b = light_.release(boxAt(where) == light_.lit());
        if (b >= 0) {
            save(b == 1);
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

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        c->setDrawMode(kAntiAliasing);
        if (font_) c->setFont(font_);

        static const char* kLabels[2] = {"SAVE TABLE", "PROPOSE"};
        CRect box;
        for (int b = 0; b < 2; ++b) {
            box = boxRect(b);
            const VSTGUI::CColor* frame = b == 1 ? (ready_ ? &readyColor_ : &notReadyColor_) : nullptr;
            gesture::drawBox(c, box, kLabels[b], colors_,
                             light_.isLit(b) ? gesture::Look::Lit : gesture::Look::Plain, frame);
        }

        const CRect r = getViewSize();
        CColor dim = colors_.text;
        dim.alpha = 160;
        c->setFontColor(ok_ ? colors_.text : dim);
        c->drawString(status_.c_str(),
                       CRect(box.right + 10, r.top + 5, r.right, r.bottom - 3), kLeftText);
    }

private:
    void pollReady() {
        bool live = false;
        if (processor_) {
            const auto& d = processor_->hubWatch().poll();
            live = d.available && d.firstActive >= 0 && !d.glide;   // as the band table's
        }
        const bool now = processor_ && strx::readyToPropose(processor_->latestFrame(), live);
        if (now != ready_) { ready_ = now; invalid(); }
    }

    int boxAt(const VSTGUI::CPoint& p) const {
        for (int b = 0; b < 2; ++b) if (boxRect(b).pointInside(p)) return b;
        return -1;
    }

    // Box 0 SAVE TABLE, box 1 PROPOSE, side by side with a 10 px gap.
    VSTGUI::CRect boxRect(int b) const {
        const VSTGUI::CRect r = getViewSize();
        const double x = r.left + b * (kBoxWidth + 10.0);
        return VSTGUI::CRect(x, r.top, x + kBoxWidth, r.bottom);
    }

    // A compact description of what is sounding, for the file's `source` field.
    // StrxStatusLine has its own richer formatter for the screen, which carries
    // collision flags and sweep parameters this does not need.
    std::string describeSource(strx::ExportContext& ctx) const {
        if (!processor_) return "no processor";
        const auto& d = processor_->hubWatch().poll();
        if (!d.available)      return "hub not available";
        if (d.firstActive < 0) return "nothing sounding on the hub";
        const SeamHubState& rec = processor_->hubWatch().records()[d.firstActive].state;
        ctx.stoneId = (int)rec.stoneId;
        char buf[160];
        if (rec.kind == (uint32_t)kSeamHubPink)
            std::snprintf(buf, sizeof buf, "multipink - STONE %u - slot %d-%d - %.1f dB",
                          rec.stoneId, rec.u.pink.slotStart,
                          rec.u.pink.slotStart + rec.u.pink.slotCount - 1, rec.levelDb);
        else
            std::snprintf(buf, sizeof buf,
                          "ltglide - STONE %u - %.1f dB  (A SWEEP IS NOT A PINK FIELD: "
                          "this table is not a measurement)", rec.stoneId, rec.levelDb);
        return buf;
    }

    void save(bool propose) {
        if (!processor_) { ok_ = false; status_ = "no processor"; return; }
        strx::ExportContext ctx;
        ctx.sampleRate = processor_->sampleRate();
        ctx.source     = describeSource(ctx);
        // By value: post() polls the hub again, and a write to a slow volume
        // can outlast the watch's 80 ms, after which a pointer into its
        // snapshot could name another member (final review of plan 4).
        SeamHubMember decoderCopy{};
        const SeamHubMember* found = processor_->hubWatch().decoder();
        if (found) decoderCopy = *found;
        const SeamHubMember* decoder = found ? &decoderCopy : nullptr;
        ctx.decoder    = strx::decoderLine(decoder);
        const std::time_t now = std::time(nullptr);
#if defined(_WIN32)
        localtime_s(&ctx.when, &now);
#else
        localtime_r(&now, &ctx.when);
#endif
        std::string path, error;
        const auto& frame = processor_->latestFrame();
        if (strx::writeBandTable(directory_, frame, ctx, &path, &error)) {
            const size_t slash = path.find_last_of('/');
            const std::string name = (slash == std::string::npos) ? path : path.substr(slash + 1);
            // A file was written either way; whether it holds a measurement is
            // a different question, and the operator should not have to open
            // it to find out.
            if (frame.bandCount <= 0 || frame.bandSeconds <= 0.f) {
                ok_ = false;
                status_ = "saved " + name + " - BUT THERE WAS NO MEASUREMENT";
            } else {
                ok_ = true;
                status_ = "saved  " + name;
                if (propose) post(frame, ctx, decoder, name);
            }
        } else {
            ok_ = false;
            status_ = error;
        }
    }

    // The table as a proposal: a table with no measurement is never posted.
    void post(const strx::AnalysisFrame& frame, const strx::ExportContext& ctx,
              const SeamHubMember* decoder, const std::string& name) {
        auto& client = HubClient::instance();
        if (!client.available() || processor_->hubHandle() == SEAM_HUB_NO_HANDLE) {
            ok_ = false;
            status_ = "NO HUB: saved " + name + ", not proposed";
            return;
        }
        const auto& d = processor_->hubWatch().poll();
        const SeamHubState* emitter = d.firstActive >= 0 ? &processor_->hubWatch().records()[d.firstActive].state
                                                         : nullptr;
        SeamHubProposal p;
        std::memset(&p, 0, sizeof p);
        p.type = kSeamHubBandTable;
        p.stoneId = (uint32_t)(ctx.stoneId > 0 ? ctx.stoneId : 0);
        p.u.table = strx::makeBandTable(frame, ctx.sampleRate, ctx.source, emitter, decoder);
        const uint64_t id = client.post(processor_->hubHandle(), p);
        if (id == 0) { ok_ = false; status_ = "the hub refused the proposal; saved " + name; return; }
        status_ = "proposed #" + std::to_string(id) + " \xC2\xB7 saved " + name;
    }

    StrxProcessor* processor_ = nullptr;
    VSTGUI::CFontRef font_ = nullptr;
    std::string directory_;
    gesture::Colors colors_;
    VSTGUI::CColor readyColor_, notReadyColor_;
    bool ready_ = false;
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> readyTimer_;
    gesture::Light light_;
    gesture::AfterLight after_;
    std::string status_;
    bool ok_ = false;
};

} // namespace Seam
