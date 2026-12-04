#!/usr/bin/env python3
"""The fit of a calibration block: the Python reference (plan 4 of the hub).

The C++ in plugins/_common/seam_fit.h runs the same algorithm and must agree
with this file within 0.01 dB per band (tests/seam_fit_test.cpp, on the cases
written by `--emit-ref`). The fit is not DSP, so its specification is this
reference and not Faust (spec docs/superpowers/specs/2026-11-25-seam-hub-design.md,
Constraints). Standard library only: it must run on a bare python3, as
tools/check-uidesc.py.

The section response is the TPT state-variable filter's (seam_svf.h, as
fi.svf): its analog prototype at Omega = tan(pi f/fs) / tan(pi fc/fs), with
A = 10^(g/40); types as SeamHubSectionType (1 peak, 2 low shelf, 3 high shelf).
Written 2026-11-28 by the agent.
"""
import math
import os


def _ratio2(a2, a1, a0, b2, b1, b0, w):
    w2 = w * w
    nr, ni = a0 - a2 * w2, a1 * w
    dr, di = b0 - b2 * w2, b1 * w
    return (nr * nr + ni * ni) / (dr * dr + di * di)


def section_db(type_, hz, q, gain_db, f, fs):
    """Magnitude in dB of one section at f, sample rate fs."""
    w = math.tan(math.pi * f / fs) / math.tan(math.pi * hz / fs)
    a = 10.0 ** (gain_db / 40.0)
    sa = math.sqrt(a)
    if type_ == 2:
        m2 = a * a * _ratio2(1.0, sa / q, a, a, sa / q, 1.0, w)
    elif type_ == 3:
        m2 = a * a * _ratio2(a, sa / q, 1.0, 1.0, sa / q, a, w)
    else:
        m2 = _ratio2(1.0, a / q, 1.0, 1.0, 1.0 / (a * q), 1.0, w)
    return 10.0 * math.log10(m2)


def block_db(sections, f, fs):
    """A cascade's magnitude in dB: the sum of its sections'."""
    db = 0.0
    for s in sections:
        db += section_db(s[0], s[1], s[2], s[3], f, fs)
    return db


# ── the solver ───────────────────────────────────────────────────────────────
# Spec limits (Design 5, *The fit*) and the plan's choices
# (docs/superpowers/plans/2026-11-28-seam-hub-fit-exchange.md, *Decisions*).
F_MIN = 20.0
Q_MIN, Q_MAX = 0.3, 10.0
G_MAX = 18.0
Q_THIRD_OCTAVE = 4.318        # sqrt(2^(1/3)) / (2^(1/3) - 1): one third of an octave
THRESHOLD_DB = 0.5           # 1.0 until 2026-12-04: every COMMON stopped at three sections
SEPARATION_OCT = 1.0 / 3.0   # two sections of one type closer than a band are one section
MIN_GAIN_DB = 0.05            # a section that improves the RMS by less is not added
H = 1e-6
LM_ITER, LM_LAMBDA0, LM_LAMBDA_MAX, LM_REL_TOL = 60, 1e-3, 1e10, 1e-10
BOUND_EPS = 1e-9              # a parameter this close to a bound is on it


class FitResult:
    def __init__(self, sections, rms_db, max_db, error=None):
        self.sections = sections
        self.rms_db = rms_db
        self.max_db = max_db
        self.error = error
        self.offset_db = 0.0


def _clamp(v, lo, hi):
    return lo if v < lo else hi if v > hi else v


def _clamp_params(p, fs, room):
    """p = [log2 f, log2 Q, g] per section, flat; clamped in place."""
    lf_hi = math.log2(0.45 * fs)
    for j in range(0, len(p), 3):
        p[j] = _clamp(p[j], math.log2(F_MIN), lf_hi)
        q_hi = Q_THIRD_OCTAVE if 2.0 ** p[j] < room else Q_MAX
        p[j + 1] = _clamp(p[j + 1], math.log2(Q_MIN), math.log2(q_hi))
        p[j + 2] = _clamp(p[j + 2], -G_MAX, G_MAX)


def _bounds(p, j, fs, room):
    """The bounds of parameter j, as _clamp_params applies them."""
    k = j % 3
    if k == 0:
        return math.log2(F_MIN), math.log2(0.45 * fs)
    if k == 1:
        q_hi = Q_THIRD_OCTAVE if 2.0 ** p[j - 1] < room else Q_MAX
        return math.log2(Q_MIN), math.log2(q_hi)
    return -G_MAX, G_MAX


