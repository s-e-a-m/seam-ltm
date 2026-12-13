#!/usr/bin/env python3
"""Read a `seam-host check` directory and write its report.

    .venv/bin/python tools/seam-check-report.py <dir>

Reads <dir>/check.json and the WAV excerpts beside it; writes
<dir>/report.md and the figures in <dir>/fig/. The host judges the gate;
this script measures what the gate leaves to the eye (architecture C, see
docs/superpowers/specs/2026-12-13-seam-host-check-design.md):

- click: the peak of |run - reference| in the 5 ms after a gesture, in dB
  relative to the reference's RMS over the excerpt (-inf when identical);
- convergence: how long after a gesture |run - reference| stays above
  -120 dBFS, or "never" within the excerpt;
- residue: after `signal off`, how long the output stays above -120 dBFS,
  beside the tail the plugin declares.

A figure (run, reference, difference) is drawn for every gesture whose
click exceeds -60 dB or whose difference never converges.

Needs numpy and matplotlib (requirements.txt, the project's .venv).
"""

import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

FLOOR = 1e-6          # -120 dBFS
CLICK_MS = 5.0
CLICK_FIGURE_DB = -60.0


# ─── measures ──────────────────────────────────────────────────────────────

def read_wav(path):
    """(rate, array[channels, frames]) of a 32-bit float WAV."""
    data = Path(path).read_bytes()
    pos, fmt, body = 12, None, None
    while pos + 8 <= len(data):
        kind, size = data[pos:pos + 4], struct.unpack("<I", data[pos + 4:pos + 8])[0]
        if kind == b"fmt ":
            fmt = struct.unpack("<HHIIHH", data[pos + 8:pos + 24])
        elif kind == b"data":
            body = data[pos + 8:pos + 8 + size]
        pos += 8 + size
    tag, nch, rate, _, _, bits = fmt
    if tag != 3 or bits != 32:
        raise ValueError("%s: not a 32-bit float WAV" % path)
    frames = np.frombuffer(body, dtype="<f4").astype(np.float64)
    return rate, frames.reshape(-1, nch).T


def click_db(run, ref, at, rate):
    """Peak of |run - ref| within CLICK_MS after `at`, in dB re ref's RMS."""
    n = max(1, int(round(CLICK_MS * 1e-3 * rate)))
    peak = float(np.max(np.abs(run[at:at + n] - ref[at:at + n]))) if at < len(run) else 0.0
    if peak == 0.0:
        return -math.inf
    rms = float(np.sqrt(np.mean(ref ** 2))) if len(ref) else 0.0
    return 20.0 * math.log10(peak / (rms if rms > 0 else 1.0))


def _time_above(x, at, rate):
    above = np.nonzero(np.abs(x[at:]) >= FLOOR)[0]
    if len(above) == 0:
        return 0.0
    last = int(above[-1])
    if at + last >= len(x) - 1:
        return None
    return (last + 1) / rate


def convergence_s(diff, at, rate):
    """Seconds after `at` until |diff| stays below -120 dBFS; None = never."""
    return _time_above(diff, at, rate)


def residue_s(run, at, rate):
    """Seconds after `at` until |run| stays below -120 dBFS; None = never."""
    return _time_above(run, at, rate)


# ─── the report ────────────────────────────────────────────────────────────

def fmt_db(v):
    return "-inf" if v == -math.inf else "%.1f dB" % v


def fmt_s(v):
    return "never" if v is None else "%.1f ms" % (v * 1e3)


def figure(path, run, ref, at, rate, title):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    t = (np.arange(run.shape[1]) - at) / rate * 1e3
    fig, ax = plt.subplots(3, 1, figsize=(8, 5.5), sharex=True)
    ax[0].plot(t, run[0], lw=0.6)
    ax[0].set_ylabel("run")
    ax[1].plot(t, ref[0], lw=0.6)
    ax[1].set_ylabel("reference")
    ax[2].plot(t, run[0] - ref[0], lw=0.6, color="C3")
    ax[2].set_ylabel("difference")
    ax[2].set_xlabel("ms from the gesture (channel 1)")
    for a in ax:
        a.axvline(0, color="0.5", lw=0.5)
    fig.suptitle(title, fontsize=9)
    fig.tight_layout()
    fig.savefig(path, dpi=110)
    plt.close(fig)


