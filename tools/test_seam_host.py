#!/usr/bin/env python3
"""Tests for tools/seam-host, the suite's command-line host.

Run by ctest as seam_host_test (tests/CMakeLists.txt), which passes the
seam-host executable and the bundles of a few plugins built in the same tree:

    test_seam_host.py SEAM_HOST [--sdmx B] [--hilbert B] [--hilbert-uidesc U]
                      [--hub-member B] [--doc-dir D] [--hub-dylib L]

`--hub-member` is ltglide: a hub member and a generator, so the check tests
use it for both.

Standard library only.
"""

import argparse
import json
import os
import struct
import subprocess
import sys
import tempfile
import unittest
import xml.etree.ElementTree as ET
import zlib
from pathlib import Path

ARGS = None


def run(cmd, env=None):
    return subprocess.run(cmd, capture_output=True, text=True, env=env, timeout=60)


def read_png(path):
    """(width, height, rows): rows of pixel tuples, 8-bit RGB or RGBA only."""
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", "not a PNG"
    pos, idat = 8, b""
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            w, h, depth, ctype, _, _, interlace = struct.unpack(">IIBBBBB", body)
            assert depth == 8 and ctype in (2, 6) and interlace == 0, (depth, ctype, interlace)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    bpp = 3 if ctype == 2 else 4
    raw = zlib.decompress(idat)
    stride = w * bpp
    rows, prev, i = [], bytearray(stride), 0
    for _ in range(h):
        f, line = raw[i], bytearray(raw[i + 1:i + 1 + stride])
        i += 1 + stride
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0
            b = prev[x]
            c = prev[x - bpp] if x >= bpp else 0
            if f == 1:
                line[x] = (line[x] + a) & 255
            elif f == 2:
                line[x] = (line[x] + b) & 255
            elif f == 3:
                line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
                pr = a if pa <= pb and pa <= pc else (b if pb <= pc else c)
                line[x] = (line[x] + pr) & 255
        rows.append([tuple(line[x:x + bpp]) for x in range(0, stride, bpp)])
        prev = line
    return w, h, rows