def _to_sections(types, p):
    return [(types[k], math.pow(2.0, p[3 * k]), math.pow(2.0, p[3 * k + 1]), p[3 * k + 2])
            for k in range(len(types))]


def _to_params(sections):
    p = []
    for t, hz, q, g in sections:
        p += [math.log2(hz), math.log2(q), g]
    return p


def _errors(types, p, hz, target, fs):
    secs = _to_sections(types, p)
    return [target[i] - block_db(secs, hz[i], fs) for i in range(len(hz))]


def _sse(e, w):
    s = 0.0
    for i in range(len(e)):
        s += w[i] * e[i] * e[i]
    return s


def _solve(m, b):
    """Gaussian elimination with partial pivoting; m is n x n, b length n."""
    n = len(b)
    a = [row[:] + [b[i]] for i, row in enumerate(m)]
    for c in range(n):
        piv = c
        for r in range(c + 1, n):
            if abs(a[r][c]) > abs(a[piv][c]):
                piv = r
        if a[piv][c] == 0.0:
            return None
        a[c], a[piv] = a[piv], a[c]
        for r in range(c + 1, n):
            f = a[r][c] / a[c][c]
            for k in range(c, n + 1):
                a[r][k] -= f * a[c][k]
    x = [0.0] * n
    for c in range(n - 1, -1, -1):
        s = a[c][n]
        for k in range(c + 1, n):
            s -= a[c][k] * x[k]
        x[c] = s / a[c][c]
    return x


def _jacobian(types, p, hz, fs):
    """d(response_i)/d(p_k): a block's response is the sum of its sections',
    so each column needs only its own section, by central differences."""
    n, m = len(hz), len(p)
    jac = [[0.0] * m for _ in range(n)]
    for k in range(m):
        s = k // 3
        up, dn = p[3 * s:3 * s + 3], p[3 * s:3 * s + 3]
        up[k - 3 * s] += H
        dn[k - 3 * s] -= H
        su = (types[s], math.pow(2.0, up[0]), math.pow(2.0, up[1]), up[2])
        sd = (types[s], math.pow(2.0, dn[0]), math.pow(2.0, dn[1]), dn[2])
        for i in range(n):
            jac[i][k] = (section_db(*su, hz[i], fs) - section_db(*sd, hz[i], fs)) / (2.0 * H)
    return jac


def _lm(types, p, hz, target, w, fs, room):
    """Levenberg-Marquardt on the weighted squared error, in place."""
    e = _errors(types, p, hz, target, fs)
    sse = _sse(e, w)
    lam = LM_LAMBDA0
    m = len(p)
    for _ in range(LM_ITER):
        if sse == 0.0:
            break
        jac = _jacobian(types, p, hz, fs)
        a = [[0.0] * m for _ in range(m)]
        g = [0.0] * m
        for i in range(len(hz)):
            if w[i] == 0.0:
                continue
            for r in range(m):
                wj = w[i] * jac[i][r]
                g[r] += wj * e[i]
                for c in range(m):
                    a[r][c] += wj * jac[i][c]
        for r in range(m):
            a[r][r] += lam * (a[r][r] if a[r][r] > 0.0 else 1.0)
        d = _solve(a, g)
        # Active set (2026-12-04): a parameter on its bound that the step
        # pushes outward is held for this step, and the others are solved
        # without it. Left in, the clamp cut its step at every iteration and
        # the gain zigzagged for sixty, to a point that one ulp decided.
        if d is not None:
            held = []
            for j in range(m):
                lo, hi = _bounds(p, j, fs, room)
                if (p[j] <= lo + BOUND_EPS and d[j] < 0.0) or (p[j] >= hi - BOUND_EPS and d[j] > 0.0):
                    held.append(j)
            if held:
                for j in held:
                    for c in range(m):
                        a[j][c] = 0.0
                        a[c][j] = 0.0
                    a[j][j] = 1.0
                    g[j] = 0.0
                d = _solve(a, g)
        if d is None:
            lam *= 10.0
            if lam > LM_LAMBDA_MAX:
                break
            continue
        trial = [p[k] + d[k] for k in range(m)]
        _clamp_params(trial, fs, room)
        et = _errors(types, trial, hz, target, fs)
        st = _sse(et, w)
        if st < sse:
            rel = (sse - st) / sse
            p[:] = trial
            e, sse = et, st
            lam /= 10.0
            if rel < LM_REL_TOL:
                break
        else:
            lam *= 10.0
            if lam > LM_LAMBDA_MAX:
                break
    return sse


