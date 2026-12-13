#!/usr/bin/env python3
"""Tests for tools/seam-check-report.py, on a synthetic check directory.

Needs numpy and matplotlib (the project's .venv, requirements.txt):

    .venv/bin/python tools/test_seam_check_report.py
"""

import importlib.util
import json
import math
import struct
import tempfile
import unittest
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("report", HERE / "seam-check-report.py")
report = importlib.util.module_from_spec(spec)
spec.loader.exec_module(report)

RATE = 48000


def write_wav(path, channels):
    """32-bit float WAV, interleaved, as seam-host writes it."""
    data = np.stack([np.asarray(c, dtype="<f4") for c in channels], axis=1).tobytes()
    nch = len(channels)
    head = b"RIFF" + struct.pack("<I", 36 + len(data)) + b"WAVE"
    head += b"fmt " + struct.pack("<IHHIIHH", 16, 3, nch, RATE, RATE * nch * 4, nch * 4, 32)
    head += b"data" + struct.pack("<I", len(data))
    Path(path).write_bytes(head + data)


class MeasureTest(unittest.TestCase):
    def test_click_identical_is_minus_inf(self):
        ref = np.full(4800, 0.5)
        self.assertEqual(report.click_db(ref.copy(), ref, 2400, RATE), -math.inf)

    def test_click_step_is_measured(self):
        # A 0.25 step on a 0.5-RMS reference: -6.02 dB.
        ref = np.full(9600, 0.5)
        run = ref.copy()
        run[4800:] += 0.25
        self.assertAlmostEqual(report.click_db(run, ref, 4800, RATE), -6.02, delta=0.5)

    def test_convergence_never(self):
        diff = np.zeros(9600)
        diff[4800:] = 1e-3
        self.assertIsNone(report.convergence_s(diff, 4800, RATE))

    def test_convergence_measured(self):
        diff = np.zeros(9600)
        diff[4800:4800 + 480] = 1e-3
        self.assertAlmostEqual(report.convergence_s(diff, 4800, RATE), 0.01, delta=1 / RATE)

    def test_residue_against_declared_tail(self):
        run = np.zeros(48000)
        run[:4800 + 2400] = 0.1   # sounds until 50 ms after the stop at 4800
        self.assertAlmostEqual(report.residue_s(run, 4800, RATE), 0.05, delta=1 / RATE)
        self.assertEqual(report.residue_s(np.full(9600, 0.1), 4800, RATE), None)


class ReportTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def make(self, silent):
        level = 0.0 if silent else 0.2
        n = 48000
        run = np.full(n, level)
        ref = np.full(n, level)
        if not silent:
            run[4800:] += 0.3   # a click that never goes away
        write_wav(self.dir / "r001-g0-run.wav", [run, run])
        write_wav(self.dir / "r001-g0-ref.wav", [ref, ref])
        rec = {
            "plugin": {"name": "TEST", "bundle": "/x/test.vst3", "vendor": "SEAM",
                       "subcategories": "Fx", "seam": True, "generator": False,
                       "deterministic": True, "latency": 0, "tail": 0,
                       "inputs": [{"name": "In", "channels": 2, "arrangement": 3}],
                       "outputs": [{"name": "Out", "channels": 2, "arrangement": 3}],
                       "params": [{"id": 1, "title": "Gain", "units": "dB", "stepCount": 0,
                                   "default": 0.5, "flags": 1,
                                   "shown": [{"norm": 0.0, "text": "-12", "roundtrip": 0.0}]}]},
            "runs": [{"scenario": "param-step", "expansion": "param=1", "rate": 48000, "block": 512,
                      "error": "", "signal_off": None,
                      "gestures": [{"t": 1.0, "sample": 48000, "from": 43200, "what": "param 1 1.0",
                                    "kind": "preserving", "run": "r001-g0-run.wav",
                                    "reference": "r001-g0-ref.wav"}]}],
            "gate": [{"check": "finite", "scenario": "signal", "expansion": "", "rate": 48000,
                      "block": 512, "pass": True, "detail": ""},
                     {"check": "fresh-return", "scenario": "active", "expansion": "", "rate": 48000,
                      "block": 512, "pass": False, "detail": "differs at sample 0"}],
            "probes": {"deterministic": True, "side_by_side_differs": False},
            "notes": ["power.scn: report-only, not run with --gate"],
        }
        (self.dir / "check.json").write_text(json.dumps(rec))

    def test_report_has_gate_table_and_figure(self):
        self.make(silent=False)
        report.main([str(self.dir)])
        md = (self.dir / "report.md").read_text()
        self.assertIn("# TEST", md)
        self.assertIn("| fresh-return | active", md)
        self.assertIn("**FAIL**", md)
        self.assertIn("differs at sample 0", md)
        self.assertIn("| Gain |", md)
        self.assertIn("never", md)
        self.assertNotIn("Silent at the operating point", md)
        figs = list((self.dir / "fig").glob("*.png"))
        self.assertEqual(len(figs), 1, figs)
        self.assertIn("fig/" + figs[0].name, md)

    def test_nondeterministic_has_no_click_or_figure(self):
        # Two fresh instances differ (seeded noise): run and reference are
        # different noise, and their difference says nothing about a gesture.
        self.make(silent=False)
        rec = json.loads((self.dir / "check.json").read_text())
        rec["plugin"]["deterministic"] = False
        rec["probes"]["deterministic"] = False
        (self.dir / "check.json").write_text(json.dumps(rec))
        report.main([str(self.dir)])
        md = (self.dir / "report.md").read_text()
        self.assertEqual(list((self.dir / "fig").glob("*.png")), [])
        self.assertIn("Not deterministic", md)
        self.assertNotIn("never", md)

    def test_report_shows_run_errors(self):
        # Final review I5: a run that failed (a refused rate) is visible.
        self.make(silent=False)
        rec = json.loads((self.dir / "check.json").read_text())
        rec["runs"].append({"scenario": "rate", "expansion": "", "rate": 96000, "block": 512,
                            "error": "cannot activate TEST at 96000 Hz", "signal_off": None,
                            "gestures": []})
        (self.dir / "check.json").write_text(json.dumps(rec))
        report.main([str(self.dir)])
        md = (self.dir / "report.md").read_text()
        self.assertIn("cannot activate TEST at 96000 Hz", md)

    def test_report_warns_when_silent(self):
        self.make(silent=True)
        report.main([str(self.dir)])
        md = (self.dir / "report.md").read_text()
        self.assertIn("Silent at the operating point", md)


if __name__ == "__main__":
    unittest.main(verbosity=2)