def absolute_rect(uidesc, custom_view_name=None, view_class=None):
    """(x, y, w, h) in points of the first view in the editor template with
    that custom-view-name (or that class), its origin summed over its
    ancestors' origins."""
    def matches(node):
        if custom_view_name is not None:
            return node.get("custom-view-name") == custom_view_name
        return node.get("class") == view_class

    def xy(attr):
        a, b = (int(float(v)) for v in attr.split(","))
        return a, b

    def walk(node, ox, oy):
        for child in node.findall("view"):
            cx, cy = xy(child.get("origin", "0, 0"))
            if matches(child):
                w, h = xy(child.get("size"))
                return ox + cx, oy + cy, w, h
            found = walk(child, ox + cx, oy + cy)
            if found:
                return found
        return None

    root = ET.parse(uidesc).getroot()
    for template in root.findall("template"):
        found = walk(template, 0, 0)
        if found:
            return found
    raise LookupError(custom_view_name or view_class)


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

    def _hub_run(self):
        # HOME points into the scratch folder too: if the isolation ever
        # breaks, the stray sheet lands there, never among the operator's.
        env = {k: v for k, v in os.environ.items() if k != "SEAM_HUB_CONF"}
        env["TMPDIR"] = str(self.tmp)
        env["HOME"] = str(self.tmp / "home")
        # With HOME moved the installed dylib is out of reach, so the plugin
        # is pointed at the one this tree built, as the validator is.
        env["SEAM_HUB_PATH"] = ARGS.hub_dylib
        r = run([ARGS.seam_host, "shot", ARGS.hub_member, "-o", str(self.tmp / "m.png")], env=env)
        self.assertEqual(r.returncode, 0, r.stderr)

    def test_hub_sheet_goes_to_tmpdir_not_operator(self):
        # A hub member (ltglide) registers when activated and the hub starts
        # a sheet; seam-host must send it to $TMPDIR, never to the operator's
        # sheets, unless SEAM_HUB_CONF says otherwise.
        self._hub_run()
        dirs = list(self.tmp.glob("seam-host.*"))
        self.assertEqual(len(dirs), 1)
        self.assertTrue((dirs[0] / "hub.conf").exists())
        self.assertEqual(len(list((dirs[0] / "sheets").glob("*-seam-sheet.txt"))), 1)
        self.assertFalse((self.tmp / "home" / "Documents" / "SEAM").exists())

    def test_each_run_has_its_own_hub_conf(self):
        # The hub re-reads its conf at every sheet start and falls back to the
        # operator's folder when it reads an empty one; under make -j a conf
        # shared by concurrent runs could be read mid-rewrite.
        self._hub_run()
        self._hub_run()
        self.assertEqual(len(list(self.tmp.glob("seam-host.*"))), 2)

    def test_make_shots_skips_bundle_without_uidesc(self):
        # A bundle left in the build folder by a renamed plugin (inphirev ->
        # alogos) has no plugins/<name>/resource/<name>.uidesc: make shots
        # must warn and go on, not stop with "No rule to make target".
        bundles = self.tmp / "bundles"
        (bundles / "inphirev.vst3" / "Contents" / "MacOS").mkdir(parents=True)
        (bundles / "inphirev.vst3" / "Contents" / "MacOS" / "inphirev").touch()
        (bundles / "sdmx.vst3").symlink_to(ARGS.sdmx)
        r = run(["make", "-n", "-C", ARGS.doc_dir, "shots",
                 f"BUNDLES={bundles}", f"AUTO={self.tmp / 'auto'}"])
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("sdmx.vst3", r.stdout)
        self.assertNotIn("inphirev.vst3 -o", r.stdout)
        self.assertIn("inphirev", r.stderr)

    def test_sdmx_size_is_twice_the_view(self):
        out = self.tmp / "sdmx.png"
        r = run([ARGS.seam_host, "shot", ARGS.sdmx, "-o", str(out)])
        self.assertEqual(r.returncode, 0, r.stderr)
        w, h, _ = read_png(out)
        self.assertEqual((w, h), (600, 400))  # sdmx.uidesc template size="300, 200"

    def test_hilbert_readout_custom_view_is_drawn(self):
        # HilbertReadout is drawn in C++ (createCustomView), not by the
        # .uidesc: a capture that misses custom views leaves it background.
        out = self.tmp / "hilbert.png"
        r = run([ARGS.seam_host, "shot", ARGS.hilbert, "-o", str(out)])
        self.assertEqual(r.returncode, 0, r.stderr)
        x, y, cw, ch = absolute_rect(ARGS.hilbert_uidesc, "HilbertReadout")
        _, _, rows = read_png(out)
        crop = {px for row in rows[2 * y:2 * (y + ch)] for px in row[2 * x:2 * (x + cw)]}
        self.assertGreater(len(crop), 1)

    def test_hilbert_is_upright(self):
        # Between the topology menu and the readout the window is empty
        # background. Upside down, that strip falls inside the readout's text.
        out = self.tmp / "hilbert.png"
        r = run([ARGS.seam_host, "shot", ARGS.hilbert, "-o", str(out)])
        self.assertEqual(r.returncode, 0, r.stderr)
        _, my, _, mh = absolute_rect(ARGS.hilbert_uidesc, view_class="COptionMenu")
        _, ry, _, _ = absolute_rect(ARGS.hilbert_uidesc, "HilbertReadout")
        top, bottom = my + mh + 2, ry - 2
        self.assertGreater(bottom, top)
        _, _, rows = read_png(out)
        strip = {px for row in rows[2 * top:2 * bottom] for px in row}
        self.assertEqual(len(strip), 1, f"{len(strip)} colours in the empty strip")

    def test_no_file_left_on_failure(self):
        out = self.tmp / "none.png"
        r = run([ARGS.seam_host, "shot", "/nonexistent.vst3", "-o", str(out)])
        self.assertNotEqual(r.returncode, 0)
        self.assertFalse(out.exists())
        self.assertFalse(Path(str(out) + ".tmp").exists())