def _rms_max(types, p, hz, target, w, fs):
    e = _errors(types, p, hz, target, fs)
    sw = sum(w)
    rms = math.sqrt(_sse(e, w) / sw)
    mx = 0.0
    for i in range(len(e)):
        if w[i] > 0.0 and abs(e[i]) > mx:
            mx = abs(e[i])
    return rms, mx


def _weighted_mean(e, w, keep):
    s = sw = 0.0
    for i in range(len(e)):
        if w[i] > 0.0 and keep(i):
            s += w[i] * e[i]
            sw += w[i]
    return None if sw == 0.0 else s / sw


SUBSTEPS = 3                  # points per third-octave interval: a 1/9-octave grid


def dense_grid(hz, target, weight):
    """The grid the fit works on: the band centres and SUBSTEPS - 1 points
    between each pair, the target read linearly in log frequency and the
    weight the smaller of the two bands'. A section narrower than the bands
    would otherwise hide between their centres (plan 4, Task 3: a +16 dB
    peak at Q 9 sat between 630 and 800 Hz on S.T.ONE's difference)."""
    gh, gt, gw = [], [], []
    for i in range(len(hz)):
        gh.append(hz[i]); gt.append(target[i]); gw.append(weight[i])
        if i + 1 == len(hz):
            break
        for k in range(1, SUBSTEPS):
            a = k / SUBSTEPS
            gh.append(hz[i] * math.pow(hz[i + 1] / hz[i], a))
            gt.append(target[i] + (target[i + 1] - target[i]) * a)
            gw.append(min(weight[i], weight[i + 1]))
    return gh, gt, gw


def _near(types, p, type_, log2_hz, skip=-1):
    """Whether a section of type_ in the block lies within SEPARATION_OCT of log2_hz."""
    for k in range(len(types)):
        if k != skip and types[k] == type_ and abs(p[3 * k] - log2_hz) < SEPARATION_OCT:
            return True
    return False


def _collides(types, p):
    """Whether the last section sits on one of the same type: the measurement
    cannot tell two of them apart, and the first one should have moved."""
    k = len(types) - 1
    return _near(types, p, types[k], p[3 * k], skip=k)


def fit(hz, target_db, weight, fs, max_count, fit_lo, fit_hi, room_limit, threshold_db=THRESHOLD_DB,
        init=()):
    """Fit a cascade of at most max_count sections to target_db at hz.

    Refine, then grow, then prune (2026-12-04):
    - refine: the sections of init (the block in force) are the starting
      point, and a joint LM moves them all before anything is added, so a
      new measurement corrects the block rather than replacing it;
    - grow, one section at a time while the RMS is over threshold_db: three
      candidates (a peak at the worst weighted point at least SEPARATION_OCT
      from every peak, a low shelf at 2 fit_lo, a high shelf at fit_hi / 2),
      each followed by a joint LM over every section; a candidate that lands
      within SEPARATION_OCT of a section of its own type is refused, since
      there the answer is to change that section, which the LM already
      tried; the best kept, unless it gains less than MIN_GAIN_DB;
    - prune: the section whose removal costs least goes, the rest refitted,
      while it is worth less than MIN_GAIN_DB. Not while the block would stay
      under threshold_db: a section dropped at one measurement comes back at
      the next, which is the flip this order exists to stop.
    """
    if sum(1 for x in weight if x > 0.0) < 4:
        return FitResult([], 0.0, 0.0, "fewer than four weighted bands")
    hz, target_db, w = dense_grid(hz, target_db, weight)
    n = len(hz)
    init = list(init)[:max_count]
    types = [s[0] for s in init]
    p = _to_params(init)
    _clamp_params(p, fs, room_limit)
    if types:
        _lm(types, p, hz, target_db, w, fs, room_limit)
    rms, mx = _rms_max(types, p, hz, target_db, w, fs)
    while rms > threshold_db and len(types) < max_count:
        e = _errors(types, p, hz, target_db, fs)
        cands = []
        best_i, best_v = -1, -1.0
        for i in range(n):
            if w[i] > 0.0 and w[i] * abs(e[i]) > best_v and not _near(types, p, 1, math.log2(hz[i])):
                best_i, best_v = i, w[i] * abs(e[i])
        if best_i >= 0:
            cands.append((1, hz[best_i], 2.0, _clamp(e[best_i], -G_MAX, G_MAX)))
        lo_f, hi_f = 2.0 * fit_lo, fit_hi / 2.0
        g = _weighted_mean(e, w, lambda i: hz[i] < lo_f)
        if g is not None:
            cands.append((2, lo_f, 0.707, _clamp(g, -G_MAX, G_MAX)))
        g = _weighted_mean(e, w, lambda i: hz[i] > hi_f)
        if g is not None:
            cands.append((3, hi_f, 0.707, _clamp(g, -G_MAX, G_MAX)))
        best = None
        for c in cands:
            ct = types + [c[0]]
            cp = p + _to_params([c])
            _clamp_params(cp, fs, room_limit)
            _lm(ct, cp, hz, target_db, w, fs, room_limit)
            if _collides(ct, cp):
                continue
            cr, cm = _rms_max(ct, cp, hz, target_db, w, fs)
            if best is None or cr < best[2]:
                best = (ct, cp, cr, cm)
        if best is None or rms - best[2] < MIN_GAIN_DB:
            break
        types, p, rms, mx = best
    while types:
        best = None
        for j in range(len(types)):
            ct = types[:j] + types[j + 1:]
            cp = p[:3 * j] + p[3 * j + 3:]
            if ct:
                _lm(ct, cp, hz, target_db, w, fs, room_limit)
            cr, cm = _rms_max(ct, cp, hz, target_db, w, fs)
            if best is None or cr < best[2]:
                best = (ct, cp, cr, cm)
        if best[2] - rms >= MIN_GAIN_DB:
            break
        types, p, rms, mx = best
    return FitResult(_to_sections(types, p), rms, mx)


