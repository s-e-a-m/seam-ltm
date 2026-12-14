//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_decoder_flat.h — the gains FLAT puts in place of the blocks
//
// FAUST REFERENCE (seam.st.lib): stt.bastone(body, fc, test, flat, gw, gf, ...)
//   with flat on, the difference block becomes *(gw) and the common and
//   piece/room blocks become *(gf); gw and gf are chosen here, not in the
//   Faust (docs/superpowers/specs/2026-12-14-bastone-flat-design.md).
//
// FLAT takes the corrections of the place out (difference, common with its
// broadband gain, piece/room) and must not jump in level when it does (#23):
// the calibration often lives in its sections (a -15 dB shelf), so keeping
// only a block's broadband gain would not do. Each removed path is replaced
// by its power gain on pink noise, as the noise really reaches it.
//
// On a 1/24-octave grid pink noise has equal power per point, so a mean over
// the grid is a mean on pink noise. The grid spans strx's 31 third-octave
// bands edge to edge (17.8 Hz - 22.4 kHz, under 0.49 fs), the audible band as
// the suite measures it: stopping at 20 kHz exactly left FLAT 2 dB low with
// the LEAP preset, whose +18 dB shelf puts most of the power in the top
// bands; going on to Nyquist would count power nobody hears. With
//
//   B(f) = |body bell|^2           what W carries (the all-pass is unity)
//   L(f) = |LR4 high-pass(cut)|^2  what each dipole carries
//   D(f) = |difference block|^2    on W
//   C(f) = |common block|^2 |piece/room|^2   on each face
//
//   gw^2 = sum B D / sum B
//   gf^2 = sum (B D + 3 L) C / sum (B gw^2 + 3 L)
//
// The second line is the matrix: a face is (W +- Y +- Z +- X) / 2, so from
// four independent pink inputs of equal power a face receives B + 3 L times
// a quarter, W through the difference block when corrected, through gw when
// flat. Matching the face's total power on both sides gives gf.
//
// With nothing to remove the gains are exactly 1.0 (not 1 within rounding),
// so FLAT then equals the corrected chain bit for bit.
//
// The responses are those of fit::sectionDb (the bilinear transform, warping
// near Nyquist included), in power and with each section's constants
// prepared once, since the engine calls this on the audio thread whenever a
// target moves. No allocation.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "seam_piece.h"
#include "seam_sections.h"
#include "seam_st.h"

#include <cmath>

namespace Seam::decoder::flat {

struct Gains { double w = 1.0, f = 1.0; };

namespace detail {

// One second-order section, ready to be evaluated at any frequency.
// type as SeamHubSectionType: 1 peak, 2 low shelf, 3 high shelf.
struct Prepared { int type; double tanHz, A, sa, q; };

inline Prepared prepare(int type, double hz, double q, double gainDb, double fs) {
    const double A = std::pow(10.0, gainDb / 40.0);
    return {type, std::tan(M_PI * std::fmin(hz, 0.45 * fs) / fs), A, std::sqrt(A), q};
}

// |N(jW)|^2 / |D(jW)|^2, as fit::detail::ratio2.
inline double ratio2(double a2, double a1, double a0, double b2, double b1, double b0, double w) {
    const double w2 = w * w;
    const double nr = a0 - a2 * w2, ni = a1 * w;
    const double dr = b0 - b2 * w2, di = b1 * w;
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}

// The power response at tan(pi f / fs) = tanF (fit::sectionDb, in power).
inline double power(const Prepared& s, double tanF) {
    const double w = tanF / s.tanHz, A = s.A, sa = s.sa, q = s.q;
    switch (s.type) {
        case 2:  return A * A * ratio2(1.0, sa / q, A, A, sa / q, 1.0, w);
        case 3:  return A * A * ratio2(A, sa / q, 1.0, 1.0, sa / q, A, w);
        default: return ratio2(1.0, A / q, 1.0, 1.0, 1.0 / (A * q), 1.0, w);
    }
}

inline bool empty(const sections::Set& s) { return s.count == 0 && s.gainDb == 0.0; }

} // namespace detail

inline Gains gains(const sections::Set& diff, const sections::Set& common,
                   const piece::PieceSection (&pc)[piece::kSections],
                   const st::Bell& bell, double cutHz, double fs) {
    using namespace detail;
    bool pieceOn = false;
    for (const auto& p : pc) pieceOn = pieceOn || p.on;
    const bool noDiff = empty(diff);
    if (noDiff && empty(common) && !pieceOn) return {};

    const Prepared b = prepare(1, bell.f0, bell.q, bell.gainDb, fs);
    Prepared d[sections::kMax], c[sections::kMax + piece::kSections];
    for (int i = 0; i < diff.count; ++i)
        d[i] = prepare((int)diff.s[i].type, diff.s[i].hz, diff.s[i].q, diff.s[i].gainDb, fs);
    int nc = 0;
    for (int i = 0; i < common.count; ++i)
        c[nc++] = prepare((int)common.s[i].type, common.s[i].hz, common.s[i].q, common.s[i].gainDb, fs);
    for (const auto& p : pc)
        if (p.on) c[nc++] = prepare((int)p.type, p.hz, p.q, p.gainDb, fs);
    const double dGain = std::pow(10.0, diff.gainDb / 10.0);
    const double cGain = std::pow(10.0, common.gainDb / 10.0);
    const double tanCut = std::tan(M_PI * std::fmin(cutHz, 0.45 * fs) / fs);

    double sB = 0.0, sBD = 0.0, sL = 0.0, sFaceC = 0.0;
    // The span of strx's 31 bands, edges included (17.8 Hz - 22.4 kHz, kept
    // under 0.49 fs as strx keeps its top band).
    const double fLo = 20.0 * std::pow(10.0, -0.05), fHi = std::fmin(20000.0 * std::pow(10.0, 0.05), 0.49 * fs);
    for (int k = 0;; ++k) {
        const double f = fLo * std::pow(2.0, k / 24.0);
        if (f > fHi) break;
        const double t = std::tan(M_PI * f / fs);
        const double B = power(b, t);
        const double u4 = std::pow(t / tanCut, 4.0);
        const double hp = u4 / (1.0 + u4);
        const double L = hp * hp;
        double D = dGain;
        for (int i = 0; i < diff.count; ++i) D *= power(d[i], t);
        double C = cGain;
        for (int i = 0; i < nc; ++i) C *= power(c[i], t);
        sB += B; sBD += B * D; sL += L;
        sFaceC += (B * D + 3.0 * L) * C;
    }
    Gains g;
    const double w2 = noDiff ? 1.0 : sBD / sB;
    g.w = noDiff ? 1.0 : std::sqrt(w2);
    g.f = std::sqrt(sFaceC / (sB * w2 + 3.0 * sL));
    return g;
}

} // namespace Seam::decoder::flat
