#!/usr/bin/env python3
"""Tests for tools/seam-host, the suite's command-line host.

Run by ctest as seam_host_test (tests/CMakeLists.txt), which passes the
seam-host executable and the bundles of a few plugins built in the same tree:

    test_seam_host.py SEAM_HOST [--sdmx B] [--hilbert B] [--hilbert-uidesc U]
                      [--hub-member B]

Standard library only.
"""

import argparse
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ARGS = None


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=60)


class SeamHostTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)

    def tearDown(self):
        self._tmp.cleanup()

    def test_usage_without_arguments(self):
        r = run([ARGS.seam_host])
        self.assertEqual(r.returncode, 1)
        self.assertIn("usage: seam-host shot", r.stderr)

    def test_missing_bundle_is_a_load_error(self):
        out = self.tmp / "x.png"
        r = run([ARGS.seam_host, "shot", "/nonexistent.vst3", "-o", str(out)])
        self.assertEqual(r.returncode, 2, r.stderr)
        self.assertIn("/nonexistent.vst3", r.stderr)
        self.assertFalse(out.exists())

    def test_hub_sheet_goes_to_tmpdir_not_operator(self):
        # A hub member (ltglide) registers when activated and the hub starts
        # a sheet; seam-host must send it to $TMPDIR, never to the operator's
        # sheets, unless SEAM_HUB_CONF says otherwise.
        env = {k: v for k, v in os.environ.items() if k != "SEAM_HUB_CONF"}
        env["TMPDIR"] = str(self.tmp)
        run([ARGS.seam_host, "shot", ARGS.hub_member, "-o", str(self.tmp / "m.png")], env=env)
        self.assertTrue((self.tmp / "seam-host" / "hub.conf").exists())
        sheets = list((self.tmp / "seam-host" / "sheets").glob("*-seam-sheet.txt"))
        self.assertEqual(len(sheets), 1)


def main():
    global ARGS
    p = argparse.ArgumentParser()
    p.add_argument("seam_host")
    p.add_argument("--sdmx")
    p.add_argument("--hilbert")
    p.add_argument("--hilbert-uidesc")
    p.add_argument("--hub-member")
    ARGS, rest = p.parse_known_args()
    unittest.main(argv=[sys.argv[0]] + rest, verbosity=2)


if __name__ == "__main__":
    main()