def headroom_db(sections, fs):
    """The common block's offset: minus its highest response on a 1/24-octave
    grid from 20 Hz to 20 kHz, and never positive."""
    top = 0.0
    k = 0
    while True:
        f = 20.0 * math.pow(2.0, k / 24.0)
        if f > 20000.0 or f >= 0.5 * fs:
            break
        top = max(top, block_db(sections, f, fs))
        k += 1
    return -top


# ── tables and targets ───────────────────────────────────────────────────────
def read_strx_table(path):
    """A band table as strx writes it (strx_export.h)."""
    t = {"hz": [], "comp_db": [], "level_db": [], "settled": [], "fs": 48000.0, "source_db": None}
    with open(path, encoding="utf-8") as f:
        for line in f:
            if line.startswith("sample-rate:"):
                t["fs"] = float(line.split()[1])
            elif line.startswith("source:") and " dB" in line:
                t["source_db"] = float(line.rsplit(" dB", 1)[0].split()[-1])
            parts = line.split()
            if len(parts) == 5 and parts[0][0].isdigit():
                try:
                    v = [float(x) for x in parts[1:]]
                except ValueError:
                    continue
                t["hz"].append(v[0])
                t["comp_db"].append(v[1])
                t["level_db"].append(v[2])
                t["settled"].append(v[3])
    t["band_count"] = len(t["hz"])
    return t


def common_target(table, in_force, fit_lo, fit_hi):
    """T = C + comp_db - its weighted mean, C the common sections in force (without their gain).

    Shape, never level (2026-11-30): comp_db is referred to the mean of
    31.5 Hz-16 kHz, and the bands below Fit Low would otherwise pull the
    fit's range down at every COMMON.
    """
    fs = table["fs"]
    target, weight = [], []
    for i, f in enumerate(table["hz"]):
        target.append(block_db(in_force, f, fs) + table["comp_db"][i])
        ok = table["settled"][i] >= 1.0 and fit_lo <= f <= fit_hi
        weight.append(1.0 if ok else 0.0)
    sw = sum(weight)
    if sw > 0.0:
        m = sum(w * t for w, t in zip(weight, target)) / sw
        target = [t - m for t in target]
    return target, weight


def hp_power(f, cut):
    """The dipole LR4 high-pass's power response: x^8 / (1 + x^4)^2."""
    x4 = (f / cut) ** 4
    return x4 * x4 / ((1.0 + x4) * (1.0 + x4))


HP_FLOOR = 1e-6


