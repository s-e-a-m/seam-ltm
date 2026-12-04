#!/usr/bin/env python3
"""Tests of the fit's Python reference (tools/seam_fit.py), plan 4 of the hub.

Standard library only, as the reference itself: `python3 tools/test_seam_fit.py`.
The C++ (plugins/_common/seam_fit.h) is held to this reference by
tests/seam_fit_test.cpp, on the cases `seam_fit.py --emit-ref` writes.
"""
import math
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


DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tests", "data", "fit")
HZ = [1000.0 * 10.0 ** ((i - 17) / 10.0) for i in range(31)]


def synth(sections, fs=48000.0):
    return [seam_fit.block_db(sections, f, fs) for f in HZ]


def run(target, weight=None, fs=48000.0, max_count=8, lo=63.0, hi=16000.0, room=200.0, thr=1.0, init=()):
    return seam_fit.fit(HZ, target, weight or [1.0] * 31, fs, max_count, lo, hi, room, threshold_db=thr,
                        init=init)


def same_type_too_close(sections):
    for a in range(len(sections)):
        for b in range(a + 1, len(sections)):
            if sections[a][0] == sections[b][0] and \
               abs(math.log2(sections[a][1] / sections[b][1])) < seam_fit.SEPARATION_OCT:
                return (sections[a], sections[b])
    return None


def real_common_targets():
    for name in ("2026-11-18-183259-mk2g-D.txt", "2026-11-19-114458-stone-D.txt"):
        t = seam_fit.read_strx_table(os.path.join(DATA, name))
        target, weight = seam_fit.common_target(t, [], 63.0, 16000.0)
        yield name, t, target, weight


