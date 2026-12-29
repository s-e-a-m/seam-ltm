//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · BASTONE — the window's three custom views
//
//   ReadoutView      the two FOOTER rows (seam_decoder_readout.h), polled on
//                    idle, as BASTOOGE's readout view;
//   CalibrationView  the sections of the difference and common blocks as a
//                    table in the piece/room table's columns (TYPE, Hz, Q,
//                    dB), the form an analogue circuit is built from, under
//                    a title row per block with its count, its gain and, for
//                    the difference block, `stale` (plan 4);
//   AnalyserView     W, X, Y, Z in third octaves on strx's ISO 266 bands,
//                    one stepped curve each, from the engine's Levels.
//
// The analyser costs 4 x 31 band-passes per sample, so it runs only while
// this view is on screen: attached() raises the processor's flag and starts
// the 30 Hz timer, removed() lowers it and stops the timer (timers live with
// the view, not with its construction, after plan 2's reviews of lessness).
// Colours: W in white, X in the sliders' azure, Y in the meters' gold, Z in
// the inverted red, as stunedrev's four curves; the grid is Structure. All
// text is TextLight (doc/style/ui-style.md).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cgraphicspath.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cvstguitimer.h"
#include "bastone_state.h"
#include "seam_decoder_readout.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <utility>

namespace Seam::bastone {

class ReadoutView : public VSTGUI::CView {
public:
    ReadoutView(const VSTGUI::CRect& size, const decoder::Readout* r,
                VSTGUI::CFontRef font, const VSTGUI::CColor& color)
        : VSTGUI::CView(size), readout_(r), font_(font), color_(color) {
        if (font_) font_->remember();
    }
    ~ReadoutView() override { if (font_) font_->forget(); }

    // A timer of its own, as CalibrationView's (2026-11-30).
    bool attached(VSTGUI::CView* parent) override {
        const bool ok = CView::attached(parent);
        poll();
        timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([this](VSTGUI::CVSTGUITimer*) { poll(); }, 100);
        return ok;
    }
    bool removed(VSTGUI::CView* parent) override {
        if (timer_) { timer_->stop(); timer_ = nullptr; }
        return CView::removed(parent);
    }

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        if (font_) c->setFont(font_);
        c->setFontColor(color_);
        const CRect r = getViewSize();
        for (int i = 0; i < 2; ++i)
            c->drawString(shown_[i], CRect(r.left, r.top + i * 16.0, r.right, r.top + (i + 1) * 16.0), kCenterText);
        setDirty(false);
    }

    // Compared as text: a glide's last 1e-4 Hz repaints nothing. shown_ is
    // taken here and not in draw(), for CalibrationView's reason.
    void poll() {
        if (!readout_) return;
        char now[2][96] = {};
        formatReadout(readout_->load(), now);
        if (std::memcmp(now, shown_, sizeof now) != 0) {
            std::memcpy(shown_, now, sizeof now);
            invalid();
        }
    }

private:
    static void formatReadout(const decoder::ReadoutValues& v, char rows[2][96]) {
        decoder::formatReadout(v, rows);
    }
    const decoder::Readout* readout_;
    VSTGUI::CFontRef font_;
    VSTGUI::CColor color_;
    char shown_[2][96] = {};
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

class CalibrationView : public VSTGUI::CView {
public:
    // The piece/room table's columns from the column's left edge, offset and
    // width (bastone.uidesc): BLOCK, TYPE, Hz, Q, dB; cells of 20 every 24 px.
    static constexpr double kCol[5][2] = {{0, 42}, {44, 78}, {126, 52}, {182, 42}, {228, 42}};
    static constexpr double kPitch = 24.0, kCell = 20.0;

    // `stale` says whether the difference block was fitted under another cut
    // or body than the one in force (plan 4); UI thread.
    CalibrationView(const VSTGUI::CRect& size, const CalMailbox* box, std::function<bool()> stale,
                    VSTGUI::CFontRef font, const VSTGUI::CColor& color)
        : VSTGUI::CView(size), box_(box), stale_(std::move(stale)), font_(font), color_(color) {
        if (font_) font_->remember();
    }
    ~CalibrationView() override { if (font_) font_->forget(); }

