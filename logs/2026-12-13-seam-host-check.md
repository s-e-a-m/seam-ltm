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

1. **`lr2xhgr` plays with the wrong divergence until a knob is touched.**
   The Divergence parameter declares 0.25 (90°) as its default, but the member the DSP reads, `fDivergence`, starts at 0.0.
   A freshly inserted `lr2xhgr` sounds with divergence 0 while its knob shows 90°; a project reload (setState) or touching the knob brings the two together.
   Gate: `fresh-return` red after every restart, from sample 0.
   Audible.
2. **`multipink` forgets its preferred pool slot when saved while inactive.**
   `getState` writes `claimedStart_`, the slot claimed while active; an instance loaded and not yet activated has claimed none and saves -1, dropping the preference it just loaded.
   In Reaper: a project saved with the track's FX offline.
   Gate: `state-roundtrip`, component state differs at byte 16 (the `prefStart` field).
3. **`bastone` rewrites one field of its state on every load.**
   With no valid fit, a fresh instance writes the fit's `body` as 0; `readState` clamps it into 1–2, so the next save writes 1.
   Harmless (the field means something only with a valid fit), but the state is not idempotent.
   Gate: `state-roundtrip`, component state differs at byte 1478 (field 184, `fd.diff.body`).

## Left open

- The report (`make -C doc check`) and the third-party acceptance run: see below as they land.
