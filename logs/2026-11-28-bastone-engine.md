# 2026-11-28 — the decoder engine and BASTONE (plan 3 of the hub)

Who: Giuseppe (the request and two decisions), the agent (plan, code, tests, documentation).
Plan: `docs/superpowers/plans/2026-11-28-seam-hub-engine-bastone.md`, from the spec `docs/superpowers/specs/2026-11-25-seam-hub-design.md` (*Design 6*, *Order of work* step 3).
Branches: `bastone` here, `feat/st-bastone` in `faust-libraries`; the S.T.ONE table in `dream-stone` (`data/stone-bastone.dat`, `make dati-stone-bastone`).

## Giuseppe's decisions

- The calibration blocks are filled by tests only in this plan: in BASTONE they show as `empty` until the fit of plan 4.
- BASTONE joins the hub now, saying `decoder` and hearing nothing yet.

## What was built

- `seam.st.lib`: `stone_bell` (f1 = 344 Hz), `body_bell`, `section`, `sections`, `sub_hp`, `bastone`; `bastooge` untouched.
- `seam_svf.h`: the low and high shelves of `fi.svf`; the other types are bit-equal to before (`m0 = 1`).
- `seam_st.h`: the S.T.ONE table and `bodyBell`, body numbers 1 S.T.ONE and 2 S.T.OOGE mk2g, as `stoneOfModel` on the hub.
- `seam_sections.h`: `sanitize`, `Cascade`, and `CalBlock`, which swaps a calibration with a 50 ms linear crossfade, the latest waiting set winning.
- `seam_piece.h`: eight gliding sections; off and type changes go through 0 dB, where every type is the identity.
- `seam_subhp.h`: LR4, 40–200 Hz, crossfaded on and off; Bypass keeps it.
- `seam_decoder_analyser.h`: W, X, Y, Z on `strx`'s bands, τ = max(0.125 s, 10/B), only while the window is open.
- `seam_decoder.h`: the whole chain; with mk2g and empty blocks it equals `bastooge::Engine` sample for sample.
- `seam_decoder_hub.h`, `seam_decoder_readout.h`: the `decoder` state and the four footer rows.
- `plugins/bastone/`: the plugin, 900 × 800, state of 178 doubles (BASTOOGE's three first), a triple buffer for the calibration.

## Verification

- Unit tests: `seam_svf_test`, `seam_st_test`, `seam_sections_test`, `seam_piece_test`, `seam_subhp_test`, `seam_decoder_analyser_test`, `seam_decoder_test`, `bastone_state_test`, `seam_decoder_hub_test`.
- `tools/faust-bastone-ab.sh`: 272 cases PASS, worst difference 4.4e-16 against a gate of 1e-12.
- The VST3 validator on `bastone.vst3`: 47 passed, with the hub and with the dylib missing (null mode).
- `make -C doc test`: 24 plugins, `bastone.png` in the pending list until Giuseppe's photo.
- Two mutation checks: an immediate type swap fails `piece: type change is click-free`; a writer that bypasses the triple buffer fails `calibration mailbox: no torn set`.

## Left open

- Giuseppe's check in Reaper at LEAP, on S.T.ONE, with `strx` and `lessness`, and the screenshot `docs/img/bastone.png`.
- Plan 4: the fit (Python reference, then C++), "propose" in `strx`, the pending proposal and the gesture in BASTONE; the fit settings appended to the state.
