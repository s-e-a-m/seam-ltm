# 2026-11-28 — the fit and the first exchange, strx → BASTONE (plan 4 of the hub)

Who: Giuseppe (the request, the decisions on `strx`, the window's cell grid), the agent (plan, code, tests, documentation).
Plan: `docs/superpowers/plans/2026-11-28-seam-hub-fit-exchange.md`, from the spec `docs/superpowers/specs/2026-11-25-seam-hub-design.md` (*Design 5*, *Order of work* step 4).
Branches: `fit-exchange` here, `feat/st-gain` in `faust-libraries`.

## Giuseppe's decisions

- `strx` writes the decoder's state into every table it saves (a `decoder:` line), which plan 3 had claimed and not done: his measurement of S.T.ONE through BASTONE, earlier the same day, found it.
- `strx` restarts its band averages when that decoder changes state ("assolutamente sì"), since a table saved seconds after a mode switch carried the previous mode in its low bands while `settled` read 1.00.
- The exchange is proved on S.T.ONE through BASTONE; BASTOOGE follows on the same engine (plan 6).

## What was built

- `seam.st.lib`: `gsections(g, lst)`, a gain before each calibration block; `stt.bastone` takes the two gains.
- `seam_sections.h`: a calibration set carries `gainDb`, crossfaded with it: the common block's headroom offset.
- `tools/seam_fit.py` and `plugins/_common/seam_fit.h`: the fit, the Python as reference and the C++ held to it on eleven cases (same count and types, the response within 0.01 dB per band).
- `seam_decoder_exchange.h`: which table may feed which block, the targets, and the stored difference data that a moved cut or body refits.
- `seam_decoder_receiver.h`: the decoder's side of the exchange, tested against a fake hub.
- `strx`: PROPOSE beside SAVE TABLE, the `decoder:` line, the restart of the band averages.
- BASTONE: hears `band-table`, says `sections`; Fit Low, Fit High and Room Limit; the PROPOSALS zone with COMMON, DIFF, IGNORE and REFIT; the state grows to 248 fields; the window to 600 × 917.

## What the fit found on the measurements of 2026-11-18 and 2026-11-19

These tables were taken with `bamodulex`, not through a decoder, so they only exercise the fit; the next session measures through BASTONE.

| Case | Sections | RMS / max | Block gain |
|---|---|---|---|
| common, S.T.OOGE mk2g D | low shelf 71 Hz +18 dB, low shelf 3.2 kHz −6.0, high shelf 15 kHz +14.8, low shelf 276 Hz +3.9 | 0.80 / 2.13 dB | −17.4 dB |
| common, S.T.ONE D | low shelf 87 Hz +14.9 dB, low shelf 3.1 kHz −6.8, high shelf 12.3 kHz +6.3, peak 64 Hz +8.6 (Q 4.3) | 0.75 / 2.28 dB | −11.5 dB |
| difference, S.T.OOGE mk2g W/D | peak 128 Hz −14.5 dB, peak 1.1 kHz −3.3 | 0.74 / 7.55 dB | 0 |
| difference, S.T.ONE W/D | high shelf 211 Hz −6.6 (Q 6.7), high shelf 935 Hz −4.3, high shelf 388 Hz +8.3 (Q 0.3) | 0.66 / 1.80 dB | 0 |

For Giuseppe to judge before the session:

- With the default Fit Low of 63 Hz the common block lifts the bass by 15–18 dB to make the cones flat down there, and its gain then drops the whole block by 11–17 dB to keep the highest gain at 0 dB: the level the instrument loses is the price of that lift, and a 5" cone pushed that much under 100 Hz may run out of excursion.
  Raising Fit Low (to 100 or 125 Hz) is the operator's way out, as the spec intends.
- The difference block on S.T.OOGE wants −14.5 dB at 128 Hz: the measured W/dipole ratio is large near the cut, where the high-pass weighs it only partly.

## Verification

- `seam_fit_test`: the section response within 2.6e-9 dB of `Svf`; the C++ agrees with the reference on its eleven cases (830 checks); eight sections in 108 ms at -O2, 379 ms in Debug.
- `seam_fit_py_test`: twelve tests, among them the one that found a +16 dB peak at Q 9 hidden between the 630 and 800 Hz bands on S.T.ONE's difference, now fitted on a 1/9-octave grid.
- `seam_decoder_exchange_test`, `seam_decoder_receiver_test`, `strx_proposal_test`, the extended `strx_*`, `bastone_state_test`, `seam_decoder_hub_test`, `seam_sections_test`.
- `tools/faust-bastone-ab.sh` with the block gains: 272 cases PASS, worst 1.1e-16.
- The VST3 validator on `strx` and on `bastone`: 47 passed, with the hub and with its dylib missing.
- `tools/check-uidesc.py`: 0 errors, 0 warnings.

## The final review

A fresh reviewer read the whole branch; three findings were Important, and one Minor was graded up, all fixed with a test that failed first:

- A D table for COMMON is checked against the whole chain in force (difference block, cut, body) and refused with piece/room on; the sub high-pass's roll-off is left out of the target.
  Without this, COMMON on the D of a pair just used for DIFF would have corrected the spectrum from before the difference fit.
- `strx` watches the decoder from a timer while it is active, window open or not, so a mode switch made before its window is first opened still restarts the bands.
- A recalled calibration, and one whose post the hub refused, get a local id (`receiver::CalIds`) instead of 0, which named the empty block, so older tables can no longer match them.
- `strx` copies the decoder state by value before saving, so the proposal and the file name the same decoder even when the write is slow.

## Merged

`fit-exchange` merged into `main` locally (975d43b), `feat/st-gain` into `master` in `faust-libraries` (f2cf235), at Giuseppe's request; not pushed.
The suite on the merged `main`: 88/88; the `build` tree rebuilt in Release with Reaper closed, for his check.
The agent.

## Left open

- Giuseppe's check in Reaper, and the window, which grew to 600 × 917.
- Plan 5: the session at LEAP on S.T.ONE, D and W through BASTONE, proposed, applied, remeasured.
- `strx`'s screenshot predates PROPOSE.