def difference_target(w_table, d_table, d_meas, cut, fit_lo, fit_hi):
    """T = -R0 - 10 log10 hp, R0 = 10 log10(P_W / P_dip) - D_meas, P_dip = (4 P_D - P_W) / 3.

    The measured P_dip carries the dipole high-pass: the target is W at the
    level of the dipoles before it (2026-11-30). Both tables must have been
    measured under the same chain outside the test selector, which the
    decoder checks (seam_decoder_exchange.h, checkDifference).
    """
    fs = w_table["fs"]
    target, weight = [], []
    for i, f in enumerate(w_table["hz"]):
        pw = 10.0 ** (w_table["level_db"][i] / 10.0)
        pd = 10.0 ** (d_table["level_db"][i] / 10.0)
        pdip = (4.0 * pd - pw) / 3.0
        hp = hp_power(f, cut)
        ok = (w_table["settled"][i] >= 1.0 and d_table["settled"][i] >= 1.0
              and pdip > 0.01 * pd and hp >= HP_FLOOR and fit_lo <= f <= fit_hi)
        r0 = 10.0 * math.log10(pw / pdip) - block_db(d_meas, f, fs) if pdip > 0.0 else 0.0
        target.append(-r0 - 10.0 * math.log10(hp) if hp >= HP_FLOOR else 0.0)
        weight.append(hp if ok else 0.0)
    return target, weight


# ── the reference cases for the C++ (tests/ref/seam_fit_ref.h) ──────────────
def _ref_cases():
    here = os.path.dirname(os.path.abspath(__file__))
    data = os.path.join(here, "..", "tests", "data", "fit")
    hz = [1000.0 * 10.0 ** ((i - 17) / 10.0) for i in range(31)]
    synth = lambda secs, fs=48000.0: [block_db(secs, f, fs) for f in hz]   # noqa: E731
    ones = [1.0] * 31
    cases = [
        ("one_peak", hz, synth([(1, 400.0, 2.0, -6.0)]), ones, 48000.0, 8, 63.0, 16000.0, 200.0, 1.0),
        ("three_sections", hz, synth([(2, 120.0, 0.7, -8.0), (1, 1500.0, 2.0, -4.0), (3, 9000.0, 0.7, 5.0)]),
         ones, 48000.0, 8, 63.0, 16000.0, 200.0, 0.1),
        ("flat", hz, [0.3] * 31, ones, 48000.0, 8, 63.0, 16000.0, 200.0, 1.0),
        ("room_200", hz, synth([(1, 100.0, 8.65, -10.0)]), ones, 48000.0, 8, 63.0, 16000.0, 200.0, 0.05),
        ("room_0", hz, synth([(1, 100.0, 8.65, -10.0)]), ones, 48000.0, 8, 63.0, 16000.0, 0.0, 0.05),
    ]
    spike = [0.0] * 31
    spike[17] = 30.0
    cases.append(("bounds", hz, spike, ones, 48000.0, 8, 63.0, 16000.0, 200.0, 0.05))
    few = [0.0] * 31
    few[10] = few[11] = few[12] = 1.0
    cases.append(("too_few", hz, [-5.0] * 31, few, 48000.0, 8, 63.0, 16000.0, 200.0, 1.0))
    for tag, name in (("common_mk2g", "2026-11-18-183259-mk2g-D.txt"), ("common_stone", "2026-11-19-114458-stone-D.txt")):
        t = read_strx_table(os.path.join(data, name))
        tg, wt = common_target(t, [], 63.0, 16000.0)
        cases.append((tag, t["hz"], tg, wt, t["fs"], 8, 63.0, 16000.0, 200.0, 1.0))
    # 2026-12-04: refine, grow, prune. The two blocks that took turns on
    # S.T.ONE, each from itself moved off; the peak that a second one stacked
    # on below the room limit; a section in force worth nothing.
    hz96 = hz
    w110 = [1.0 if 110.0 <= f <= 16000.0 else 0.0 for f in hz96]
    fam_a = [(3, 11000.0, 2.0, 5.0), (1, 700.0, 0.3, -6.9), (3, 112.0, 2.8, 3.0)]
    fam_b = [(1, 14500.0, 1.95, 11.0), (1, 680.0, 0.37, -3.6), (1, 144.0, 2.1, 4.6)]
    off = lambda secs: [(t, f * 1.15, q * 0.8, g * 0.8) for t, f, q, g in secs]   # noqa: E731
    for tag, fam in (("warm_family_a", fam_a), ("warm_family_b", fam_b)):
        cases.append((tag, hz96, synth(fam, 96000.0), w110, 96000.0, 8, 110.0, 16000.0, 200.0, 0.5, off(fam)))
        cases.append(("cold_" + tag[5:], hz96, synth(fam, 96000.0), w110, 96000.0, 8, 110.0, 16000.0, 200.0, 0.5))
    cases.append(("stack_room_0", hz, synth([(1, 100.0, 8.65, -10.0)]), ones, 48000.0, 8, 63.0, 16000.0, 0.0, 0.05))
    cases.append(("prune_useless", hz, synth([(1, 400.0, 2.0, -6.0)]), ones, 48000.0, 8, 63.0, 16000.0, 200.0, 0.5,
                  [(1, 400.0, 2.0, -6.0), (1, 5000.0, 2.0, 0.01)]))
    for tag, wn, dn in (("difference_mk2g", "2026-11-18-184027-mk2g-W.txt", "2026-11-18-183259-mk2g-D.txt"),
                        ("difference_stone", "2026-11-19-114910-stone-W.txt", "2026-11-19-114458-stone-D.txt")):
        w = read_strx_table(os.path.join(data, wn))
        d = read_strx_table(os.path.join(data, dn))
        tg, wt = difference_target(w, d, [], 160.0, 63.0, 16000.0)
        cases.append((tag, w["hz"], tg, wt, w["fs"], 4, 63.0, 16000.0, 200.0, 1.0))
    return cases


