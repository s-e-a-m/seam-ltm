//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_sections.h — calibration sections and their block
//
// FAUST REFERENCE (seam.st.lib): stt.section, stt.sections
//   section(1, f, q, g) = fi.svf.bell(f, q, g)    // peaking
//   section(2, f, q, g) = fi.svf.ls(f, q, g)      // low shelf
//   section(3, f, q, g) = fi.svf.hs(f, q, g)      // high shelf
//   sections(lst)       = the sections of lst, in order
//
// A calibration is a list of second-order, minimum-phase sections, which is
// what makes it readable as an analogue topology (spec, Anti-goals): type,
// frequency, Q, gain. The type numbers are the hub's SeamHubSectionType, so a
// `sections` proposal and a block hold the same values; kMax is
// SEAM_HUB_MAX_SECTIONS.
//
// sanitize() is the one gate between the outside (a preset, a proposal, a
// fit) and Svf::design: a section with an unknown type, a non-finite value or
// a Q that is not positive is dropped, the others are clamped to ranges that
// design safely, and their order is kept. The Faust assumes values already
// inside these ranges. Cascade::design also clamps each frequency to 0.45 fs,
// since tan() turns negative past Nyquist (seam_svf.h).
//
// CalBlock swaps a whole calibration without a click: the new set is designed
// into a second cascade, cleared, and the output crosses linearly from the
// running cascade to it over 50 ms. Linear, not equal-power: the two outputs
// are the same signal through two close filters, so they are correlated and
// equal gain keeps the level. The fresh cascade starts from zero state; its
// start-up ringing enters scaled by the fade's small early weights. A set
// that arrives during a fade waits for it to end, and only the latest one is
// kept, so a burst of presets costs one fade per 50 ms and ends on the last.
// All of it runs on the audio thread and allocates nothing.
// Written 2026-11-28 for the decoder engine (plan 3 of the hub).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_svf.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Seam::sections {

enum class Type : uint32_t { Peak = 1, LowShelf = 2, HighShelf = 3 };

struct Section { Type type; double hz, q, gainDb; };

constexpr int kMax = 16;   // SEAM_HUB_MAX_SECTIONS

struct Set {
    int count = 0;
    Section s[kMax] = {};
    // A broadband gain before the cascade: the common block's headroom
    // offset (spec, Design 5, *The fit*), always <= 0 from the fit. Part of
    // the set, so it crossfades with the sections (plan 4).
    double gainDb = 0.0;
};

constexpr double kHzMin = 10.0, kHzMax = 24000.0;
constexpr double kQMin = 0.1, kQMax = 20.0;
constexpr double kGainMin = -24.0, kGainMax = 24.0;
constexpr double kBlockGainMin = -48.0, kBlockGainMax = 24.0;

inline Set sanitize(const Set& in) {
    Set out;
    out.gainDb = std::isfinite(in.gainDb) ? std::clamp(in.gainDb, kBlockGainMin, kBlockGainMax) : 0.0;
    const int n = std::max(0, std::min(kMax, in.count));
    for (int i = 0; i < n; ++i) {
        const Section& x = in.s[i];
        const uint32_t t = (uint32_t)x.type;
        if (t < 1 || t > 3) continue;
        if (!std::isfinite(x.hz) || !std::isfinite(x.q) || !std::isfinite(x.gainDb)) continue;
        if (x.q <= 0.0) continue;
        out.s[out.count++] = {x.type, std::clamp(x.hz, kHzMin, kHzMax),
                              std::clamp(x.q, kQMin, kQMax),
                              std::clamp(x.gainDb, kGainMin, kGainMax)};
    }
    return out;
}

// Field by field, the sections in force only (the slots past count are not
// part of a set).
inline bool same(const Set& a, const Set& b) {
    if (a.count != b.count || a.gainDb != b.gainDb) return false;
    for (int i = 0; i < a.count; ++i)
        if (a.s[i].type != b.s[i].type || a.s[i].hz != b.s[i].hz || a.s[i].q != b.s[i].q ||
            a.s[i].gainDb != b.s[i].gainDb) return false;
    return true;
}

