//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_subhp.h — the high-pass for a subwoofer, after the decoders
//
// FAUST REFERENCE (seam.st.lib): stt.sub_hp(on, hz)
//   sub_hp(on, hz) = _ <: select2(on != 0, _, fi.svf.hp(hz, sqrt(0.5))
//                                             : fi.svf.hp(hz, sqrt(0.5)));
//
// A fourth-order Linkwitz-Riley high-pass (two Butterworth SVF sections), so
// a subwoofer's LR4 low-pass at the same frequency sums with it flat. At
// Vienna the amplifier's high-pass went to 142 Hz for a subwoofer, just under
// the dipole cut; here it is in the decoder, 40-200 Hz, off by default.
//
// Both branches always run, as select2 computes both, so the filter state is
// live when it is switched on. The switch itself is not instant as in the
// Faust (a choice, like the cut smoother): it is a 20 ms linear crossfade
// between the dry and the filtered signal, since an LR4 engaged at once on a
// bass note is a thump. Off and settled returns x exactly, on and settled the
// filtered signal exactly. The frequency follows a one-pole of 20 ms stepped
// every 16 samples, BASTOOGE's cut smoother; prepare() snaps both.
// Written 2026-11-28 for the decoder engine (plan 3 of the hub).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_svf.h"

#include <algorithm>
#include <cmath>

namespace Seam::subhp {

constexpr double kHzMin = 40, kHzMax = 200, kHzDefault = 80;

class SubHighpass {
public:
    void prepare(double fs) {
        fs_ = fs;
        alpha_ = 1.0 - std::exp(-(double)kBlock / (kTauSeconds * fs_));
        dw_ = 1.0 / std::max(1.0, std::round(kFadeSeconds * fs_));
        hz_ = targetHz_;
        w_ = on_ ? 1.0 : 0.0;
        counter_ = 0;
        design();
        reset();
    }

    void reset() { a_.reset(); b_.reset(); }

    void set(bool on, double hz) {
        on_ = on;
        targetHz_ = std::isfinite(hz) ? std::clamp(hz, kHzMin, kHzMax) : kHzDefault;
    }

    double tick(double x) {
        if (counter_ == 0) { step(); counter_ = kBlock; }
        --counter_;
        const double y = b_.tick(a_.tick(x));
        if (on_ && w_ < 1.0) w_ = std::min(1.0, w_ + dw_);
        else if (!on_ && w_ > 0.0) w_ = std::max(0.0, w_ - dw_);
        if (w_ == 0.0) return x;
        if (w_ == 1.0) return y;
        return (1.0 - w_) * x + w_ * y;
    }

    bool on() const { return on_; }
    double targetHz() const { return targetHz_; }
    double hz() const { return hz_; }
    double weight() const { return w_; }
    bool isSubnormal() const { return a_.isSubnormal() || b_.isSubnormal(); }

private:
    static constexpr int kBlock = 16;
    static constexpr double kTauSeconds = 0.020, kFadeSeconds = 0.020;

    void step() {
        if (hz_ == targetHz_) return;
        hz_ += alpha_ * (targetHz_ - hz_);
        if (std::fabs(targetHz_ - hz_) < 1e-4) hz_ = targetHz_;
        design();
    }

    void design() {
        const double q = std::sqrt(0.5);
        a_.design(fs_, Svf::Type::Highpass, hz_, q);
        b_.design(fs_, Svf::Type::Highpass, hz_, q);
    }

    double fs_ = 48000.0, alpha_ = 0.0, dw_ = 1.0 / 960.0;
    double targetHz_ = kHzDefault, hz_ = kHzDefault, w_ = 0.0;
    bool on_ = false;
    int counter_ = 0;
    Svf a_, b_;
};

} // namespace Seam::subhp
