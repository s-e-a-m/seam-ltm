//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_analyser.h — third-octave levels of W, X, Y, Z
//
// FAUST REFERENCE (seam.analyzers.lib): san.thirdoctave_levels_ab, on one
// channel at a time; the grid and the band filter are strx's port of it
// (plugins/strx/source/strx_bands.h: bandFc, bandFl, bandFu, Bandpass6e,
// measurableBands), so a reading here and a reading in strx name the same
// bands (spec, Design 6).
//
// The levels are raw mean squares in dB, not strx's compensation: here the
// question is how much of each component reaches the decoder, and the four
// channels must be compared with one another, so nothing is normalised.
//
// The averaging is faster than strx's, which wants a trustworthy table after
// minutes: this one is watched while playing. tau = max(0.125 s, 10/B), the
// bandwidth-time product of 10 that keeps the low bands from rattling (2.2 s
// at 20 Hz), and the 125 ms of a sound level meter's Fast above 400 Hz.
//
// Cost: 4 x 31 sixth-order band-passes per sample, which is why the engine
// feeds it only while the window is open. Band-outer, sample-inner loops, as
// strx::BandLevels::process, keep each band's state hot for the whole chunk.
// Written 2026-11-28 for the decoder engine (plan 3 of the hub).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "strx_bands.h"

#include <algorithm>
#include <atomic>
#include <cmath>

namespace Seam::decoder {

enum class Tap : int { Input = 0, Matrix = 1 };

class FourBands {
public:
    static constexpr int kBands = strx::kNumBands;
    static constexpr double kBT = 10.0, kTauMin = 0.125;

    void prepare(double fs) {
        fs_ = fs > 0.0 ? fs : 48000.0;
        count_ = strx::measurableBands(fs_);
        for (int i = 0; i < kBands; ++i) {
            const double fl = strx::bandFl(i), fu = strx::bandFu(i, fs_);
            for (int c = 0; c < 4; ++c) bp_[c][i].design(fl, fu, fs_);
            const double tau = std::max(kTauMin, kBT / (fu - fl));
            pole_[i] = std::exp(-1.0 / (tau * fs_));
        }
        reset();
    }

    void reset() {
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < kBands; ++i) { bp_[c][i].reset(); ms_[c][i] = 0.0; }
    }

    // Channels in the order W, X, Y, Z.
    void process(const double* const wxyz[4], int n) {
        if (n <= 0) return;
        for (int c = 0; c < 4; ++c) {
            const double* x = wxyz[c];
            for (int i = 0; i < count_; ++i) {
                const double p = pole_[i], q = 1.0 - p;
                double m = ms_[c][i];
                strx::Bandpass6e& b = bp_[c][i];
                for (int s = 0; s < n; ++s) {
                    const double y = b.process(x[s]);
                    m = q * (y * y) + p * m;
                }
                // A decaying mean square must not park in the subnormal range.
                ms_[c][i] = m < 1e-30 ? 0.0 : m;
            }
        }
    }

    // 10 log10 of the mean square; -200 for a band with nothing in it or not
    // measurable at this sample rate.
    void levelsDb(float out[4][kBands]) const {
        for (int c = 0; c < 4; ++c)
            for (int i = 0; i < kBands; ++i)
                out[c][i] = (i < count_ && ms_[c][i] > 1e-20) ? (float)(10.0 * std::log10(ms_[c][i])) : -200.0f;
    }

    int count() const { return count_; }

private:
    strx::Bandpass6e bp_[4][kBands];
    double ms_[4][kBands] = {};
    double pole_[kBands] = {};
    double fs_ = 48000.0;
    int count_ = kBands;
};

// Between the audio thread (relaxed stores, every 1/30 s) and the view.
// A read may mix two publications; the next repaint is consistent, which is
// all a picture needs.
struct Levels {
    std::atomic<float> db[4][strx::kNumBands];
    std::atomic<int> count{0};
    std::atomic<int> tap{0};
    std::atomic<bool> fresh{false};
    Levels() {
        for (auto& c : db) for (auto& v : c) v.store(-200.0f, std::memory_order_relaxed);
    }
};

} // namespace Seam::decoder
