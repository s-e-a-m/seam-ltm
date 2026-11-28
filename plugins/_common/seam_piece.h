//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_piece.h — the piece/room block of the decoders
//
// FAUST REFERENCE (seam.st.lib): stt.sections(piece), in stt.bastone after
// the common block. The Faust holds the static picture: the sections of a
// piece as they stand. What follows here is how they move.
//
// Eight sections set by hand, after the calibration and apart from it, so
// that a choice of timbre never touches the calibration (spec, Design 6).
// They are VST3 parameters and may be automated, because the sound of a
// piece may change within the piece, so they glide instead of jumping:
// frequency and Q in log, gain in dB, each by a one-pole of 20 ms stepped
// every 16 samples (BASTOOGE's cut smoother, bastooge_dsp.h). The Svf stays
// stable while its coefficients move (seam_svf.h).
//
// Two changes cannot glide: switching a section off, and changing its type.
// Both glide the gain to 0 dB first. There every type is the identity: the
// mix rows of seam_svf.h reduce to (1, 0, 0) for the bell, the low shelf and
// the high shelf alike when A = 1, and the shelves' g is tan(...)·√A = tan(...)
// on either side. So the type is swapped at 0 dB with no step at the output,
// and the gain glides back to the new target. An off section that reaches
// 0 dB is skipped and its state cleared, which costs nothing and returns x
// exactly; turned on again it starts from zero state at 0 dB and its gain
// rises from there.
// Written 2026-11-28 for the decoder engine (plan 3 of the hub).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_sections.h"
#include "seam_svf.h"

#include <algorithm>
#include <cmath>

namespace Seam::piece {

constexpr int kSections = 8;
constexpr double kDefaultHz[kSections] = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
constexpr double kHzMin = 20, kHzMax = 20000, kQMin = 0.3, kQMax = 10, kGainMin = -18, kGainMax = 18;
constexpr double kQDefault = 1.0;

struct PieceSection {
    bool on = false;
    sections::Type type = sections::Type::Peak;
    double hz = 1000.0, q = kQDefault, gainDb = 0.0;
};

class PieceBlock {
public:
    PieceBlock() {
        for (int i = 0; i < kSections; ++i) t_[i].hz = kDefaultHz[i];
    }

    void prepare(double fs) {
        fs_ = fs;
        alpha_ = 1.0 - std::exp(-(double)kBlock / (kTauSeconds * fs_));
        counter_ = 0;
        for (int i = 0; i < kSections; ++i) {
            Run& r = r_[i];
            r.type = t_[i].type;
            r.lhz = std::log(t_[i].hz); r.hz = t_[i].hz;
            r.lq = std::log(t_[i].q);   r.q = t_[i].q;
            r.g = gainTarget(i);
            r.skip = !t_[i].on;
            design(i);
            f_[i].reset();
        }
    }

    void reset() { for (auto& f : f_) f.reset(); }

    // Audio thread. Out-of-range values are clamped, NaN restores the default.
    void setTarget(int i, const PieceSection& p) {
        if (i < 0 || i >= kSections) return;
        PieceSection c = p;
        const uint32_t ty = (uint32_t)p.type;
        if (ty < 1 || ty > 3) c.type = sections::Type::Peak;
        c.hz = std::isfinite(p.hz) ? std::clamp(p.hz, kHzMin, kHzMax) : kDefaultHz[i];
        c.q = std::isfinite(p.q) ? std::clamp(p.q, kQMin, kQMax) : kQDefault;
        c.gainDb = std::isfinite(p.gainDb) ? std::clamp(p.gainDb, kGainMin, kGainMax) : 0.0;
        t_[i] = c;
    }

    double tick(double x) {
        if (counter_ == 0) { step(); counter_ = kBlock; }
        --counter_;
        for (int i = 0; i < kSections; ++i)
            if (!r_[i].skip) x = f_[i].tick(x);
        return x;
    }

    bool anyOn() const {
        for (int i = 0; i < kSections; ++i) if (t_[i].on || !r_[i].skip) return true;
        return false;
    }
    // Every section at its target, nothing gliding.
    bool settled() const {
        for (int i = 0; i < kSections; ++i) {
            const Run& r = r_[i];
            if (r.type != t_[i].type || r.hz != t_[i].hz || r.q != t_[i].q || r.g != gainTarget(i)) return false;
            if (!t_[i].on && !r.skip) return false;
        }
        return true;
    }
    const PieceSection& target(int i) const { return t_[i]; }
    double runningGainDb(int i) const { return r_[i].g; }
    bool isSubnormal() const {
        for (const auto& f : f_) if (f.isSubnormal()) return true;
        return false;
    }

private:
    static constexpr int kBlock = 16;
    static constexpr double kTauSeconds = 0.020;
    static constexpr double kSnapLog = 1e-6;    // ~0.0002 % in frequency or Q
    static constexpr double kSnapDb = 1e-3;

    struct Run {
        sections::Type type = sections::Type::Peak;
        double lhz = 0.0, hz = 1000.0, lq = 0.0, q = 1.0, g = 0.0;
        bool skip = true;
    };

    // Off, or a type that is not the one running: go to 0 dB first.
    double gainTarget(int i) const {
        return (t_[i].on && t_[i].type == r_[i].type) ? t_[i].gainDb : 0.0;
    }

    void step() {
        for (int i = 0; i < kSections; ++i) {
            Run& r = r_[i];
            const PieceSection& t = t_[i];
            if (r.skip && !t.on) continue;          // off and at rest
            if (r.skip) { r.skip = false; f_[i].reset(); r.type = t.type; }  // waking at 0 dB
            bool moved = false;
            const double lt = std::log(t.hz), lqt = std::log(t.q);
            if (r.hz != t.hz) {
                r.lhz += alpha_ * (lt - r.lhz);
                if (std::fabs(lt - r.lhz) < kSnapLog) { r.lhz = lt; r.hz = t.hz; } else r.hz = std::exp(r.lhz);
                moved = true;
            }
            if (r.q != t.q) {
                r.lq += alpha_ * (lqt - r.lq);
                if (std::fabs(lqt - r.lq) < kSnapLog) { r.lq = lqt; r.q = t.q; } else r.q = std::exp(r.lq);
                moved = true;
            }
            const double gt = gainTarget(i);
            if (r.g != gt) {
                r.g += alpha_ * (gt - r.g);
                if (std::fabs(gt - r.g) < kSnapDb) r.g = gt;
                moved = true;
            }
            if (r.g == 0.0) {
                if (r.type != t.type) { r.type = t.type; moved = true; }
                if (!t.on) { r.skip = true; f_[i].reset(); continue; }
            }
            if (moved) design(i);
        }
    }

    void design(int i) {
        const Run& r = r_[i];
        f_[i].design(fs_, sections::svfType(r.type), std::min(r.hz, 0.45 * fs_), r.q, r.g);
    }

    double fs_ = 48000.0, alpha_ = 0.0;
    int counter_ = 0;
    PieceSection t_[kSections];
    Run r_[kSections];
    Svf f_[kSections];
};

} // namespace Seam::piece
