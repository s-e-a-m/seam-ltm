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
