# 2026-12-13 — seam-host check: the Reaper round, automated

Who: Giuseppe (the need, the gestures, the choices), the agent (the design, the host, the tests).
Branch: `feat/seam-host-check`.
Roadmap: `docs/superpowers/specs/2026-12-13-seam-host-roadmap.md` (this is phase 1).
Spec: `docs/superpowers/specs/2026-12-13-seam-host-check-design.md`; plan: `docs/superpowers/plans/2026-12-13-seam-host-check.md`.

## The need

After every build Giuseppe takes each plugin through Reaper: sources and audio files in, routing tampered with, things switched off and on, "touching a bit of everything", listening for a click at the gesture, a residue after the signal stops, a sound that does not come back.
A generator must let nothing in; every parameter is checked for its range, its steps, the number it shows, the click when it moves.
`check` does that round on the binary that ships, for every plugin, and keeps a record.

## What was built

- The host core split into a module loaded once and instances made from it; instances process audio with a playing transport.
- Test signals (silence, sine, white, pink from multipink's own filter, impulse), a float WAV writer, and a text format for scenarios.
- `seam-host check <bundle> -o <dir>`: runs scenarios, pairs every run with a reference run, judges five gate checks (finite, fresh-return, input-unread, state-roundtrip, block-invariant), writes `check.json` and WAV excerpts.
- The standard matrix, fourteen scenarios in `tools/seam-host/scenarios/`, each saying which Reaper gesture it stands for.
- `seam_check_<plugin>` in ctest, label `heavy`: the gate of the matrix for each of the 24, 53 s for the whole suite on four cores.

## What the work found

- **VST3 lets a host switch a bus only while the plugin is inactive.** A bus gesture is therefore a restart; Reaper's routing tampering (the input goes silent, the plugin never knows) is the `signal off/on` gesture.
- **A fresh instance is compared the way a DAW reopens a project**: restored from the state the running instance had at the restart, not set through parameter changes, so parameter smoothing cannot make the gate flaky.
- **Stepped parameters must be set on a step.** The first run had `bastooge` and `ltglide` red for the host's fault: 0.37 on a four-step menu or a toggle is rounded by the processor and read back differently. Fixed in the host.
- **A test that measured from the excerpt's own start proved nothing**: a gesture landing late moves the excerpt with it. Positions are now absolute (`sample`, `from` in `check.json`), and the test went red under the mutation that stops splitting blocks.
- **A mutation run once wrote two hub sheets among the operator's.** Disabling the hub isolation ran the whole Python suite unisolated; two `ltglide` sheets landed in `~/Documents/SEAM/sheets` (22:46). They were moved out, and every check test now runs with `HOME` in its scratch folder.

## First run — findings in the plugins

Reported, not fixed: each is its own piece of work, Giuseppe's to schedule. Their `seam_check_*` tests stay red until then.

1. **`lr2xhgr` plays with the wrong divergence until a knob is touched** ([#21](https://github.com/s-e-a-m/seam-ltm/issues/21), with the question of a 0–180° range).
   The Divergence parameter declares 0.25 (90°) as its default, but the member the DSP reads, `fDivergence`, starts at 0.0.
   A freshly inserted `lr2xhgr` sounds with divergence 0 while its knob shows 90°; a project reload (setState) or touching the knob brings the two together.
   Gate: `fresh-return` red after every restart, from sample 0.
   Audible.
2. **`multipink` forgets its preferred pool slot when saved while inactive** ([#22](https://github.com/s-e-a-m/seam-ltm/issues/22)).
   `getState` writes `claimedStart_`, the slot claimed while active; an instance loaded and not yet activated has claimed none and saves -1, dropping the preference it just loaded.
   In Reaper: a project saved with the track's FX offline.
   Gate: `state-roundtrip`, component state differs at byte 16 (the `prefStart` field).
3. **`bastone` rewrites one field of its state on every load** ([#23](https://github.com/s-e-a-m/seam-ltm/issues/23), with the Bypass level jump).
   With no valid fit, a fresh instance writes the fit's `body` as 0; `readState` clamps it into 1–2, so the next save writes 1.
   Harmless (the field means something only with a valid fit), but the state is not idempotent.
   Gate: `state-roundtrip`, component state differs at byte 1478 (field 184, `fd.diff.body`).

## The report

- `tools/seam-check-report.py` (numpy + matplotlib, added to `requirements.txt` for the `.venv`) reads a check directory and writes `report.md`: the gate, the probes, the parameter table with the text each value shows and the value it parses back to, and per gesture the click, the time back to the reference and, after `signal off`, the residue beside the declared tail; a figure where a click passes -60 dB or a return never comes.
- `make -C doc check` runs the full matrix and the report for every built plugin into `build/check/<name>/`: about three minutes for the suite, incremental on the bundle and the scenarios.
- **Excerpts had to shrink.** With the plan's 2 s per excerpt the folder reached 1.4 GB (`bastone` alone, with its sixty parameters, 352 MB); 0.1 s before and 0.5 s after a gesture (2 s after `signal off`), and one file when the reference is identical, bring it to about half a gigabyte.
- **A non-deterministic plugin cannot be compared with its reference**: the first third-party run drew 580 figures of two different noises. Such plugins now get a warning at the top of the report and no click, return or figure.

## Others' plugins — acceptance

Run by hand (machine-specific, not in ctest) on two free MeldaProduction plugins, the SEAM layer off:

- **`MUtility`** (`Fx|Tools`, 180 parameters, a stereo input, a stereo sidechain and a stereo output): the whole matrix runs; the gate holds except `state-roundtrip`, whose state changes at byte 1007 of 1024 on every save, which looks like a counter or an id of Melda's own.
- **`MNoiseGenerator`**: declared `Fx|Tools`, not `Generator`, so `input-unread` does not apply; two fresh instances give different noise, so the gate shrinks to `finite`, as the design says.

The host needed nothing SEAM-specific to take them through.

## Final review

A fresh reviewer read the whole branch (statically: nothing was run, since plugins under test register with the hub).
Fixed, each with a test that failed first:

- **A gesture failing after the first one crashed the host** instead of reporting it (a plugin refusing 96 kHz, exactly the third-party case). Failed runs are now recorded and shown in the report, and never stop the check.
- **`finite` judged one scenario**; it now covers every output the check produces, references, fresh instances and probes included.
- **A NaN made a plugin "not deterministic"** (NaN differs from NaN), which would have switched off half the gate; the probe compares bits.
- **`block-invariant` could pass on a run that failed part-way.**
- **The fresh instance's transport started at zero** while the running one's did not: a tempo-synced plugin we did not write would have gone red for the host's fault. The fresh instance is now placed where the running one stood, and project time stops with the transport.
- **Silence at the operating point** is the first note of `check.json`, not only a line in the report.
- **`make -C doc check` reused records after a host fix**; it now depends on `seam-host`.

Deferred minors are listed in the plan's ledger and the final message: corner cases of custom scenarios, a minimal WAV header, `ProcessData` without event lists, shared hub folders under `ctest -j`.

## Left open

- The three plugin findings above, each its own piece of work; until then `seam_check_lr2xhgr`, `seam_check_multipink` and `seam_check_bastone` are red in `ctest -L heavy`.
- Phase 2 (`measure`) builds on this: more signals (sweeps, multitone, two-tone) and measuring scenarios, the hub read while the plugin runs.
- Click and return have no thresholds yet: they stay in the report until reading a few reports shows where a threshold belongs.
