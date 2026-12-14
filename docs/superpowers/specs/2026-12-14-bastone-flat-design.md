# BASTONE — FLAT instead of Bypass, at the same level (#23)

Issue: #23.
Scope: BASTONE only; BASTOOGE has the same host-bypass hole and is a later, separate change.

## Intent

On a loudspeaker array, pressing Bypass in BASTONE makes the level jump up: the calibration often lives in the sections (the LEAP preset of 2026-11-19 is a −15 dB shelf from 65 Hz with +18 dB at 16 kHz), and Bypass removes them.
The jump can damage the speakers and the ears.
The A/B that Bypass serves is a comparison of colour, not of loudness.

The host's own bypass is worse.
BASTONE does not flag a parameter `kIsBypass`, so Reaper and Nuendo bypass it themselves and pass the input through: the four faces receive raw AmbiX W, Y, Z, X, unmatrixed, unfiltered and uncorrected.
The comment in `bastone_processor.cpp` ("not kIsBypass: a host's bypass passes the input through") has it backwards: without `kIsBypass` the host passes the input; with it, the host hands its bypass button to the plugin.

## Goals

- One parameter, shown as **FLAT** in the window and flagged `kIsBypass`, so the plugin's button and the host's bypass button do the same safe thing.
- FLAT removes the corrective curves only, at the same broadband level, without a jump or a click.
- Fix the state field that makes `seam_check_bastone` red (part 2 of #23).

## Non-goals and anti-goals

- No change to BASTOOGE (later).
- No change to the hub's ABI or to the state layout: the parameter keeps id `kBypass = 2` and its state slot; the hub's decoder state keeps its `bypass` field name.
- Anti-goal: FLAT must never be louder on broadband material than the corrected sound it replaces by more than the tolerance below; a FLAT that jumps is the bug this fixes.
- Anti-goal: FLAT must not remove what protects the speakers or describes the instrument.

## What FLAT removes and keeps (Giuseppe, 2026-12-14)

Removes, as corrections of the place:
- the **difference** block (on W);
- the **common** block (on the faces), including its broadband headroom gain;
- the **piece/room** sections.

Keeps:
- the **body bell** on W (`bell(f1)`): it belongs to the body model chosen by Body, not to the room;
- the **dipole LR4 high-pass** and with it the **W all-pass**: the all-pass keeps W in phase with the filtered dipoles, so the two go together;
- the **matrix** and the **sub high-pass**.

This changes Bypass's current meaning, which also removes the bell, the all-pass and the dipole high-passes (as BASTOOGE and the Faust `select2`).

## The Faust spec (Giuseppe, 2026-12-14: option 1)

`stt.bastone` in `seam.st.lib` (faust-libraries) follows: its `bypass` argument becomes `flat`, and two arguments `gw` and `gf` (linear gains) are added.
With `flat` on, the difference block is replaced by `*(gw)` and the common and piece/room blocks by `*(gf)`; the bell, the all-pass, the dipole high-passes, the matrix and the sub stay in both positions.
The spec says *what* FLAT does; *how* the gains are chosen is a control computation, described here and implemented in the C++, not in the Faust.
`tools/bastone-ir-dump.cpp` reads the engine's gains and `tools/faust-bastone-ab.sh` passes them to the Faust, so the FLAT cases of the A/B stay sample-for-sample comparisons.
The Faust selects without crossfade (static); the A/B compares settled states.

## The level: pink-noise power

FLAT replaces each removed path by a flat gain equal to that path's power gain on pink noise:

- **W path:** `gW² = mean over the grid of |H_diff(f)|²` (difference block, its broadband gain included), applied to W where the difference block was;
- **face path:** `gF² = mean over the grid of |H_common(f) · H_piece(f)|²` (common block with its headroom gain, then piece/room), applied to each face where those blocks were.

The grid is 1/24 octave over the span of strx's 31 third-octave bands, edges included (17.8 Hz to 22.4 kHz, under 0.49 fs as strx's top band); on it pink noise has equal power per point.
(Amended during implementation: a grid stopping at 20 kHz exactly left FLAT 2 dB low with the LEAP preset, whose +18 dB shelf puts most of the power in the top bands; the band edges make the gain and the suite's measurement speak of the same band.)

The mean is **weighted by the spectrum that reaches the block** through the kept chain (my call, after the builder check: an unweighted mean is off by about 0.7 dB with a −15 dB low shelf and the cut at 160 Hz, past the tolerance):
- the difference block's weight is |bell · all-pass|² = |bell|², what W carries to it;
- the faces' weight is the power a face receives from four independent, equal-power pink inputs through the kept pre-matrix filters and the matrix: the matrix's W and dipole row weights times |bell|² and |LR4(cut)|² respectively.

So `g² = Σ w(f) |H(f)|² / Σ w(f)`: the broadband gain the block has on pink noise as it really arrives.
The weights depend on the cut and the body, so the gains are recomputed when the cut's or the body's **target** changes, as well as the blocks' and the piece's.
The responses are those of the **targets** (the block set in force or arriving, the piece sections' targets), not of a gliding state; computed when a target changes, not per sample or per block.
The four faces share one common set and one piece set (the engine sets them alike), so one `gF` serves all four.

Why pink-noise power and not the alternatives:
- the level at one anchor band moves the perceived loudness when the calibration tilts;
- the response maximum guarantees no band is ever louder, but on the LEAP preset it leaves FLAT about 15 dB louder on broadband material.

## Moving without jumps

- The flat gains glide to new values by a one-pole of 20 ms, stepped every 16 samples (the engine's cut smoothing).
- The switch between corrected and FLAT is a **linear crossfade of 50 ms** between the two outputs, before the sub high-pass, as `CalBlock` swaps a calibration; both paths run all the time (as today's bypass keeps every filter running).
  Linear and not equal-power for the same reason as `CalBlock`: the two outputs are the same signal through close filters, so correlated.
- A toggle during a crossfade reverses it from where it is.

## The parameter

- Title **"Flat"**, flags `kCanAutomate | kIsBypass`, same id and state slot; GUI label FLAT (the uidesc title of the toggle).
- The readout says `FLAT` where it said `BYPASS`; the line about "DIPOLE WITHOUT HIGH-PASS" goes, since FLAT keeps the high-pass.
- The comment in `bastone_processor.cpp` is rewritten to say why `kIsBypass` now.
- A documented deviation: VST3 expects a bypassed plugin to sound like its input; for a decoder the raw input on the faces is not a usable sound, so the host's bypass means FLAT.
- The hub's decoder state field stays `bypass` (ABI), and the sheet's `bypass on/off` reads as FLAT; the doc says so.
- A table measured in FLAT is still refused by the fit (`seam_decoder_exchange.h`, "measured with bypass on"; the message says FLAT): the blocks are out, so it measures neither the corrected system nor the raw one (my call).

## Part 2: the fit's body field

`FitData{}` zero-initialises the fitted difference data; `readState` clamps `diff.body` to 1..2 and `diff.cutHz` to the cut's range, so save → load → save differs at field 184 (and would next at 185).
Fix: `FitData` gives a fresh instance `diff.body = 1` and `diff.cutHz = kCutDefault`, set in `bastone_state.h`, not in the shared `exchange::DiffData`, so the receiver is untouched; no layout change.
`seam_check_bastone` turns green on `state-roundtrip`.

## Tests (what proves it)

- **Level** (measured as the sum of strx's 31 band powers, the audible band): the engine with the LEAP-like common block (a −15 dB high shelf at 65.5 Hz, +18 dB high shelf at 16 kHz, the three bells, normalised by `headroomDb`) and a difference block, fed independent pink noise on W, Y, Z, X: the broadband RMS of each face, FLAT vs corrected, within 0.5 dB.
  The same with a tilted calibration (a shelf only) and with piece/room sections on.
  Mutation: dropping `gF` (FLAT at unity) must fail it.
- **Kept chain:** with empty blocks and piece off, FLAT and corrected are equal sample for sample after the crossfade (FLAT removes nothing that is not there).
- **No click:** the sample-to-sample step at the toggle is no larger than the signal's own largest step, by the suite's usual click measure, both directions and reversed mid-fade.
- **Dipole high-pass kept:** in FLAT, a 30 Hz sine on X stays attenuated by the LR4 at the cut (today's bypass passes it).
- **Parameter:** `getParameterInfo` of `kBypass` has `kIsBypass`; title "Flat".
- **State:** a fresh instance save → load → save is byte-identical; `seam_check_bastone` green, including the `bypass` scenario that now runs on BASTONE.
- **Faust:** the edited `stt.bastone` compiles with the expected I/O, and `tools/faust-bastone-ab.sh` passes, FLAT cases included, with the engine's gains passed in.

## Acceptance outside the tests

Giuseppe checks in Reaper and Nuendo that the host's bypass button drives FLAT (both hosts are expected to honour `kIsBypass`; this is the one thing the tests cannot show).

## Left to the builder

The code structure inside the engine (where the gains are computed, how the crossfade is held), the exact click metric (reuse the suite's), the test signal lengths.
