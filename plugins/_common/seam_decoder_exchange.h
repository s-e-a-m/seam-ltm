//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_exchange.h — which band tables may feed which
// calibration block, and the targets the fit is given (plan 4 of the hub)
//
// The spec's Design 5, *What is measured, and which block it feeds*:
//   common      a D table: Normal, decorrelated pink, bypass off, measured
//               under the common block in force; target T = C + comp_db,
//               C the common sections in force (comp_db is normalised to the
//               table's mid-band mean, so the block's gain stays out).
//   difference  a W table and a D table at the same source level, position,
//               body and cut, under the same difference block, the one in
//               force; P_dip = (4 P_D - P_W) / 3 from level_db, R =
//               10 log10(P_W / P_dip), R0 = R - D_meas, and the block is
//               always fitted whole to T = -R0, weighted by the dipole
//               high-pass's power x^8 / (1 + x^4)^2.
// DiffData is what BASTONE stores, so that when the cut or the body moves the
// block can be refitted without remeasuring: moveDiffData shifts R0 by the
// known change of the model (the bell on W, the high-pass on the dipoles).
// Every refusal is a message the window shows as it is. No SDK, no hub calls:
// these are pure functions of the payloads (seam_hub.h).
// 2026-11-30: a pair must share the chain outside the test selector (common
// block, piece/room, sub), and the difference target is referred to the
// dipoles before their high-pass (differenceTarget).
// Written 2026-11-28 by the agent; the Python reference of the targets is
// tools/seam_fit.py (common_target, difference_target).
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_fit.h"
#include "seam_hub.h"
#include "seam_sections.h"
#include "seam_st.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace Seam::exchange {

constexpr int kBands = SEAM_HUB_BANDS;   // 31
constexpr double kLevelTolDb = 0.05;
constexpr double kHpFloor = 1e-6;

// The ISO 266 centres as strx writes them (1000 * 10^((i - 17) / 10)).
inline double bandHz(int i) { return 1000.0 * std::pow(10.0, (i - 17) / 10.0); }

// The dipole LR4 high-pass's power response.
inline double hpPower(double f, double cut) {
    const double x4 = std::pow(f / cut, 4.0);
    return x4 * x4 / ((1.0 + x4) * (1.0 + x4));
}

struct Target { double hz[kBands], db[kBands], w[kBands]; int n; };

struct DiffData { double r0[kBands]; uint8_t valid[kBands]; int body; double cutHz; };

namespace detail {
inline int bandsOf(const SeamHubBandTable& t) {
    return t.bandCount < 0 ? 0 : t.bandCount > kBands ? kBands : t.bandCount;
}
inline bool isD(const SeamHubBandTable& t) {
    return t.decoder.test == 0 && t.emitterKind == (uint32_t)kSeamHubPink && t.emitterSlots >= 4;
}
inline double setDb(const sections::Set& s, double f, double fs, bool withGain) {
    fit::Section x[sections::kMax];
    for (int i = 0; i < s.count; ++i) x[i] = {(int)s.s[i].type, s.s[i].hz, s.s[i].q, s.s[i].gainDb};
    return fit::blockDb(x, s.count, f, fs) + (withGain ? s.gainDb : 0.0);
}
inline double bellDb(int body, double cut, double f, double fs) {
    const st::Bell b = st::bodyBell((st::Body)body, cut);
    return fit::sectionDb({1, b.f0, b.q, b.gainDb}, f, fs);
}
} // namespace detail