inline Svf::Type svfType(Type t) {
    switch (t) {
        case Type::LowShelf:  return Svf::Type::LowShelf;
        case Type::HighShelf: return Svf::Type::HighShelf;
        default:              return Svf::Type::Bell;
    }
}

class Cascade {
public:
    // The set is taken as given (sanitize first); only the frequency is
    // clamped here, because only here is the sample rate known.
    void design(const Set& set, double fs) {
        count_ = std::max(0, std::min(kMax, set.count));
        for (int i = 0; i < count_; ++i) {
            const Section& x = set.s[i];
            f_[i].design(fs, svfType(x.type), std::min(x.hz, 0.45 * fs), x.q, x.gainDb);
        }
    }
    double tick(double x) {
        for (int i = 0; i < count_; ++i) x = f_[i].tick(x);
        return x;
    }
    void reset() { for (auto& f : f_) f.reset(); }
    bool empty() const { return count_ == 0; }
    bool isSubnormal() const {
        for (int i = 0; i < count_; ++i) if (f_[i].isSubnormal()) return true;
        return false;
    }

private:
    Svf f_[kMax];
    int count_ = 0;
};

class CalBlock {
public:
    static constexpr double kFadeSeconds = 0.050;

    // Installs the latest set asked for at once, with no fade: activation is
    // not a swap the listener hears.
    void prepare(double fs) {
        fs_ = fs;
        fadeLen_ = std::max(1, (int)std::lround(kFadeSeconds * fs));
        if (hasPending_) current_ = pending_;
        else if (fading_) current_ = target_;
        hasPending_ = fading_ = false;
        c_[active_].design(current_, fs_);
        c_[active_].reset();
        g_[active_] = linear(current_.gainDb);
    }

    void reset() { c_[0].reset(); c_[1].reset(); }

    // Audio thread. The set is sanitized here, whatever its source.
    // A set equal to the one in force, or to the one being faded to, changes
    // nothing: a host re-sends state on a preset recalled again or a project
    // reloaded, and a fade through a cold cascade is not free (a narrow low
    // section rings up slower than 50 ms; final review of plan 3).
    void setTarget(const Set& set) {
        const Set s = sanitize(set);
        if (fading_) {
            if (same(s, target_)) { hasPending_ = false; return; }   // the latest wish is the fade's own
            pending_ = s; hasPending_ = true;
            return;
        }
        if (same(s, current_)) return;
        startFade(s);
    }

    double tick(double x) {
        // The gain before the cascade, as the Faust (stt.gsections).
        if (!fading_) return c_[active_].tick(g_[active_] * x);
        const int next = 1 - active_;
        const double y0 = c_[active_].tick(g_[active_] * x);
        const double y1 = c_[next].tick(g_[next] * x);
        ++pos_;
        const double w = (double)pos_ / (double)fadeLen_;
        // At w = 1 this is exactly y1, so the handover leaves no residue.
        const double y = (1.0 - w) * y0 + w * y1;
        if (pos_ >= fadeLen_) {
            active_ = next;
            current_ = target_;
            fading_ = false;
            if (hasPending_) { hasPending_ = false; startFade(pending_); }
        }
        return y;
    }

    bool fading() const { return fading_; }
    // The set in force: during a fade, still the old one.
    const Set& current() const { return current_; }
    bool isSubnormal() const { return c_[0].isSubnormal() || c_[1].isSubnormal(); }

private:
    void startFade(const Set& s) {
        target_ = s;
        const int next = 1 - active_;
        c_[next].design(s, fs_);
        c_[next].reset();
        g_[next] = linear(s.gainDb);
        pos_ = 0;
        fading_ = true;
    }

    static double linear(double db) { return std::pow(10.0, db / 20.0); }

    double fs_ = 48000.0;
    double g_[2] = {1.0, 1.0};
    int fadeLen_ = 2400, pos_ = 0, active_ = 0;
    bool fading_ = false, hasPending_ = false;
    Set current_, target_, pending_;
    Cascade c_[2];
};

} // namespace Seam::sections
