# 2026-12-04 — the fit refines before it grows, and RESET

Who: Giuseppe (the test in Reaper on S.T.ONE, the report, the choices), the agent (the reading of the sheet, the simulation, the fix).
Branch: `common-level`.

## The report

After the last change to the common target (shape, never level), Giuseppe ran PROPOSE → COMMON several times on S.T.ONE through BASTONE and strx.
The fit never settled: two blocks took turns, one fuller in the low end and one harsher, and neither made the STONE flat.
He asked for a button in BASTONE that empties the filters, and how many filters, and of which kind, the calibration uses.

## What the sheet says

`~/Documents/SEAM/sheets/2026-12-04-105841-96660-seam-sheet.txt`: D #1 → COMMON #2, W #3 + D #4 → DIFF #5, then D #6 to #18 → COMMON #7 to #19, all at 96 kHz, Fit 110 Hz–16 kHz.

- COMMON #2, from an empty block, had four sections at rms 0.5 dB, and the two tables measured under it read 0.68 and 0.72 dB RMS flat over the fit's range.
- Every COMMON after it had three sections at rms 0.6–1.0 dB, and the tables measured under them read 0.82–1.26 dB.
- The three-section blocks are two families, in turn: a high shelf near 11 kHz, a dip at 700 Hz with Q 0.3 and a high shelf at 115 Hz (#11, #17); or a peak near 14.5 kHz at +11 dB, a dip at 680 Hz and a peak at 145 Hz (#13, #15, #19).

`tools/seam_fit.py` at the previous commit, run on each table with the block it was measured under, gives the hub's sections to the printed digit: the simulation is the plugin.

## Why

- The target of a COMMON is the block in force plus `comp_db`, and `comp_db` was measured through that block: the block cancels, and the target is the same at every round, the STONE's own correction plus noise.
  Repeating COMMON was not an iteration: it refitted one problem from scratch every time.
- The fit grew from an empty block and stopped as soon as the RMS was at most 1 dB: three sections were enough, the residual up to 3 dB stayed, and the next round asked for it again.
- Two three-section blocks fit that target about equally; the noise of a 15–20 s table decided which one the greedy growth found.

A closed loop simulated with the STONE of table #1 and 0.2–0.7 dB of noise per band reproduces it: the old fit alternates three and four sections, the response swinging between 0.65 and 1.2 dB RMS.

## What changed

The fit, in the reference and the C++ together (`tools/seam_fit.py`, `plugins/_common/seam_fit.h`):

- **Refine.** `solve` takes the block in force as its starting point and refits it whole before anything is added (BASTONE passes the common block to COMMON and the difference block to DIFF and REFIT).
- **Grow** as before, with one rule more (Giuseppe: a filter on the spot of another should be a change of that filter): no section may land within a third of an octave of one of its own type, and the peak candidate is placed at the worst point away from every peak.
  Without the rule the fit put two peaks at 100 Hz, −13.6 and +3.4 dB, on a peak narrower than the Q cap.
- **Prune.** A section worth less than 0.05 dB goes, the rest refitted.
  Not while the block would merely stay under the threshold: a section dropped at one round came back at the next in the simulation, another flip.
- **Threshold 0.5 dB**, fixed (Giuseppe's choice for now). Below it the fit chases the table's noise: at 0.7 dB of noise per band the structure already drifts.
- **An active set in the LM.** A parameter on its bound that the step pushes outward is held for that step.
  Found while holding the C++ to the reference: on the `room_200` case a peak with Q on the third-of-an-octave cap zigzagged in gain for sixty iterations, and whether it stopped at iteration 28 or went on was decided by the last bit of a sum (clang at -O2 computes `pow(10, x)` as `exp10`).
  The old reference agreed with the C++ only because the final joint refit brought the two paths back together.
  Now the two agree to 1e-9 dB at -O0 and -O2, the single peak reaches its least-squares gain in eight iterations, and the fits are two to three times faster.

In the closed loop the new fit holds five sections of one structure at 0.50–0.53 dB (noise 0.2 dB) and 0.54–0.61 dB (noise 0.4 dB).
On the tables of the morning it leaves 0.39–0.49 dB RMS, where the hub's fits left 0.6–1.0.

RESET in BASTONE (Giuseppe: the plugin as if thrown away and opened again, without setting the STONE and the fit range again): both blocks and their gain emptied, the difference data forgotten, the piece/room sections back to their defaults through the host; SETUP and DECODER kept.
It is a gesture box in the PROPOSALS status row, beside REFIT, and arms on the first click like DIFF.
The receiver says both blocks empty on the hub, so the sheet records the reset and a table measured before it no longer matches the ids in force.

## Tests

- Python (`tools/test_seam_fit.py`): refine keeps each of the two families, from itself moved off; a cold fit of the same targets finds another structure; no two sections of one type within a third of an octave (synthetic and real tables); a useless section is pruned; the bounded peak reaches its optimal gain; the threshold is 0.5.
  Each verified by mutation: without the warm start, the collision rule, the prune, the active set or the new threshold, its own test fails.
  The first versions of the warm-start tests passed without the warm start (a cold fit of the same target found the same thing) and were rewritten on the two families.
- C++: `seam_fit_test` on the reference's 17 cases (6 new, 4 of them from a block in force); `seam_decoder_receiver_test`: COMMON starts from the block in force, `clear` says both blocks empty.
- The whole suite, 89 tests, in Release.

## Open

- Giuseppe's check in Reaper (TODO).
- Whether eight and four sections are enough: to be discussed only if they are not.
- Two sections of different types on one spot are still allowed; the mk2g reference table gets a +13.8 dB low shelf at 101 Hz against a −17.7 dB peak at 76 Hz, the S.T.ONE one a −3.9 dB low shelf at 4.9 kHz against a −7.8 dB high shelf at 5.7 kHz.

## The evening: the low edge of the fit

Giuseppe's session `~/Documents/SEAM/sheets/2026-12-04-191203-33742-seam-sheet.txt`, S.T.ONE, three runs from RESET at Fit Low 110, 100 and 90 Hz; the refine held the structure in all three (4 sections at 110, 6 at 100 and 90, rms 0.3–0.5 dB).

- The STONE as measured from an empty block (#45) falls by 10.7 dB from the 100 Hz band (+9.4) to the 125 Hz band (−1.3): the box's roll-off, within one third of an octave.
- Fit Low 90 and 100 weight the same bands (the 100 Hz band is in, 79 Hz out); only the low shelf candidate's start differs (180 against 200 Hz). The simulation of the loop gives the two the same blocks; what was heard between them is the trajectory, not the setting.
- With the 100 Hz band in, the fit reaches for the step with every bound: at 100 Hz a peak at 101 Hz, Q 4.32 (the room limit's cap), +18.0 dB (#38); at 90 Hz a low shelf at 126 Hz, +16.6 to +18.0 dB, against a peak at 125 Hz, −9.2 to −11.4 dB (#57–#67), the cross-type pair of the open question.
- The shelf boosts everything below it, where no band is weighted: from 31.5 to 80 Hz the block stands 19–23 dB above 1 kHz (#61–#67), against 4–5 dB at Fit Low 110 (#21). The gain followed, −15.3 to −20.3 dB across the 90 Hz rounds: the fit has no reason to stop the shelf, since what it does below Fit Low costs it nothing.
- The fuller low end heard at 90 Hz is this boost, below the box's cut-off.

Proposed: a one-sided bound below Fit Low (the block no higher there than at the edge), or a budget on the block's span.
Giuseppe, not now: the boost never overshot, since strx still read the bands below Fit Low short after it (+4.8 dB at 31.5 Hz under #46); Fit Low is where a sub takes over, and aligning the STONE below it without a sub is a choice made knowing it costs level on the rest; the bound belongs with the defaults, after the anechoic chamber.