// A D table is a residual of the whole chain in force (spec, Design 5): the
// difference block on W changes P_D, the cut and the body change the bell
// and the dipole high-pass, so all must be the ones in force; piece/room must
// be off, since a choice of timbre is not something to correct (final review
// of plan 4).
inline const char* checkCommon(const SeamHubBandTable& t, uint64_t commonIdInForce, uint64_t differenceIdInForce,
                               int bodyInForce, double cutInForce) {
    if (!t.hasDecoder) return "measured without a decoder on the hub";
    if (t.decoder.bypass) return "measured with bypass on";
    if (t.decoder.pieceOn) return "measured with piece/room on: switch it off to measure";
    if (t.decoder.test != 0) {
        static const char* kTest[5] = {"", "common needs a D table: this is test W", "common needs a D table: this is test X",
                                       "common needs a D table: this is test Y", "common needs a D table: this is test Z"};
        return t.decoder.test <= 4 ? kTest[t.decoder.test] : "common needs a D table";
    }
    if (t.emitterKind != (uint32_t)kSeamHubPink) return "common needs pink noise";
    if (t.emitterSlots < 4) return "common needs decorrelated pink, four slots";
    if (t.decoder.commonId != commonIdInForce) return "measured under another common calibration";
    if (t.decoder.differenceId != differenceIdInForce) return "measured under another difference calibration";
    if ((int)t.decoder.stoneOfModel != bodyInForce) return "measured under another body model";
    if (t.decoder.cutHz != cutInForce) return "measured under another cut";
    return nullptr;
}

inline const char* checkDifference(const SeamHubBandTable& w, const SeamHubBandTable& d,
                                   uint32_t stoneW, uint32_t stoneD, uint64_t differenceIdInForce) {
    if (stoneW != stoneD) return "the two tables name different STONE units";
    if (!w.hasDecoder || !d.hasDecoder) return "measured without a decoder on the hub";
    if (w.decoder.bypass || d.decoder.bypass) return "measured with bypass on";
    if (w.decoder.test != 1) return "the W table is not test W";
    if (!detail::isD(d)) return "the D table is not Normal with decorrelated pink";
    if (std::fabs(w.sourceLevelDb - d.sourceLevelDb) > kLevelTolDb) return "the source levels differ";
    if (w.decoder.stoneOfModel != d.decoder.stoneOfModel) return "measured under different body models";
    if (w.decoder.cutHz != d.decoder.cutHz) return "measured under different cuts";
    if (w.decoder.differenceId != d.decoder.differenceId || w.decoder.differenceId != differenceIdInForce)
        return "measured under another difference calibration";
    // Everything outside the test selector must be the same for both tables,
    // so that it cancels in the ratio: a common block on one of them only
    // reads as a W/dipole difference (2026-11-30, +15.6 dB on W).
    if (w.decoder.commonId != d.decoder.commonId) return "different common blocks: propose a new D in Normal";
    if (w.decoder.pieceOn || d.decoder.pieceOn) return "measured with piece/room on: switch it off to measure";
    if (w.decoder.subOn != d.decoder.subOn || (w.decoder.subOn && w.decoder.subHz != d.decoder.subHz))
        return "different sub high-pass: measure both the same way";
    return nullptr;
}

inline Target commonTarget(const SeamHubBandTable& t, const sections::Set& inForce, double fs,
                           double fitLo, double fitHi) {
    // The sub high-pass belongs to the system, not to the correction: a table
    // measured with it on carries its roll-off, which the common block must
    // not lift. Its known response is put back into the target, and where it
    // is below -20 dB the band weighs nothing.
    Target g{};
    g.n = detail::bandsOf(t);
    const bool sub = t.decoder.subOn && t.decoder.subHz > 0.0;
    for (int i = 0; i < g.n; ++i) {
        const SeamHubBand& b = t.bands[i];
        const double sp = sub ? hpPower(b.hz, t.decoder.subHz) : 1.0;
        g.hz[i] = b.hz;
        g.db[i] = detail::setDb(inForce, b.hz, fs, false) + b.compDb + (sp > 0.0 ? 10.0 * std::log10(sp) : 0.0);
        g.w[i] = (b.settled >= 1.0 && b.hz >= fitLo && b.hz <= fitHi && sp >= 0.01) ? 1.0 : 0.0;
    }
    // Shape, never level: comp_db is referred to the mean of 31.5 Hz-16 kHz,
    // and the bands below Fit Low, which the block never lifts, would pull
    // the fit's range down a few dB at every COMMON (3 dB a round on S.T.ONE,
    // 2026-11-30). The weighted mean comes off, so a level built into the
    // sections in force comes out too; the level moves only with the gain.
    double sw = 0.0, swd = 0.0;
    for (int i = 0; i < g.n; ++i) { sw += g.w[i]; swd += g.w[i] * g.db[i]; }
    if (sw > 0.0)
        for (int i = 0; i < g.n; ++i) g.db[i] -= swd / sw;
    return g;
}

