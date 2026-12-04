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
// The solver (plan docs/superpowers/plans/2026-11-28-seam-hub-fit-exchange.md,
// *Decisions*, and tools/seam_fit.py, which this follows step by step so the
// two agree): parameters (log2 f, log2 Q, g) per section, bounded to
// 20 Hz..0.45 fs, Q 0.3..10 (4.318, a third of an octave, below the room
// limit), +-18 dB; Levenberg-Marquardt on the weighted squared error; one
// section at a time from three candidates; all of it on a 1/9-octave grid
// that reads the target between the band centres, so that no section can
// hide between them. Fixed arrays, no allocation.
// 2026-12-04: refine, grow, prune, and an active set in the LM. The block in force is the starting point
// and is refitted before anything is added; no section lands within a third
// of an octave of one of its own type; a section worth less than 0.05 dB
// goes; the threshold is 0.5 dB. Nine COMMONs on S.T.ONE had alternated two
// three-section blocks, each stopped just under the old 1 dB (sheet
// 2026-12-04-105841, logs/2026-12-04-bastone-fit-refine.md).
// Written 2026-11-28 by the agent.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include <cmath>
#include <cstring>
#include <utility>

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


// ── the solver ───────────────────────────────────────────────────────────────
constexpr int kMaxSections = 16;
constexpr int kMaxBands = 31;
constexpr int kSubsteps = 3;                                   // 1/9-octave grid
constexpr int kMaxGrid = kMaxBands + (kMaxBands - 1) * (kSubsteps - 1);
constexpr double kFMin = 20.0, kQMin = 0.3, kQMax = 10.0, kGMax = 18.0;
constexpr double kQThirdOctave = 4.318;
constexpr double kSeparationOct = 1.0 / 3.0;   // two sections of one type closer are one section
constexpr double kMinGainDb = 0.05, kH = 1e-6;
constexpr int kLmIter = 60;
constexpr double kLmLambda0 = 1e-3, kLmLambdaMax = 1e10, kLmRelTol = 1e-10;
constexpr double kBoundEps = 1e-9;   // a parameter this close to a bound is on it

struct Settings { int maxCount; double fitLo, fitHi, roomLimit, thresholdDb = 0.5; };

struct Result {
    int count = 0;
    Section s[kMaxSections] = {};
    double rmsDb = 0.0, maxDb = 0.0;
    const char* error = nullptr;
};

