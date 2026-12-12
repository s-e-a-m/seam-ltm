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
