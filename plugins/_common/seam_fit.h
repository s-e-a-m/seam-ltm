//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_fit.h — the fit of a calibration block (plan 4 of the hub)
//
// REFERENCE: tools/seam_fit.py, the same algorithm in the Python standard
// library; tests/seam_fit_test.cpp holds the two to 0.01 dB per band on the
// reference's own cases (tests/ref/seam_fit_ref.h). The fit is not DSP, so
// its specification is that reference and not Faust (spec, Constraints).
//
// The section response. A calibration section is a TPT state-variable
// filter (seam_svf.h, as fi.svf): bilinear, prewarped at its own frequency.
// Its magnitude at f is therefore its analog prototype's at
//   Omega = tan(pi f / fs) / tan(pi fc / fs),
// exactly, with A = 10^(g/40):
//   peak        (s^2 + s A/Q + 1) / (s^2 + s/(A Q) + 1)
//   low shelf   A (s^2 + s sqrt(A)/Q + A) / (A s^2 + s sqrt(A)/Q + 1)
//   high shelf  A (A s^2 + s sqrt(A)/Q + 1) / (s^2 + s sqrt(A)/Q + A)
// Fitting at the decoder's sample rate fits what the decoder plays, the
// warping near Nyquist included. A cascade's response in dB is the sum of
// its sections', which is what lets the solver build its Jacobian section
// by section.
// Written 2026-11-28 by the agent.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include <cmath>

namespace Seam::fit {

// type as SeamHubSectionType: 1 peak, 2 low shelf, 3 high shelf.
struct Section { int type; double hz, q, gainDb; };

namespace detail {
// |N(jW)|^2 / |D(jW)|^2 for N = a2 s^2 + a1 s + a0, D = b2 s^2 + b1 s + b0.
inline double ratio2(double a2, double a1, double a0, double b2, double b1, double b0, double w) {
    const double w2 = w * w;
    const double nr = a0 - a2 * w2, ni = a1 * w;
    const double dr = b0 - b2 * w2, di = b1 * w;
    return (nr * nr + ni * ni) / (dr * dr + di * di);
}
} // namespace detail

inline double sectionDb(const Section& s, double f, double fs) {
    const double w = std::tan(M_PI * f / fs) / std::tan(M_PI * s.hz / fs);
    const double A = std::pow(10.0, s.gainDb / 40.0);
    const double sa = std::sqrt(A), q = s.q;
    double m2;
    switch (s.type) {
        case 2:  m2 = A * A * detail::ratio2(1.0, sa / q, A, A, sa / q, 1.0, w); break;
        case 3:  m2 = A * A * detail::ratio2(A, sa / q, 1.0, 1.0, sa / q, A, w); break;
        default: m2 = detail::ratio2(1.0, A / q, 1.0, 1.0, 1.0 / (A * q), 1.0, w); break;
    }
    return 10.0 * std::log10(m2);
}

inline double blockDb(const Section* s, int n, double f, double fs) {
    double db = 0.0;
    for (int i = 0; i < n; ++i) db += sectionDb(s[i], f, fs);
    return db;
}

} // namespace Seam::fit