namespace detail {

struct Grid { int n = 0; double hz[kMaxGrid], t[kMaxGrid], w[kMaxGrid]; };

inline double clampd(double v, double lo, double hi) { return v < lo ? lo : v > hi ? hi : v; }

inline void clampParams(double* p, int m, double fs, double room) {
    const double lfHi = std::log2(0.45 * fs);
    for (int j = 0; j < m; j += 3) {
        p[j] = clampd(p[j], std::log2(kFMin), lfHi);
        const double qHi = std::pow(2.0, p[j]) < room ? kQThirdOctave : kQMax;
        p[j + 1] = clampd(p[j + 1], std::log2(kQMin), std::log2(qHi));
        p[j + 2] = clampd(p[j + 2], -kGMax, kGMax);
    }
}

// The bounds of parameter j, as clampParams applies them.
inline void bounds(const double* p, int j, double fs, double room, double& lo, double& hi) {
    switch (j % 3) {
        case 0: lo = std::log2(kFMin); hi = std::log2(0.45 * fs); break;
        case 1: lo = std::log2(kQMin); hi = std::log2(std::pow(2.0, p[j - 1]) < room ? kQThirdOctave : kQMax); break;
        default: lo = -kGMax; hi = kGMax; break;
    }
}

inline Section toSection(int type, const double* p3) {
    return {type, std::pow(2.0, p3[0]), std::pow(2.0, p3[1]), p3[2]};
}

inline void errors(const int* types, const double* p, int k, const Grid& g, double fs, double* e) {
    Section secs[kMaxSections];
    for (int j = 0; j < k; ++j) secs[j] = toSection(types[j], p + 3 * j);
    for (int i = 0; i < g.n; ++i) e[i] = g.t[i] - blockDb(secs, k, g.hz[i], fs);
}

inline double sse(const double* e, const double* w, int n) {
    double s = 0.0;
    for (int i = 0; i < n; ++i) s += w[i] * e[i] * e[i];
    return s;
}

// Gaussian elimination with partial pivoting; false when singular.
inline bool solveLinear(double a[][kMaxSections * 3 + 1], int n, double* x) {
    for (int c = 0; c < n; ++c) {
        int piv = c;
        for (int r = c + 1; r < n; ++r) if (std::fabs(a[r][c]) > std::fabs(a[piv][c])) piv = r;
        if (a[piv][c] == 0.0) return false;
        if (piv != c) for (int k = 0; k <= n; ++k) std::swap(a[c][k], a[piv][k]);
        for (int r = c + 1; r < n; ++r) {
            const double f = a[r][c] / a[c][c];
            for (int k = c; k <= n; ++k) a[r][k] -= f * a[c][k];
        }
    }
    for (int c = n - 1; c >= 0; --c) {
        double s = a[c][n];
        for (int k = c + 1; k < n; ++k) s -= a[c][k] * x[k];
        x[c] = s / a[c][c];
    }
    return true;
}

// A block's response is the sum of its sections', so each column of the
// Jacobian needs only its own section, by central differences.
inline void jacobian(const int* types, const double* p, int m, const Grid& g, double fs,
                     double jac[][kMaxSections * 3]) {
    for (int k = 0; k < m; ++k) {
        const int s = k / 3;
        double up[3] = {p[3 * s], p[3 * s + 1], p[3 * s + 2]};
        double dn[3] = {p[3 * s], p[3 * s + 1], p[3 * s + 2]};
        up[k - 3 * s] += kH;
        dn[k - 3 * s] -= kH;
        const Section su = toSection(types[s], up), sd = toSection(types[s], dn);
        for (int i = 0; i < g.n; ++i)
            jac[i][k] = (sectionDb(su, g.hz[i], fs) - sectionDb(sd, g.hz[i], fs)) / (2.0 * kH);
    }
}

inline void lm(const int* types, double* p, int k, const Grid& g, double fs, double room) {
    const int m = 3 * k;
    static thread_local double jac[kMaxGrid][kMaxSections * 3];
    double e[kMaxGrid], et[kMaxGrid], trial[kMaxSections * 3], d[kMaxSections * 3];
    double a[kMaxSections * 3][kMaxSections * 3 + 1];
    errors(types, p, k, g, fs, e);
    double cur = sse(e, g.w, g.n), lam = kLmLambda0;
    for (int it = 0; it < kLmIter; ++it) {
        if (cur == 0.0) break;
        jacobian(types, p, m, g, fs, jac);
        for (int r = 0; r < m; ++r) for (int c = 0; c <= m; ++c) a[r][c] = 0.0;
        for (int i = 0; i < g.n; ++i) {
            if (g.w[i] == 0.0) continue;
            for (int r = 0; r < m; ++r) {
                const double wj = g.w[i] * jac[i][r];
                a[r][m] += wj * e[i];
                for (int c = 0; c < m; ++c) a[r][c] += wj * jac[i][c];
            }
        }
        for (int r = 0; r < m; ++r) a[r][r] += lam * (a[r][r] > 0.0 ? a[r][r] : 1.0);
        // solveLinear works in place: the system is kept for a second solve.
        double a2[kMaxSections * 3][kMaxSections * 3 + 1];
        std::memcpy(a2, a, sizeof a);
        bool solved = solveLinear(a, m, d);
        // Active set (2026-12-04): a parameter on its bound that the step
        // pushes outward is held for this step, and the others are solved
        // without it. Left in, the clamp cut its step at every iteration and
        // the gain zigzagged for sixty, to a point that one ulp decided.
        if (solved) {
            bool held = false;
            for (int j = 0; j < m; ++j) {
                double lo, hi;
                bounds(p, j, fs, room, lo, hi);
                if ((p[j] <= lo + kBoundEps && d[j] < 0.0) || (p[j] >= hi - kBoundEps && d[j] > 0.0)) {
                    for (int c = 0; c < m; ++c) { a2[j][c] = 0.0; a2[c][j] = 0.0; }
                    a2[j][j] = 1.0;
                    a2[j][m] = 0.0;
                    held = true;
                }
            }
            if (held) solved = solveLinear(a2, m, d);
        }
        if (!solved) {
            lam *= 10.0;
            if (lam > kLmLambdaMax) break;
            continue;
        }
        for (int j = 0; j < m; ++j) trial[j] = p[j] + d[j];
        clampParams(trial, m, fs, room);
        errors(types, trial, k, g, fs, et);
        const double st = sse(et, g.w, g.n);
        if (st < cur) {
            const double rel = (cur - st) / cur;
            std::memcpy(p, trial, sizeof(double) * m);
            std::memcpy(e, et, sizeof(double) * g.n);
            cur = st;
            lam /= 10.0;
            if (rel < kLmRelTol) break;
        } else {
            lam *= 10.0;
            if (lam > kLmLambdaMax) break;
        }
    }
}

inline void rmsMax(const int* types, const double* p, int k, const Grid& g, double fs, double& rms, double& mx) {
    double e[kMaxGrid];
    errors(types, p, k, g, fs, e);
    double sw = 0.0;
    for (int i = 0; i < g.n; ++i) sw += g.w[i];
    rms = std::sqrt(sse(e, g.w, g.n) / sw);
    mx = 0.0;
    for (int i = 0; i < g.n; ++i) if (g.w[i] > 0.0 && std::fabs(e[i]) > mx) mx = std::fabs(e[i]);
}

// The band centres and kSubsteps - 1 points between each pair: the target
// linear in log frequency, the weight the smaller of the two bands'.
inline Grid denseGrid(const double* hz, const double* t, const double* w, int n) {
    Grid g;
    for (int i = 0; i < n; ++i) {
        g.hz[g.n] = hz[i]; g.t[g.n] = t[i]; g.w[g.n] = w[i]; ++g.n;
        if (i + 1 == n) break;
        for (int k = 1; k < kSubsteps; ++k) {
            const double a = (double)k / kSubsteps;
            g.hz[g.n] = hz[i] * std::pow(hz[i + 1] / hz[i], a);
            g.t[g.n] = t[i] + (t[i + 1] - t[i]) * a;
            g.w[g.n] = std::fmin(w[i], w[i + 1]);
            ++g.n;
        }
    }
    return g;
}

// Whether a section of `type` other than `skip` lies within kSeparationOct
// of log2Hz (p holds log2 f, log2 Q, g per section).
inline bool near(const int* types, const double* p, int k, int type, double log2Hz, int skip = -1) {
    for (int j = 0; j < k; ++j)
        if (j != skip && types[j] == type && std::fabs(p[3 * j] - log2Hz) < kSeparationOct) return true;
    return false;
}

// Whether the last of k sections sits on one of its own type: the
// measurement cannot tell the two apart, and the first should have moved.
inline bool collides(const int* types, const double* p, int k) {
    return near(types, p, k, types[k - 1], p[3 * (k - 1)], k - 1);
}

// Weighted mean of e over the bands keep() admits; false when none.
template <class Keep>
inline bool weightedMean(const double* e, const Grid& g, Keep keep, double& out) {
    double s = 0.0, sw = 0.0;
    for (int i = 0; i < g.n; ++i)
        if (g.w[i] > 0.0 && keep(i)) { s += g.w[i] * e[i]; sw += g.w[i]; }
    if (sw == 0.0) return false;
    out = s / sw;
    return true;
}

} // namespace detail