class TestSolver(unittest.TestCase):
    def test_recovers_one_peak(self):
        # Recovered as the measurement sees it: one peak at its frequency, and
        # its response at the band centres. Q and gain move a little, since
        # between the centres the fit reads the target by linear interpolation
        # (seam_fit.dense_grid), which flattens a sharp shape.
        target = synth([(1, 400.0, 2.0, -6.0)])
        r = run(target)
        self.assertIsNone(r.error)
        self.assertEqual(len(r.sections), 1)
        t, hz, q, g = r.sections[0]
        self.assertEqual(t, 1)
        self.assertAlmostEqual(hz / 400.0, 1.0, delta=0.02)
        self.assertAlmostEqual(g, -6.0, delta=0.5)
        for i, f in enumerate(HZ):
            self.assertLess(abs(seam_fit.block_db(r.sections, f, 48000.0) - target[i]), 0.5, f)

    def test_recovers_three_sections(self):
        r = run(synth([(2, 120.0, 0.7, -8.0), (1, 1500.0, 2.0, -4.0), (3, 9000.0, 0.7, 5.0)]), thr=0.1)
        self.assertLessEqual(r.rms_db, 0.2)
        self.assertLessEqual(len(r.sections), 4)

    def test_flat_target_stays_empty(self):
        r = run([0.3] * 31)
        self.assertIsNone(r.error)
        self.assertEqual(r.sections, [])

    def test_room_limit_widens(self):
        target = synth([(1, 100.0, 8.65, -10.0)])
        narrow = seam_fit.Q_THIRD_OCTAVE
        r = run(target, room=200.0, thr=0.05)
        for t, hz, q, g in r.sections:
            if hz < 200.0:
                self.assertLessEqual(q, narrow + 1e-9)
        r0 = run(target, room=0.0, thr=0.05)
        self.assertTrue(any(hz < 200.0 and q > narrow for t, hz, q, g in r0.sections))

    def test_bounds_hold(self):
        target = [0.0] * 31
        target[17] = 30.0
        r = run(target, thr=0.05)
        for t, hz, q, g in r.sections:
            self.assertLessEqual(abs(g), 18.0)
            self.assertGreaterEqual(q, 0.3)
            self.assertLessEqual(q, 10.0)

    def test_fewer_than_four_weighted_bands(self):
        w = [0.0] * 31
        w[10] = w[11] = w[12] = 1.0
        r = run([-5.0] * 31, weight=w)
        self.assertIsNotNone(r.error)
        self.assertEqual(r.sections, [])

    # The two blocks that took turns at every COMMON on S.T.ONE (2026-12-04,
    # sheet 2026-12-04-105841: sections #11/#17 and #13/#15). From either
    # target a cold fit finds a third structure, with shelves.
    FAMILY_A = [(3, 11000.0, 2.0, 5.0), (1, 700.0, 0.3, -6.9), (3, 112.0, 2.8, 3.0)]
    FAMILY_B = [(1, 14500.0, 1.95, 11.0), (1, 680.0, 0.37, -3.6), (1, 144.0, 2.1, 4.6)]

    def test_refines_before_adding(self):
        # The block in force is the starting point: sections a little off are
        # moved back onto the target, none is added and the structure stays
        # (Giuseppe: modify a filter before adding one in its place).
        fs = 96000.0
        w = [1.0 if 110.0 <= f <= 16000.0 else 0.0 for f in HZ]
        for family in (self.FAMILY_A, self.FAMILY_B):
            target = synth(family, fs)
            off = [(t, hz * 1.15, q * 0.8, g * 0.8) for t, hz, q, g in family]
            r = run(target, weight=w, fs=fs, lo=110.0, thr=0.5, init=off)
            self.assertEqual([s[0] for s in r.sections], [s[0] for s in family], r.sections)
            for got, want in zip(r.sections, family):
                self.assertLess(abs(math.log2(got[1] / want[1])), 0.1, (got, want))
            self.assertLessEqual(r.rms_db, 0.5)

    def test_cold_fit_finds_another_structure(self):
        # Why the warm start matters: the cold fit of the same target does not
        # find the family, so without it each COMMON could change structure.
        fs = 96000.0
        w = [1.0 if 110.0 <= f <= 16000.0 else 0.0 for f in HZ]
        for family in (self.FAMILY_A, self.FAMILY_B):
            r = run(synth(family, fs), weight=w, fs=fs, lo=110.0, thr=0.5)
            self.assertNotEqual([s[0] for s in r.sections], [s[0] for s in family])

    def test_no_two_sections_of_one_type_within_a_band(self):
        # A peak narrower than the cap below the room limit tempts the fit to
        # stack a second peak on the first (two at 100 Hz, -13.6 and +3.4 dB,
        # before the rule); real tables, grown to the maximum, too.
        target = synth([(1, 100.0, 8.65, -10.0)])
        for room in (200.0, 0.0):
            r = run(target, room=room, thr=0.05)
            self.assertIsNone(same_type_too_close(r.sections), (room, r.sections))
        for name, t, target, weight in real_common_targets():
            r = seam_fit.fit(t["hz"], target, weight, t["fs"], 8, 63.0, 16000.0, 200.0, threshold_db=0.0)
            self.assertIsNone(same_type_too_close(r.sections), name)

    def test_a_useless_section_is_pruned(self):
        # A section in force that the target no longer wants goes, after its
        # neighbours are refitted without it.
        target = synth([(1, 400.0, 2.0, -6.0)])
        r = run(target, thr=0.5, init=[(1, 400.0, 2.0, -6.0), (1, 5000.0, 2.0, 0.01)])
        self.assertEqual(len(r.sections), 1, r.sections)

    def test_a_parameter_on_its_bound_does_not_stall_the_others(self):
        # A peak narrower than the cap below the room limit: Q rides 4.318,
        # and the gain must still reach its least-squares optimum for that Q.
        # Without the active set the clamp cut every step and the LM stopped
        # 0.3-0.8 dB short, where one ulp decided (C++ and Python parted).
        target = synth([(1, 100.0, 8.65, -10.0)])
        r = run(target, max_count=1, thr=0.05)
        t, hz, q, g = r.sections[0]
        self.assertAlmostEqual(q, seam_fit.Q_THIRD_OCTAVE, delta=1e-6)
        grid, tg, w = seam_fit.dense_grid(HZ, target, [1.0] * 31)
        def sse(gain):
            return sum(wi * (ti - seam_fit.section_db(1, hz, q, gain, f, 48000.0)) ** 2
                       for f, ti, wi in zip(grid, tg, w))
        best = min((sse(g + k * 0.001), g + k * 0.001) for k in range(-1000, 1001))[1]
        self.assertAlmostEqual(g, best, delta=0.01)

    def test_default_threshold(self):
        self.assertEqual(seam_fit.THRESHOLD_DB, 0.5)

    def test_headroom(self):
        self.assertAlmostEqual(seam_fit.headroom_db([(3, 2000.0, 0.7, 6.0)], 96000.0), -6.0, delta=0.05)
        self.assertEqual(seam_fit.headroom_db([(1, 400.0, 2.0, -6.0)], 96000.0), 0.0)

    def test_real_common(self):
        for name, t, target, weight in real_common_targets():
            r = seam_fit.fit(t["hz"], target, weight, t["fs"], 8, 63.0, 16000.0, 200.0)
            self.assertIsNone(r.error, name)
            self.assertLessEqual(len(r.sections), 8, name)
            self.assertLessEqual(r.rms_db, 1.5, name)

    def test_real_difference(self):
        for wn, dn in (("2026-11-18-184027-mk2g-W.txt", "2026-11-18-183259-mk2g-D.txt"),
                       ("2026-11-19-114910-stone-W.txt", "2026-11-19-114458-stone-D.txt")):
            w = seam_fit.read_strx_table(os.path.join(DATA, wn))
            d = seam_fit.read_strx_table(os.path.join(DATA, dn))
            target, weight = seam_fit.difference_target(w, d, [], 160.0, 63.0, 16000.0)
            r = seam_fit.fit(w["hz"], target, weight, w["fs"], 4, 63.0, 16000.0, 200.0)
            self.assertIsNone(r.error, wn)
            self.assertLessEqual(len(r.sections), 4, wn)
            self.assertTrue(math.isfinite(r.rms_db) and math.isfinite(r.max_db), wn)

    def test_common_target_carries_no_level(self):
        # Mirrors tests/seam_decoder_exchange_test.cpp: bands below Fit Low
        # that read +15 dB must not lower the fit's range (2026-11-30).
        hz = [1000.0 * 10.0 ** ((i - 17) / 10.0) for i in range(31)]
        t = {"hz": hz, "comp_db": [15.0 if f < 120.0 else -3.0 for f in hz],
             "settled": [1.0] * 31, "fs": 48000.0}
        target, weight = seam_fit.common_target(t, [], 120.0, 16000.0)
        for i in range(31):
            if weight[i] > 0.0:
                self.assertAlmostEqual(target[i], 0.0, delta=1e-9)

    def test_difference_target_referred_to_unfiltered_dipole(self):
        # W at the level of the dipoles before their high-pass: the measured
        # P_dip is hp * P_W, and the target leaves W alone, down into the
        # transition band (mirrors tests/seam_decoder_exchange_test.cpp).
        hz = [1000.0 * 10.0 ** ((i - 17) / 10.0) for i in range(31)]
        pw = [1.0] * 31
        pdip = [seam_fit.hp_power(f, 160.0) for f in hz]
        pd = [(a + 3.0 * b) / 4.0 for a, b in zip(pw, pdip)]
        mk = lambda p: {"hz": hz, "level_db": [10.0 * math.log10(x) for x in p],   # noqa: E731
                        "settled": [1.0] * 31, "fs": 48000.0}
        target, weight = seam_fit.difference_target(mk(pw), mk(pd), [], 160.0, 63.0, 16000.0)
        for i in range(31):
            if weight[i] > 0.0:
                self.assertAlmostEqual(target[i], 0.0, delta=1e-9, msg=hz[i])
        self.assertGreater(weight[8], 0.0)

    def test_no_peak_hides_between_bands(self):
        # A section narrower than the third-octave grid is invisible at the
        # band centres: the fit must see between them, where the target is
        # read by linear interpolation in log frequency.
        for wn, dn in (("2026-11-18-184027-mk2g-W.txt", "2026-11-18-183259-mk2g-D.txt"),
                       ("2026-11-19-114910-stone-W.txt", "2026-11-19-114458-stone-D.txt")):
            w = seam_fit.read_strx_table(os.path.join(DATA, wn))
            d = seam_fit.read_strx_table(os.path.join(DATA, dn))
            target, weight = seam_fit.difference_target(w, d, [], 160.0, 63.0, 16000.0)
            r = seam_fit.fit(w["hz"], target, weight, w["fs"], 4, 63.0, 16000.0, 200.0)
            hz = w["hz"]
            for i in range(len(hz) - 1):
                if weight[i] < 0.5 or weight[i + 1] < 0.5:
                    continue
                for k in range(1, 8):
                    f = hz[i] * (hz[i + 1] / hz[i]) ** (k / 8.0)
                    t = target[i] + (target[i + 1] - target[i]) * k / 8.0
                    self.assertLess(abs(seam_fit.block_db(r.sections, f, w["fs"]) - t), 6.0, (wn, f))


if __name__ == "__main__":
    unittest.main()