def read_wav(path):
    """(rate, channels): a 32-bit float WAV as lists of floats per channel."""
    data = Path(path).read_bytes()
    assert data[:4] == b"RIFF" and data[8:12] == b"WAVE"
    pos, fmt, frames = 12, None, None
    while pos + 8 <= len(data):
        kind, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        body = data[pos + 8:pos + 8 + size]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", body[:16])
        elif kind == b"data":
            frames = body
        pos += 8 + size
    tag, nch, rate, _, _, bits = fmt
    assert tag == 3 and bits == 32
    n = len(frames) // (4 * nch)
    flat = struct.unpack("<%df" % (n * nch), frames[:n * nch * 4])
    return rate, [list(flat[c::nch]) for c in range(nch)]


class CheckTest(unittest.TestCase):
    """seam-host check: scenarios, reference runs, the gate."""

    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.tmp = Path(self._tmp.name)
        self.scn = self.tmp / "scenarios"
        self.scn.mkdir()
        self.out = self.tmp / "out"

    def tearDown(self):
        self._tmp.cleanup()

    def scenario(self, name, text):
        (self.scn / (name + ".scn")).write_text("scenario %s\n%s" % (name, text))

    def check(self, bundle, *extra, fault=None, env=None):
        e = dict(env or os.environ)
        e["TMPDIR"] = str(self.tmp)
        # Every check run keeps HOME in the scratch folder and uses this
        # tree's hub: should the hub isolation break, a stray sheet lands
        # there (and the hub test goes red), never among the operator's.
        e.setdefault("SEAM_HUB_PATH", ARGS.hub_dylib)
        if env is None:
            e["HOME"] = str(self.tmp / "home")
        e.pop("SEAM_HOST_FAULT", None)
        if fault:
            e["SEAM_HOST_FAULT"] = fault
        r = run([ARGS.seam_host, "check", bundle, "-o", str(self.out),
                 "--scenarios", str(self.scn), *extra], env=e)
        report = None
        if (self.out / "check.json").exists():
            report = json.loads((self.out / "check.json").read_text())
        return r, report

    def gate(self, report, check):
        return [g for g in report["gate"] if g["check"] == check]

    def test_check_sdmx_gate_holds(self):
        self.scenario("finite", "signal pink -18\nlength 1\nexpect finite\n")
        self.scenario("active", "signal pink -18\nat 1.0 active off\nat 1.2 active on\nexpect fresh-return\n")
        self.scenario("blocks", "signal pink -18\nlength 1\nblocks 512 64 1 37\nexpect block-invariant\n")
        r, rep = self.check(ARGS.sdmx)
        self.assertEqual(r.returncode, 0, r.stderr)
        for c in ("finite", "fresh-return", "block-invariant"):
            self.assertTrue(self.gate(rep, c), c)
        self.assertTrue(all(g["pass"] for g in rep["gate"]), rep["gate"])
        self.assertEqual(rep["plugin"]["vendor"], "SEAM")
        self.assertTrue(rep["plugin"]["seam"])
        self.assertTrue(rep["probes"]["deterministic"])

    def test_check_splits_blocks_at_gesture(self):
        # 48000 is not a multiple of 512: a gesture at 1.0 s falls inside a
        # block, and the engine must split it there. Positions are absolute
        # (an excerpt's own start would move with a misplaced gesture): the
        # gesture is at sample 48000, and the run leaves the reference there.
        self.scenario("step", "signal sine 1000 -12\nat 1.0 param * 1.0\n")
        r, rep = self.check(ARGS.hilbert)
        self.assertEqual(r.returncode, 0, r.stderr)
        firsts = []
        for run_ in rep["runs"]:
            g = run_["gestures"][0]
            self.assertEqual(g["sample"], 48000, g)
            _, a = read_wav(self.out / g["run"])
            _, b = read_wav(self.out / g["reference"])
            diff = [k for k in range(len(a[0])) if any(a[c][k] != b[c][k] for c in range(len(a)))]
            if diff:
                firsts.append(g["from"] + diff[0])
        self.assertTrue(firsts, "no parameter changed the output")
        self.assertEqual(min(firsts), 48000, firsts)
        self.assertTrue(all(f >= 48000 for f in firsts), firsts)

    def test_check_generator_input_unread(self):
        self.scenario("gen", "when generator\nsignal silence\nlength 2\nexpect input-unread\n")
        r, rep = self.check(ARGS.hub_member)
        self.assertEqual(r.returncode, 0, r.stderr)
        g = self.gate(rep, "input-unread")
        self.assertTrue(g and all(x["pass"] for x in g), rep["gate"])
        self.assertTrue(rep["plugin"]["generator"])
        r, rep = self.check(ARGS.sdmx)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse(self.gate(rep, "input-unread"))
        self.assertTrue(any("gen" in n for n in rep["notes"]), rep["notes"])

    def test_check_bus_out_off_survives(self):
        self.scenario("bus", "signal pink -18\nat 1.0 bus out 0 off\nat 1.5 bus out 0 on\nexpect finite\n")
        r, rep = self.check(ARGS.sdmx)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertTrue(all(g["pass"] for g in rep["gate"]), rep["gate"])

    def test_check_zero_params_is_a_note(self):
        self.scenario("step", "signal pink -18\nat 1.0 param * 1.0\n")
        r, rep = self.check(ARGS.sdmx)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertEqual([x for x in rep["runs"] if x["scenario"] == "step"], [])
        self.assertTrue(any("step" in n for n in rep["notes"]), rep["notes"])

    def test_check_hub_sheets_stay_in_tmpdir(self):
        self.scenario("finite", "signal silence\nlength 1\nexpect finite\n")
        env = {k: v for k, v in os.environ.items() if k != "SEAM_HUB_CONF"}
        env["HOME"] = str(self.tmp / "home")
        env["SEAM_HUB_PATH"] = ARGS.hub_dylib
        r, rep = self.check(ARGS.hub_member, env=env)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertFalse((self.tmp / "home" / "Documents" / "SEAM").exists())
        self.assertTrue(list(self.tmp.glob("seam-host.*")))
        self.assertTrue(list((self.out / "hub").glob("*")), "hub sheets not collected")

    def _fault(self, fault, check, bundle, text):
        self.scenario("f", text)
        r, rep = self.check(bundle, fault=fault)
        self.assertEqual(r.returncode, 4, r.stderr)
        g = self.gate(rep, check)
        self.assertTrue(g and not all(x["pass"] for x in g), rep["gate"])

    def test_check_fault_nan_breaks_the_gate(self):
        self._fault("nan", "finite", ARGS.sdmx, "signal pink -18\nlength 1\nexpect finite\n")

    def test_check_fault_return_breaks_the_gate(self):
        self._fault("return", "fresh-return", ARGS.sdmx,
                    "signal pink -18\nat 1.0 active off\nat 1.2 active on\nexpect fresh-return\n")

    def test_check_fault_input_breaks_the_gate(self):
        self._fault("input", "input-unread", ARGS.hub_member,
                    "when generator\nsignal silence\nlength 2\nexpect input-unread\n")

    def test_check_fault_state_breaks_the_gate(self):
        self._fault("state", "state-roundtrip", ARGS.hilbert,
                    "signal pink -18\nlength 1\nexpect state-roundtrip\n")

    def test_check_fault_block_breaks_the_gate(self):
        self._fault("block", "block-invariant", ARGS.sdmx,
                    "signal pink -18\nlength 1\nblocks 512 64\nexpect block-invariant\n")

    def test_check_failed_gesture_is_reported_not_a_crash(self):
        # Final review C1: a gesture failing after the first one (a plugin
        # refusing a rate, say) aborted the host. It must be recorded.
        self.scenario("g", "signal pink -18\nat 1.0 active off\nat 1.2 active on\n"
                           "at 2.0 rate 96000\nexpect fresh-return\n")
        r, rep = self.check(ARGS.sdmx, fault="gesture")
        self.assertIn(r.returncode, (0, 4), r.stderr)
        self.assertTrue(any(x["error"] for x in rep["runs"]), rep["runs"])

    def test_check_finite_covers_every_output(self):
        # Final review I1: NaN anywhere is red, not only in scenarios that
        # say `expect finite`.
        self.scenario("quiet", "signal pink -18\nlength 1\n")
        r, rep = self.check(ARGS.sdmx, fault="nan")
        self.assertEqual(r.returncode, 4, r.stderr)
        g = self.gate(rep, "finite")
        self.assertTrue(g and not all(x["pass"] for x in g), rep["gate"])

    def test_check_nan_is_not_nondeterminism(self):
        # Final review I2: identical NaN in two fresh instances is not two
        # instances that differ.
        self.scenario("quiet", "signal pink -18\nlength 1\n")
        r, rep = self.check(ARGS.sdmx, fault="nan")
        self.assertTrue(rep["probes"]["deterministic"], rep["notes"])

    def test_check_block_invariant_fails_on_errored_run(self):
        # Final review I3: a block size whose run fails part-way must not
        # pass on the common prefix.
        self.scenario("b", "signal pink -18\nlength 1\nblocks 512 64\nexpect block-invariant\n")
        r, rep = self.check(ARGS.sdmx, fault="blockfail")
        self.assertEqual(r.returncode, 4, r.stderr)
        g = self.gate(rep, "block-invariant")
        self.assertTrue(g and not all(x["pass"] for x in g), rep["gate"])

    def test_check_silent_operating_point_is_the_first_note(self):
        # Final review I5: silence at the operating point is said in
        # check.json, first, not only in the Python report.
        self.scenario("quiet", "signal pink -18\nlength 1\n")
        r, rep = self.check(ARGS.sdmx, fault="silent")
        self.assertIn(r.returncode, (0, 4), r.stderr)
        self.assertIn("silent at the operating point", rep["notes"][0])

    def test_make_check_reruns_when_the_host_changes(self):
        # Final review M6: a rebuilt seam-host makes the records stale.
        bundles = self.tmp / "bundles"
        bundles.mkdir()
        (bundles / "sdmx.vst3").symlink_to(Path(ARGS.sdmx).resolve())
        checkdir = self.tmp / "check"
        (checkdir / "sdmx").mkdir(parents=True)
        for f in ("check.json", "report.md"):
            (checkdir / "sdmx" / f).write_text("{}")
        host = self.tmp / "seam-host"
        host.write_text("")
        later = (checkdir / "sdmx" / "report.md").stat().st_mtime + 10
        os.utime(host, (later, later))
        r = run(["make", "-n", "-C", ARGS.doc_dir, "check", "BUNDLES=%s" % bundles,
                 "CHECKDIR=%s" % checkdir, "SEAM_HOST=%s" % host])
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("%s check" % host, r.stdout)

    def test_standard_matrix_parses(self):
        # The committed matrix (tools/seam-host/scenarios) runs on a plugin
        # in gate mode: never a usage error, and every file is accounted for
        # either as runs or as a note (skipped, or report-only in gate mode).
        std = Path(__file__).resolve().parent / "seam-host" / "scenarios"
        files = sorted(p.stem for p in std.glob("*.scn"))
        self.assertGreaterEqual(len(files), 14, files)
        e = dict(os.environ, TMPDIR=str(self.tmp), HOME=str(self.tmp / "home"),
                 SEAM_HUB_PATH=ARGS.hub_dylib)
        r = run([ARGS.seam_host, "check", ARGS.sdmx, "-o", str(self.out),
                 "--scenarios", str(std), "--gate"], env=e)
        self.assertIn(r.returncode, (0, 4), r.stderr)
        rep = json.loads((self.out / "check.json").read_text())
        gated = {x["scenario"] for x in rep["runs"]} | {g["scenario"] for g in rep["gate"]}
        noted = " ".join(rep["notes"])
        for name in ("signal", "active", "rate", "state", "blocks"):
            self.assertIn(name, gated)
        for name in ("generator", "power"):
            self.assertIn(name + ".scn", noted)

    def test_check_unknown_statement_is_usage_error(self):
        self.scenario("bad", "frobnicate 3\n")
        r, _ = self.check(ARGS.sdmx)
        self.assertEqual(r.returncode, 1)
        self.assertIn("bad.scn:2:", r.stderr)


def main():
    global ARGS
    p = argparse.ArgumentParser()
    p.add_argument("seam_host")
    p.add_argument("--sdmx")
    p.add_argument("--hilbert")
    p.add_argument("--hilbert-uidesc")
    p.add_argument("--hub-member")
    p.add_argument("--doc-dir")
    p.add_argument("--hub-dylib")
    ARGS, rest = p.parse_known_args()
    unittest.main(argv=[sys.argv[0]] + rest, verbosity=2)


if __name__ == "__main__":
    main()