    // Its own timer, as the PROPOSALS zone's: with the idle updater the table
    // stayed on `empty` in Reaper after four fits had reached the engine
    // (2026-11-30, the state saved with the project held them). Created when
    // attached, stopped when removed.
    bool attached(VSTGUI::CView* parent) override {
        const bool ok = CView::attached(parent);
        poll();
        timer_ = VSTGUI::makeOwned<VSTGUI::CVSTGUITimer>([this](VSTGUI::CVSTGUITimer*) { poll(); }, 100);
        return ok;
    }
    bool removed(VSTGUI::CView* parent) override {
        if (timer_) { timer_->stop(); timer_ = nullptr; }
        return CView::removed(parent);
    }

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        if (font_) c->setFont(font_);
        c->setFontColor(color_);
        const CRect r = getViewSize();
        // Block by block, the difference first, as the signal meets it: a
        // title row (`DIFF · 2 sections · stale`, `COMMON · 4 sections · gain
        // -3.2 dB`, `DIFF · empty`), then its sections in the table's columns.
        // Rows keep the piece/room pitch while they fit, then close up; below
        // 12 px the rest are not drawn.
        int rows = 0;
        for (int b = 0; b < 2; ++b) rows += 1 + shown_[b].count;
        const CCoord pitch = std::max<CCoord>(12.0, std::min<CCoord>(kPitch, r.getHeight() / rows));
        CCoord y = r.top;
        auto cell = [&](int col, const char* text) {
            c->drawString(text, CRect(r.left + kCol[col][0], y, r.left + kCol[col][0] + kCol[col][1], y + kCell),
                          col == 0 ? kLeftText : kCenterText);
        };
        static const char* kNames[2] = {"DIFF", "COMMON"};
        for (int b = 0; b < 2 && y + kCell <= r.bottom; ++b) {
            const sections::Set& s = shown_[b];
            char title[96];
            int n = std::snprintf(title, sizeof title, "%s \xC2\xB7 ", kNames[b]);
            if (s.count == 0) n += std::snprintf(title + n, sizeof title - n, "empty");
            else n += std::snprintf(title + n, sizeof title - n, "%d section%s", s.count, s.count == 1 ? "" : "s");
            if (s.gainDb != 0.0) n += std::snprintf(title + n, sizeof title - n, " \xC2\xB7 gain %.1f dB", s.gainDb);
            if (b == 0 && shownStale_) std::snprintf(title + n, sizeof title - n, " \xC2\xB7 stale");
            c->drawString(title, CRect(r.left, y, r.right, y + kCell), kLeftText);
            y += pitch;
            for (int k = 0; k < s.count && y + kCell <= r.bottom; ++k) {
                const decoder::SectionCells sc = decoder::sectionCells(s.s[k]);
                cell(1, sc.type); cell(2, sc.hz); cell(3, sc.q); cell(4, sc.db);
                y += pitch;
            }
        }
        setDirty(false);
    }

    // UI thread: the mailbox's last pair is written on this thread too.
    // Only here is shown_ taken, never in draw(): a draw may cover just the
    // corner a neighbour invalidated, as when a preset moves every control at
    // once, and a table marked as shown there stayed on `empty` (2026-12-29).
    void poll() {
        if (!box_) return;
        sections::Set now[2];
        box_->last(now);
        const bool st = stale_ && stale_();
        if (!sections::same(now[0], shown_[0]) || !sections::same(now[1], shown_[1]) || st != shownStale_) {
            shown_[0] = now[0];
            shown_[1] = now[1];
            shownStale_ = st;
            invalid();
        }
    }

private:
    const CalMailbox* box_;
    std::function<bool()> stale_;
    bool shownStale_ = false;
    VSTGUI::CFontRef font_;
    VSTGUI::CColor color_;
    sections::Set shown_[2];
    VSTGUI::SharedPointer<VSTGUI::CVSTGUITimer> timer_;
};

class AnalyserView : public VSTGUI::CView {
public:
    static constexpr double kFMin = 20.0, kFMax = 20000.0, kDbMin = -100.0, kDbMax = 0.0;
    static constexpr double kLeft = 30.0, kRight = 4.0, kTop = 14.0, kBottom = 14.0;

    AnalyserView(const VSTGUI::CRect& size, decoder::Levels* levels, std::atomic<bool>* wanted,
                 VSTGUI::CFontRef font, const VSTGUI::CColor& structure, const VSTGUI::CColor& text,
                 const std::array<VSTGUI::CColor, 4>& colors)
        : VSTGUI::CView(size), levels_(levels), wanted_(wanted), font_(font),
          structure_(structure), text_(text), colors_(colors) {
        if (font_) font_->remember();
        for (auto& c : db_) for (auto& v : c) v = -200.0f;
    }
    ~AnalyserView() override {
        if (timer_) timer_->forget();
        if (font_) font_->forget();
    }

    bool attached(VSTGUI::CView* parent) override {
        if (wanted_) wanted_->store(true);
        if (!timer_)
            timer_ = new VSTGUI::CVSTGUITimer([this](VSTGUI::CVSTGUITimer*) { poll(); }, 33, true);
        return VSTGUI::CView::attached(parent);
    }
    bool removed(VSTGUI::CView* parent) override {
        if (wanted_) wanted_->store(false);
        if (timer_) { timer_->forget(); timer_ = nullptr; }
        return VSTGUI::CView::removed(parent);
    }

