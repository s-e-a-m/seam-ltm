# 2026-11-30 — the first Reaper test of the exchange, and what it found

Who: Giuseppe (the test in Reaper, the screenshots, the choices), the agent (the reading of the sheet and the project, the fixes, the analysis).
Branch: `ui-feedback`, off `main` at the merge of plan 4.

## The test

Giuseppe ran multipink, BASTONE and strx in `~/Desktop/test-hub.RPP`, proposed a table at every save, and applied COMMON several times.
The sheet `~/Documents/SEAM/sheets/2026-11-30-152037-38402-seam-sheet.txt` holds the whole exchange after the restart of Reaper at 15:20:

- D #1 → COMMON, sections #2, 3 sections, offset −5.1 dB; the table had integrated only 3.4 s, so its bands below 200 Hz were not settled and weighed nothing.
- W #3 with D #1 → DIFF, sections #4.
- D #5, #7, #9 → COMMON, sections #6, #8, #10, offsets −14.3, −18.2, −18.3 dB, rms 0.9, 0.7, 0.8 dB: each measured through the block before it, and the last two agree.

The proposals of the first Reaper session were gone after the restart: the hub lives in the host's process, and the sheet and the files are what stays.

## What was wrong, and what changed here

- BASTONE's CALIBRATION table read `empty` for both blocks after the four fits, while the state Reaper saved at 15:25 held them (difference 3 sections, common 4 sections at −18.3 dB): the table was not redrawn.
  It and the readout rows now refresh from a timer of their own, as the PROPOSALS zone does, instead of the idle updater.
  The cause in the idle path was not found; Giuseppe's next look in Reaper confirms or not.
- PROPOSALS lists only D and W tables, the ones a gesture can use, and COMMON only on D rows (Giuseppe's choice): a Y table had pushed the D out of the three rows in the first session.
  Test `receiver: pending lists only D and W tables`.
- strx's SAVE TABLE and PROPOSE now light as BASTONE's and lessness's boxes do: one rule for every gesture box, in `plugins/_common/seam_gesture.h` (state, tested in `tests/seam_gesture_test.cpp`) and `seam_gesture_view.h` (drawing, timer), used by strx, BASTONE and lessness, and written in `doc/style/ui-style.md`, *Gesture boxes*.
  The act now runs on the release inside the box, as lessness's did; BASTONE's gesture is bound to the table under the press, since the rows refresh while the button is held.
- strx's band table runs to ±24 dB and doubled its height, 4 px per dB as before (Giuseppe): the uncalibrated S.T.ONE read +15.5 dB at 31.5 Hz and its bar and number ran off the ±12 dB scale.
  The window is 600 × 1062.

## The difference block: analysis, not yet a fix

The DIFF of 15:22 put a +15.6 dB high shelf at 191 Hz on the W path, with no headroom.
An analysis delegated by the agent, checked against the table headers, found why:

- The W table was measured under common #2 and the D table under the recalled block, and `checkDifference` does not compare the common block.
  Common #2 with its offset is −11 to −14 dB from 300 Hz to 2 kHz: that is the W−D gap the fit corrected.
  Pairs measured under one calibration (15:13 and 15:15) read W−D within about ±2 dB above 250 Hz.
- P_dip = (4 P_D − P_W)/3 holds for BASTONE's matrix and test modes, provided every block outside the test selector is the same for both tables.
- The measured P_dip carries the dipole high-pass, so a target of 0 dB asks the transition bands for a cut on W; on a consistent pair the fit gave a −18 dB low shelf at 132 Hz.
  Referring the target to the unfiltered dipole, R_target = −10 log10 hp_power(f, cut), gives one gentle cut of 1–3 dB on the consistent pairs.

Proposed to Giuseppe, then done at his go-ahead (second round below).

## The second test, 17:02–17:05

A fresh BASTONE, D → COMMON: 3 sections, a low shelf at 92 Hz at the +18 dB limit, gain −19.1 dB; the CALIBRATION table filled at once, the Y table stayed out of PROPOSALS, the ±24 dB scale held the uncalibrated bars.
With the amplifier raised 15 dB, S.T.ONE measured within about ±3 dB from 63 Hz up.
The agent pointed Giuseppe to Fit Low 100 Hz before playing loud: the bass shelf is at its limit and the cones get about +18 dB below 100 Hz.
STONE was still undeclared at the COMMON (`stone 0` in the sheet).

## Second round, at Giuseppe's go-ahead

- The difference pair: `checkDifference` refuses a W and a D measured under different common blocks or sub high-pass settings, or with piece/room on.
  The target refers W to the dipoles before their high-pass, `T = −R0 − 10 log10 hp`, in the C++ and in `tools/seam_fit.py`, whose reference header was regenerated.
  On today's consistent pairs the fit gives one cut, −3.2 dB at 5.9 kHz and −0.9 dB at 806 Hz.
  Tests `exchange: difference pair under different chains is refused`, `exchange: difference target is referred to the unfiltered dipole`, `test_difference_target_referred_to_unfiltered_dipole`.
- Fixed windows: every plugin opens `Seam::FixedEditor` (`plugins/_common/seam_editor.h`), which answers the host that it cannot be resized; `tools/check-uidesc.py` refuses a plain VST3Editor (`TestFixedEditor`).
  Five plugins gained `_common` in their include paths for it.
- PROPOSE's frame is red (MeterInv) until a pink field sounds and every band from 63 Hz up has settled, then green: the new accent `Ready`, `#3d8b4cff`, in the palette and the lint (`strx: ready to propose`).

## Verification

Suite 89/89 in `build-test`; the validator 47/47 on all 24 plugins in `build-hub`; `tools/check-uidesc.py` 0/0; `make -C doc test` OK.

## The third test, 18:10

DIFF on W #3 did not arm: its partner was D #1, measured before the common block, and the new check refused the pair, rightly.
The refusal ran off the status row, so Giuseppe saw only that DIFF did nothing; it now reads `#3 + #1: different common blocks: propose a new D in Normal`, within 80 characters (`receiver: a refused difference pair says what to do, in one row`).
The Ready green was too light on the dark background: `#3d8b4cff`.

## The fourth test, 19:08–19:20: 3 dB lost at every COMMON

Giuseppe measured about 3 dB less at the meter after every COMMON, round after round, with the gain at 0: the level had gone into the sections (a high shelf at 127 Hz −14.7, a low shelf at 4.6 kHz −16.3, a peak at 8.2 kHz −10.7).
strx refers `comp_db` to the mean of 31.5 Hz–16 kHz; the bands below Fit Low (120 Hz) read +6 to +16 dB, which the block never lifts, so the bands in the fit's range read 2.4–3.1 dB low in each of the last six tables, and every COMMON took that off.
The common target now has zero weighted mean over the bands the fit uses: the sections correct shape, the level moves only with the headroom gain (`exchange: common target carries no level`, `test_common_target_carries_no_level`).
Giuseppe proposed recovering the loss inside BASTONE; the agent kept the headroom gain as it is, since a make-up above 0 dB would clip a full-scale input, and the loss that kept coming back was this error, not the headroom.
On the last table of the session the new target turns the current block into four sections with zero mean and a gain of −10.3 dB: about 5 dB louder than the block in force, which the operator must expect at the next COMMON.