// Fit a cascade of at most st.maxCount sections to targetDb at the n band
// centres hz (n <= 31), weighted, starting from the nInit sections of init
// (the block in force; none for a cold fit). See tools/seam_fit.py, fit().
inline Result solve(const double* hz, const double* targetDb, const double* weight, int n, double fs,
                    const Settings& st, const Section* init = nullptr, int nInit = 0) {
    using namespace detail;
    Result r;
    int nw = 0;
    for (int i = 0; i < n; ++i) if (weight[i] > 0.0) ++nw;
    if (n > kMaxBands || nw < 4) { r.error = "fewer than four weighted bands"; return r; }
    const Grid g = denseGrid(hz, targetDb, weight, n);
    const int maxCount = st.maxCount < kMaxSections ? st.maxCount : kMaxSections;
    int types[kMaxSections];
    double p[kMaxSections * 3];
    // Refine: the block in force, refitted whole before anything is added.
    int k = init ? (nInit < maxCount ? nInit : maxCount) : 0;
    if (k < 0) k = 0;
    for (int j = 0; j < k; ++j) {
        types[j] = init[j].type;
        p[3 * j] = std::log2(init[j].hz);
        p[3 * j + 1] = std::log2(init[j].q);
        p[3 * j + 2] = init[j].gainDb;
    }
    clampParams(p, 3 * k, fs, st.roomLimit);
    if (k > 0) lm(types, p, k, g, fs, st.roomLimit);
    double rms, mx;
    rmsMax(types, p, k, g, fs, rms, mx);
    // Grow.
    while (rms > st.thresholdDb && k < maxCount) {
        double e[kMaxGrid];
        errors(types, p, k, g, fs, e);
        Section cands[3];
        int nc = 0;
        int bi = -1;
        double bv = -1.0;
        for (int i = 0; i < g.n; ++i)
            if (g.w[i] > 0.0 && g.w[i] * std::fabs(e[i]) > bv && !near(types, p, k, 1, std::log2(g.hz[i]))) {
                bi = i;
                bv = g.w[i] * std::fabs(e[i]);
            }
        if (bi >= 0) cands[nc++] = {1, g.hz[bi], 2.0, clampd(e[bi], -kGMax, kGMax)};
        const double loF = 2.0 * st.fitLo, hiF = st.fitHi / 2.0;
        double gm;
        if (weightedMean(e, g, [&](int i) { return g.hz[i] < loF; }, gm))
            cands[nc++] = {2, loF, 0.707, clampd(gm, -kGMax, kGMax)};
        if (weightedMean(e, g, [&](int i) { return g.hz[i] > hiF; }, gm))
            cands[nc++] = {3, hiF, 0.707, clampd(gm, -kGMax, kGMax)};
        int bestTypes[kMaxSections];
        double bestP[kMaxSections * 3], bestRms = 0.0, bestMax = 0.0;
        bool have = false;
        for (int c = 0; c < nc; ++c) {
            int ct[kMaxSections];
            double cp[kMaxSections * 3];
            std::memcpy(ct, types, sizeof(int) * k);
            std::memcpy(cp, p, sizeof(double) * 3 * k);
            ct[k] = cands[c].type;
            cp[3 * k] = std::log2(cands[c].hz);
            cp[3 * k + 1] = std::log2(cands[c].q);
            cp[3 * k + 2] = cands[c].gainDb;
            clampParams(cp, 3 * (k + 1), fs, st.roomLimit);
            lm(ct, cp, k + 1, g, fs, st.roomLimit);
            if (collides(ct, cp, k + 1)) continue;
            double cr, cm;
            rmsMax(ct, cp, k + 1, g, fs, cr, cm);
            if (!have || cr < bestRms) {
                have = true;
                std::memcpy(bestTypes, ct, sizeof(int) * (k + 1));
                std::memcpy(bestP, cp, sizeof(double) * 3 * (k + 1));
                bestRms = cr; bestMax = cm;
            }
        }
        if (!have || rms - bestRms < kMinGainDb) break;
        ++k;
        std::memcpy(types, bestTypes, sizeof(int) * k);
        std::memcpy(p, bestP, sizeof(double) * 3 * k);
        rms = bestRms; mx = bestMax;
    }
    // Prune: the section whose removal costs least goes, the rest refitted,
    // while it is worth less than kMinGainDb. Not while the block would stay
    // under the threshold: dropped at one measurement, it would come back at
    // the next.
    while (k > 0) {
        int bestTypes[kMaxSections];
        double bestP[kMaxSections * 3], bestRms = 0.0, bestMax = 0.0;
        bool have = false;
        for (int j = 0; j < k; ++j) {
            int ct[kMaxSections];
            double cp[kMaxSections * 3];
            int m = 0;
            for (int i = 0; i < k; ++i) {
                if (i == j) continue;
                ct[m] = types[i];
                cp[3 * m] = p[3 * i]; cp[3 * m + 1] = p[3 * i + 1]; cp[3 * m + 2] = p[3 * i + 2];
                ++m;
            }
            if (m > 0) lm(ct, cp, m, g, fs, st.roomLimit);
            double cr, cm;
            rmsMax(ct, cp, m, g, fs, cr, cm);
            if (!have || cr < bestRms) {
                have = true;
                std::memcpy(bestTypes, ct, sizeof(int) * m);
                std::memcpy(bestP, cp, sizeof(double) * 3 * m);
                bestRms = cr; bestMax = cm;
            }
        }
        if (bestRms - rms >= kMinGainDb) break;
        --k;
        std::memcpy(types, bestTypes, sizeof(int) * k);
        std::memcpy(p, bestP, sizeof(double) * 3 * k);
        rms = bestRms; mx = bestMax;
    }
    r.count = k;
    for (int j = 0; j < k; ++j) r.s[j] = toSection(types[j], p + 3 * j);
    r.rmsDb = rms;
    r.maxDb = mx;
    return r;
}

// The common block's offset: minus its highest response on a 1/24-octave
// grid from 20 Hz to 20 kHz (below Nyquist), never positive.
inline double headroomDb(const Section* s, int n, double fs) {
    double top = 0.0;
    for (int k = 0;; ++k) {
        const double f = 20.0 * std::pow(2.0, k / 24.0);
        if (f > 20000.0 || f >= 0.5 * fs) break;
        top = std::fmax(top, blockDb(s, n, f, fs));
    }
    return -top;
}

} // namespace Seam::fit
