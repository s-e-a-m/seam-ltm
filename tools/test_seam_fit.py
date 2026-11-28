#!/usr/bin/env python3
"""Tests of the fit's Python reference (tools/seam_fit.py), plan 4 of the hub.

Standard library only, as the reference itself: `python3 tools/test_seam_fit.py`.
The C++ (plugins/_common/seam_fit.h) is held to this reference by
tests/seam_fit_test.cpp, on the cases `seam_fit.py --emit-ref` writes.
"""
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import seam_fit  # noqa: E402


class TestSectionResponse(unittest.TestCase):
    # Printed by tests/seam_fit_test.cpp ("pinned points for the Python
    # reference"), whose closed form agrees with the Svf within 3e-9 dB.
    PINNED = [
        ((1, 400.0, 2.0, -6.0), 300.0, 48000.0, -2.557201348958),
        ((2, 120.0, 0.7, -8.0), 60.0, 48000.0, -7.440372937236),
        ((3, 9000.0, 0.7, 5.0), 12000.0, 48000.0, 4.119546437497),
        ((1, 16000.0, 4.0, 3.0), 15000.0, 44100.0, 0.991111684273),
        ((2, 65.5, 0.7, -15.0), 100.0, 96000.0, -3.002662891736),
    ]

    def test_section_db_values(self):
        for sec, f, fs, want in self.PINNED:
            self.assertAlmostEqual(seam_fit.section_db(*sec, f, fs), want, delta=1e-9)

    def test_block_is_the_sum(self):
        secs = [(1, 400.0, 2.0, -6.0), (3, 8000.0, 0.7, 4.0)]
        for f in (50.0, 400.0, 3000.0, 15000.0):
            self.assertAlmostEqual(seam_fit.block_db(secs, f, 48000.0),
                                   sum(seam_fit.section_db(*s, f, 48000.0) for s in secs), delta=1e-12)
        self.assertEqual(seam_fit.block_db([], 1000.0, 48000.0), 0.0)


if __name__ == "__main__":
    unittest.main()
