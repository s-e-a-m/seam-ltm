// SEAM-LTM · grappolo_dsp — four or eight microphones compared as pressure
// probes. SDK-free.
//
// FAUST REFERENCE (seam.analyzers.lib):
//
//   mm_band(lo, hi) = fi.highpass(4, lo) : fi.lowpass(4, hi);
//   mm_avg(tau) = si.smooth(ba.tau2pole(tau));
//
//   leveldiff(tau, ref, x) = 10 * log10(ms(x) / ms(ref)) with {
//     ms(s) = s : mm_band(250, 2000) <: * : mm_avg(tau) : max(sfa_eps);
//   };
//   polarity(tau, ref, x) = mm_avg(tau, a*b)
//       / sqrt(max(sfa_eps*sfa_eps, mm_avg(tau, a*a) * mm_avg(tau, b*b))) with {
//     a = ref : mm_band(250, 800);
//     b = x : mm_band(250, 800);
//   };
//
// The microphones stand in a cluster, so they receive the same field: the
// source and the room cancel in the comparison, and what is left is the gain.
// Microphone 1 is the reference, always; a mean would move at every knob.
//
// Beside the two of the specification, each microphone has its broadband RMS
// in dBFS (a sine of peak 1 reads -3.01), the scale of multipink's number.
#pragma once
#include "seam_butterworth.h"

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace Seam { namespace grappolo {

constexpr int    kMaxMics   = 8;
constexpr double kTauSec    = 3.0;     // the averages
constexpr double kSettleSec = 10.0;    // before it, a reading does not count
constexpr double kSilenceDb = -70.0;
constexpr double kClipAt    = 0.999;
constexpr double kClipHoldSec = 3.0;

struct MicReading {
    double levelDb = -120.0;   // broadband RMS, dBFS
    double diffDb  = 0.0;      // over microphone 1, 250 Hz - 2 kHz
    double corr    = 0.0;      // with microphone 1, 250 - 800 Hz, [-1, 1]
    bool present = false, silent = true, clipped = false;
};

struct Snapshot {
    MicReading mic[kMaxMics];
    double seconds    = 0.0;   // observed since the start or the reset
    double sampleRate = 0.0;
};

// The audio, untouched: a copy of the bytes, so even a NaN leaves as it came.
template <class S>
void passThrough(const S* const* in, S* const* out, int channels, int n) {
    for (int c = 0; c < channels; ++c) {
        if (!out[c] || in[c] == out[c]) continue;
        if (in[c]) std::memcpy(out[c], in[c], sizeof(S) * (size_t)n);
        else       std::memset(out[c], 0, sizeof(S) * (size_t)n);   // a silent channel
    }
}

class Matcher {
public:
    Matcher() {
        for (auto& c : ch_) {
            c.hp.setType(ButterworthType::Highpass);
            c.lpDiff.setType(ButterworthType::Lowpass);
            c.lpSign.setType(ButterworthType::Lowpass);
        }
    }

    // Not while process() runs. The triple buffer is left alone, since the
    // window may be reading it.
    void prepare(double fs) {
        fs_   = fs > 0.0 ? fs : 48000.0;
        pole_ = std::exp(-1.0 / (kTauSec * fs_));
        for (auto& c : ch_) {
            c.hp.setFrequency(250.0, fs_);
            c.lpDiff.setFrequency(2000.0, fs_);
            c.lpSign.setFrequency(800.0, fs_);
        }
        clear();
    }

    void requestReset() { resetWanted_.store(true, std::memory_order_release); }

    // Audio thread. Reads in[0 .. min(channels, 8) - 1] and nothing else.
    template <class S>
    void process(const S* const* in, int channels, int n) {
        if (resetWanted_.exchange(false, std::memory_order_acq_rel)) clear();
        const int m = channels < kMaxMics ? channels : kMaxMics;
        for (int i = 0; i < n; ++i) {
            double refSign = 0.0;
            bool clipEnds = false;
            for (int c = 0; c < m; ++c) {
                Channel& k = ch_[c];
                const double x = in[c] ? measurable((double)in[c][i]) : 0.0;
                if (std::fabs(x) >= kClipAt) k.clipLeft = (int64_t)(kClipHoldSec * fs_);
                else if (k.clipLeft > 0 && --k.clipLeft == 0) clipEnds = true;
                const double high = k.hp.tick(x);
                const double d = k.lpDiff.tick(high);
                const double s = k.lpSign.tick(high);
                if (c == 0) refSign = s;
                average(k.msAll,  x * x);
                average(k.msDiff, d * d);
                average(k.msSign, s * s);
                average(k.cross,  s * refSign);
            }
            ++frames_;
            // What clipped is still in the averages, and would read as a gain
            // to turn for ten seconds more: the reading starts again.
            if (clipEnds) restart();
        }
        publish(m);
    }

    // GUI thread, one consumer. False when nothing is new.
    bool tryRead(Snapshot& out) {
        if ((back_.load(std::memory_order_acquire) & kDirty) == 0) return false;
        front_ = back_.exchange(front_, std::memory_order_acq_rel) & kIdxMask;
        out = slots_[front_];
        return true;
    }

private:
    struct Channel {
        ButterworthSVF<4> hp, lpDiff, lpSign;
        double msAll = 0, msDiff = 0, msSign = 0, cross = 0;
        int64_t clipLeft = 0;
    };

    // What enters the filters: a NaN, an Inf or an absurd value from a driver
    // glitch would stay in their states and in the averages for minutes.
    static double measurable(double x) {
        if (!std::isfinite(x)) return 0.0;
        return x > 8.0 ? 8.0 : x < -8.0 ? -8.0 : x;
    }

    void average(double& state, double v) const { state = v + pole_ * (state - v); }

    // The averages and the count; a clip still held on another channel stays.
    void restart() {
        for (auto& c : ch_) {
            c.hp.reset(); c.lpDiff.reset(); c.lpSign.reset();
            c.msAll = c.msDiff = c.msSign = c.cross = 0.0;
        }
        frames_ = 0;
    }
    void clear() {
        restart();
        for (auto& c : ch_) c.clipLeft = 0;
    }

    static double power2db(double p) { return 10.0 * std::log10(p > 1e-12 ? p : 1e-12); }

    void publish(int channels) {
        Snapshot& s = slots_[writeBuf_];
        // An average started from zero reads low by 1 - pole^frames.
        const double begun = 1.0 - std::exp(-(double)frames_ / (kTauSec * fs_));
        const double fix = begun > 0.0 ? 1.0 / begun : 0.0;
        for (int c = 0; c < kMaxMics; ++c) {
            MicReading r;
            if (c < channels) {
                const Channel& k = ch_[c];
                r.present = true;
                r.levelDb = power2db(k.msAll * fix);
                r.diffDb  = power2db(k.msDiff * fix) - power2db(ch_[0].msDiff * fix);
                const double pp = k.msSign * ch_[0].msSign;
                r.corr    = pp > 1e-24 ? k.cross / std::sqrt(pp) : 0.0;
                r.silent  = r.levelDb < kSilenceDb;
                r.clipped = k.clipLeft > 0;
            }
            s.mic[c] = r;
        }
        s.seconds    = (double)frames_ / fs_;
        s.sampleRate = fs_;
        writeBuf_ = back_.exchange(uint8_t(writeBuf_ | kDirty), std::memory_order_acq_rel) & kIdxMask;
    }

    Channel ch_[kMaxMics];
    double  fs_ = 48000.0, pole_ = 0.0;
    int64_t frames_ = 0;
    std::atomic<bool> resetWanted_{false};

    // SPSC triple buffer, as in strx_dsp.h: writer and reader each own one
    // slot, and the third changes hands in one atomic exchange.
    static constexpr uint8_t kIdxMask = 0x03, kDirty = 0x04;
    Snapshot slots_[3];
    std::atomic<uint8_t> back_{0};
    uint8_t writeBuf_ = 1;   // audio thread
    uint8_t front_    = 2;   // GUI thread
};

}} // namespace Seam::grappolo