    void draw(VSTGUI::CDrawContext* c) override {
        using namespace VSTGUI;
        CView::draw(c);
        const CRect r = getViewSize();
        plot_ = CRect(r.left + kLeft, r.top + kTop, r.right - kRight, r.bottom - kBottom);
        if (font_) c->setFont(font_);
        c->setFontColor(text_);
        c->setLineWidth(1.0);
        c->setDrawMode(kAntiAliasing);

        // Grid: octaves from 31.5 Hz, labelled; dB every 20.
        static const struct { double hz; const char* label; } kOct[] = {
            {31.5, "31"}, {63, "63"}, {125, "125"}, {250, "250"}, {500, "500"}, {1000, "1k"},
            {2000, "2k"}, {4000, "4k"}, {8000, "8k"}, {16000, "16k"}};
        CColor grid = structure_; grid.alpha = 90;
        c->setFrameColor(grid);
        for (const auto& o : kOct) {
            const CCoord x = xOf(o.hz);
            c->drawLine(CPoint(x, plot_.top), CPoint(x, plot_.bottom));
            c->drawString(o.label, CRect(x - 20, plot_.bottom, x + 20, plot_.bottom + kBottom), kCenterText);
        }
        for (int d = (int)kDbMax; d >= (int)kDbMin; d -= 20) {
            const CCoord y = yOf(d);
            c->drawLine(CPoint(plot_.left, y), CPoint(plot_.right, y));
            char s[8]; std::snprintf(s, sizeof s, "%d", d);
            c->drawString(s, CRect(r.left, y - 7, plot_.left - 3, y + 7), kRightText);
        }
        c->setFrameColor(structure_);
        c->drawRect(plot_, kDrawStroked);

        // The four curves, stepped: each band is a flat segment over its own
        // width, so a reading is a band, not a point.
        const int n = std::min(count_, strx::kNumBands);
        for (int ch = 0; ch < 4; ++ch) {
            auto path = owned(c->createGraphicsPath());
            if (!path) continue;
            bool open = false;
            for (int i = 0; i < n; ++i) {
                if (db_[ch][i] <= -199.0f) { open = false; continue; }
                const CCoord y = yOf(db_[ch][i]);
                const CCoord x0 = xOf(strx::bandFl(i)), x1 = xOf(strx::bandFuNominal(i));
                if (!open) { path->beginSubpath(CPoint(x0, y)); open = true; }
                else path->addLine(CPoint(x0, y));
                path->addLine(CPoint(x1, y));
            }
            c->setFrameColor(colors_[(size_t)ch]);
            c->drawGraphicsPath(path, CDrawContext::kPathStroked);
        }

        // Legend and tap, in the top margin.
        static const char* kNames[4] = {"W", "X", "Y", "Z"};
        for (int ch = 0; ch < 4; ++ch) {
            const CCoord x = plot_.right - (4 - ch) * 34.0;
            c->setFillColor(colors_[(size_t)ch]);
            c->drawRect(CRect(x, r.top + 3, x + 8, r.top + 11), kDrawFilled);
            c->drawString(kNames[ch], CRect(x + 11, r.top, x + 30, r.top + kTop), kLeftText);
        }
        c->drawString(tap_ == 1 ? "MATRIX (AFTER THE PRE-MATRIX FILTERS)" : "INPUT (AFTER THE TEST SELECTOR)",
                      CRect(plot_.left, r.top, plot_.right - 140, r.top + kTop), kLeftText);
        setDirty(false);
    }

private:
    void poll() {
        if (!levels_ || !levels_->fresh.exchange(false, std::memory_order_acquire)) return;
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < strx::kNumBands; ++i) db_[c][i] = levels_->db[c][i].load(std::memory_order_relaxed);
        count_ = levels_->count.load(std::memory_order_relaxed);
        tap_ = levels_->tap.load(std::memory_order_relaxed);
        invalid();
    }
    VSTGUI::CCoord xOf(double hz) const {
        const double u = std::log(std::clamp(hz, kFMin, kFMax) / kFMin) / std::log(kFMax / kFMin);
        return plot_.left + u * plot_.getWidth();
    }
    VSTGUI::CCoord yOf(double db) const {
        const double u = (std::clamp(db, kDbMin, kDbMax) - kDbMin) / (kDbMax - kDbMin);
        return plot_.bottom - u * plot_.getHeight();
    }

    decoder::Levels* levels_;
    std::atomic<bool>* wanted_;
    VSTGUI::CFontRef font_;
    VSTGUI::CColor structure_, text_;
    std::array<VSTGUI::CColor, 4> colors_;
    VSTGUI::CVSTGUITimer* timer_ = nullptr;
    VSTGUI::CRect plot_;
    float db_[4][strx::kNumBands];
    int count_ = 0, tap_ = 0;
};

} // namespace Seam::bastone