def emit_ref(path):
    def arr(v):
        return "{" + ", ".join(repr(float(x)) for x in v) + "}"
    out = ["// Generated by tools/seam_fit.py --emit-ref: do not edit by hand.",
           "// The fit's Python reference on its own test cases (plan 4 of the hub);",
           "// tests/seam_fit_test.cpp holds the C++ to it.",
           "#pragma once", "", "namespace seam_fit_ref {", "",
           "struct Case {", "    const char* name;", "    double fs; int maxCount; double lo, hi, room, threshold;",
           "    int initCount; int initType[16]; double initHz[16], initQ[16], initG[16];   // the block in force",
           "    double hz[31], target[31], weight[31];",
           "    const char* error;   // nullptr, or the reference's message",
           "    int count; int type[16]; double secHz[16], secQ[16], secG[16];",
           "    double response[31]; double rms, max, headroom;", "};", "",
           "static const Case kCases[] = {"]
    for case in _ref_cases():
        name, hz, tg, wt, fs, mc, lo, hi, room, thr = case[:10]
        init = case[10] if len(case) > 10 else []
        r = fit(hz, tg, wt, fs, mc, lo, hi, room, threshold_db=thr, init=init)
        secs = r.sections + [(0, 0.0, 0.0, 0.0)] * (16 - len(r.sections))
        ini = list(init) + [(0, 0.0, 0.0, 0.0)] * (16 - len(init))
        out.append("    {%s, %r, %d, %r, %r, %r, %r," % ('"' + name + '"', fs, mc, lo, hi, room, thr))
        out.append("     %d, {%s}, %s, %s, %s," % (len(init), ", ".join(str(s[0]) for s in ini),
                                                arr(s[1] for s in ini), arr(s[2] for s in ini), arr(s[3] for s in ini)))
        out.append("     %s,\n     %s,\n     %s," % (arr(hz), arr(tg), arr(wt)))
        out.append("     %s, %d, {%s}," % ('"' + r.error + '"' if r.error else "nullptr", len(r.sections),
                                          ", ".join(str(s[0]) for s in secs)))
        out.append("     %s, %s, %s," % (arr(s[1] for s in secs), arr(s[2] for s in secs), arr(s[3] for s in secs)))
        out.append("     %s, %r, %r, %r}," % (arr(block_db(r.sections, f, fs) for f in hz), r.rms_db, r.max_db,
                                               headroom_db(r.sections, fs)))
    out += ["};", "", "} // namespace seam_fit_ref", ""]
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))


if __name__ == "__main__":
    import sys
    if len(sys.argv) == 3 and sys.argv[1] == "--emit-ref":
        emit_ref(sys.argv[2])
    else:
        print("usage: seam_fit.py --emit-ref tests/ref/seam_fit_ref.h")
        sys.exit(2)