inline DiffData diffData(const SeamHubBandTable& w, const SeamHubBandTable& d,
                         const sections::Set& diffInForce, double fs) {
    DiffData r{};
    r.body = (int)w.decoder.stoneOfModel;
    r.cutHz = w.decoder.cutHz;
    const int n = std::min(detail::bandsOf(w), detail::bandsOf(d));
    for (int i = 0; i < n; ++i) {
        const double pw = std::pow(10.0, w.bands[i].levelDb / 10.0);
        const double pd = std::pow(10.0, d.bands[i].levelDb / 10.0);
        const double pdip = (4.0 * pd - pw) / 3.0;
        const bool ok = w.bands[i].settled >= 1.0 && d.bands[i].settled >= 1.0 && pdip > 0.01 * pd;
        r.valid[i] = ok ? 1 : 0;
        r.r0[i] = ok ? 10.0 * std::log10(pw / pdip) - detail::setDb(diffInForce, bandHz(i), fs, true) : 0.0;
    }
    return r;
}

inline DiffData moveDiffData(const DiffData& in, int body, double cutHz, double fs) {
    DiffData r = in;
    r.body = body;
    r.cutHz = cutHz;
    for (int i = 0; i < kBands; ++i) {
        if (!in.valid[i]) continue;
        const double f = bandHz(i);
        const double hpOld = hpPower(f, in.cutHz), hpNew = hpPower(f, cutHz);
        if (hpOld < kHpFloor || hpNew < kHpFloor) { r.valid[i] = 0; continue; }
        r.r0[i] = in.r0[i] + (detail::bellDb(body, cutHz, f, fs) - detail::bellDb(in.body, in.cutHz, f, fs))
                  - 10.0 * std::log10(hpNew / hpOld);
    }
    return r;
}

// The target is W at the level of the dipoles before their high-pass (spec,
// Design 5), so R aims at -10 log10 hp rather than 0 dB: the measured dipole
// power carries the high-pass, and a 0 dB target would cut W in the
// transition band, where only W carries the low end (2026-11-30: -18 dB at
// 132 Hz). Bands where the high-pass is below kHpFloor weigh nothing.
inline Target differenceTarget(const DiffData& d, double fitLo, double fitHi) {
    Target g{};
    g.n = kBands;
    for (int i = 0; i < kBands; ++i) {
        const double f = bandHz(i);
        const double hp = hpPower(f, d.cutHz);
        const bool ok = d.valid[i] && hp >= kHpFloor && f >= fitLo && f <= fitHi;
        g.hz[i] = f;
        g.db[i] = hp >= kHpFloor ? -d.r0[i] - 10.0 * std::log10(hp) : 0.0;
        g.w[i] = ok ? hp : 0.0;
    }
    return g;
}

// A block in force as the fit's starting point (seam_fit.h, solve): its
// sections without its gain, which the fit never sees. Returns the count.
inline int fromSet(const sections::Set& set, fit::Section out[fit::kMaxSections]) {
    const int n = std::max(0, std::min(fit::kMaxSections, set.count));
    for (int i = 0; i < n; ++i) out[i] = {(int)set.s[i].type, set.s[i].hz, set.s[i].q, set.s[i].gainDb};
    return n;
}

inline sections::Set toSet(const fit::Result& r, double gainDb) {
    sections::Set s;
    s.count = r.count;
    for (int i = 0; i < r.count; ++i)
        s.s[i] = {(sections::Type)r.s[i].type, r.s[i].hz, r.s[i].q, r.s[i].gainDb};
    s.gainDb = gainDb;
    return s;
}

} // namespace Seam::exchange