def main(argv):
    d = Path(argv[0])
    rec = json.loads((d / "check.json").read_text())
    p = rec["plugin"]
    out = ["# %s" % p["name"], ""]
    out.append("`%s` · vendor %s · %s · latency %s samples · declared tail %s samples"
               % (p["bundle"], p["vendor"], p["subcategories"] or "no subcategory",
                  p["latency"], p["tail"]))
    out.append("")

    rows, figs, loud = [], [], False
    (d / "fig").mkdir(exist_ok=True)
    for r in rec["runs"]:
        for k, g in enumerate(r["gestures"]):
            if not g.get("run"):
                continue
            rate, run = read_wav(d / g["run"])
            if run.size and np.max(np.abs(run)) > 0:
                loud = True
            at = g.get("sample", 0) - g.get("from", 0)
            click = conv = None
            res, has_res = None, False
            # Seeded noise per instance: run and reference are different
            # noise, and their difference says nothing about the gesture.
            if g.get("reference") and p["deterministic"]:
                _, ref = read_wav(d / g["reference"])
                n = min(run.shape[1], ref.shape[1])
                run_, ref_ = run[:, :n], ref[:, :n]
                click = max(click_db(run_[c], ref_[c], at, rate) for c in range(run_.shape[0]))
                convs = [convergence_s(run_[c] - ref_[c], at, rate) for c in range(run_.shape[0])]
                conv = None if any(v is None for v in convs) else max(convs)
                worth = click > CLICK_FIGURE_DB or (conv is None and g["kind"] == "preserving")
                if worth:
                    name = "%s-%d.png" % (Path(g["run"]).stem.replace("-run", ""), k)
                    figure(d / "fig" / name, run_, ref_, at, rate,
                           "%s %s · %s" % (r["scenario"], r["expansion"], g["what"]))
                    figs.append((r, g, name))
            if g["what"].startswith("signal off"):
                rs = [residue_s(run[c], at, rate) for c in range(run.shape[0])]
                res = None if any(v is None for v in rs) else max(rs)
                has_res = True
            rows.append((r, g, click, conv, res, has_res))

    if not p["deterministic"]:
        out += ["> **Not deterministic.** Two fresh instances give different output, so runs are"
                " not compared with their references: no click, return or figure below.", ""]

    if not loud:
        out += ["> **Silent at the operating point.** Every recorded output is silence:"
                " the checks below compare silence with silence.", ""]

    out += ["## Gate", "", "| check | scenario | expansion | rate | block | result | detail |",
            "|---|---|---|---|---|---|---|"]
    for g in rec["gate"]:
        out.append("| %s | %s | %s | %d | %d | %s | %s |" % (
            g["check"], g["scenario"], g["expansion"], g["rate"], g["block"],
            "pass" if g["pass"] else "**FAIL**", g["detail"]))
    if not rec["gate"]:
        out.append("| (no gate check ran) | | | | | | |")
    out.append("")

    failed = [r for r in rec["runs"] if r.get("error")]
    if failed:
        out += ["## Runs that failed", "", "| scenario | expansion | rate | block | error |", "|---|---|---|---|---|"]
        out += ["| %s | %s | %d | %d | %s |" % (r["scenario"], r["expansion"], r["rate"], r["block"], r["error"])
                for r in failed]
        out.append("")

    pr = rec["probes"]
    out += ["## Probes", "",
            "- deterministic (two fresh instances, one after the other): %s" % pr["deterministic"],
            "- two live instances side by side differ: %s" % pr["side_by_side_differs"], ""]

    if rec["notes"]:
        out += ["## Notes", ""] + ["- %s" % n for n in rec["notes"]] + [""]

    out += ["## Parameters", "", "| id | title | units | steps | default | shown (norm → text → back) |",
            "|---|---|---|---|---|---|"]
    for q in p["params"]:
        shown = "; ".join("%.2f → %s → %s" % (s["norm"], s["text"] or "?",
                                              "?" if s["roundtrip"] is None else "%.3f" % s["roundtrip"])
                          for s in q["shown"])
        out.append("| %d | %s | %s | %d | %.3f | %s |" % (q["id"], q["title"], q["units"],
                                                          q["stepCount"], q["default"], shown))
    out.append("")

    out += ["## Gestures", "", "| scenario | expansion | rate | block | t | gesture | kind | click | back to reference | residue (declared tail %s samples) |" % p["tail"],
            "|---|---|---|---|---|---|---|---|---|---|"]
    for r, g, click, conv, res, has_res in rows:
        out.append("| %s | %s | %d | %d | %.2f | %s | %s | %s | %s | %s |" % (
            r["scenario"], r["expansion"], r["rate"], r["block"], g["t"], g["what"], g["kind"],
            "" if click is None else fmt_db(click),
            "" if (g.get("reference") is None or not p["deterministic"]) else fmt_s(conv),
            fmt_s(res) if has_res else ""))
    out.append("")

    if figs:
        out += ["## Figures", ""]
        for r, g, name in figs:
            out += ["**%s %s · %s at %.2f s**" % (r["scenario"], r["expansion"], g["what"], g["t"]), "",
                    "![%s](fig/%s)" % (g["what"], name), ""]

    (d / "report.md").write_text("\n".join(out))
    return 0


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit("usage: seam-check-report.py <check-dir>")
    sys.exit(main(sys.argv[1:]))
