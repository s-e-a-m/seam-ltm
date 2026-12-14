# 2026-12-14 — BASTONE: FLAT instead of Bypass (#23)

Design: `docs/superpowers/specs/2026-12-14-bastone-flat-design.md`.
Plan: `docs/superpowers/plans/2026-12-14-bastone-flat.md`.

## Why

Giuseppe's note on #23: pressing Bypass made the level jump up, which on a loudspeaker array can damage the speakers and the ears.
The calibration often lives in its sections: the LEAP preset of 2026-11-19 is a −15 dB shelf from 65 Hz with +18 dB at 16 kHz, and its broadband headroom gain is only the top of that.
Bypass removed all of it.

The host's bypass was worse.
BASTONE did not flag `kIsBypass`, so Reaper and Nuendo bypassed it themselves and passed raw AmbiX W, Y, Z, X to the four faces.
The old comment in the processor said the opposite of what VST3 does.

## What changed

- **FLAT** (the parameter titled Flat, id and state slot unchanged, flagged `kIsBypass`) takes out the difference block, the common block with its gain, and the piece/room sections.
  It keeps the body bell, the W all-pass with the dipole high-passes, the matrix and the sub (Giuseppe: "non eliminerei il filtro LR ai dipoli ma solo le curve correttive"; "la campana resta").
- Each removed path becomes a flat gain, its power on pink noise as it reaches the block (`plugins/_common/seam_decoder_flat.h`): W through the bell, the faces through the matrix of four independent inputs, the dipoles through the LR4.
- The switch crossfades linearly over 50 ms; the gains glide by the cut's one-pole when the calibration, the piece, the cut or the body moves.
- The readout says FLAT; the warning "DIPOLE WITHOUT HIGH-PASS" is gone, since FLAT keeps the high-pass. The fit refuses a table measured with FLAT on.
- The Faust spec (`stt.bastone` in faust-libraries) takes `flat, gw, gf`: what FLAT does is in the Faust, how loud is the decoder's control computation (Giuseppe chose this, option 1).
- The state's fit fields start valid (body 1, the default cut), so a fresh instance's save, load, save is byte-identical: `seam_check_bastone` is green.

## Measured

FLAT minus corrected, in the audible band as the suite measures it (the sum of strx's 31 band powers), four independent pink inputs, cut 160 Hz, S.T.ONE, 48 kHz:

| calibration | face 0 | face 1 | face 2 | face 3 |
|---|---|---|---|---|
| LEAP-like + difference | +0.03 | +0.07 | −0.05 | +0.07 |
| tilt (low shelf −15 dB) | −0.03 | −0.03 | −0.03 | −0.03 |
| LEAP-like + difference + piece | +0.03 | +0.06 | −0.05 | +0.08 |

(dB; `tests/seam_decoder_test.cpp`, "FLAT keeps the level on pink noise".)

The first implementation followed the design's grid, 20 Hz to 20 kHz, and came out 2.1 dB low on LEAP.
The +18 dB shelf puts most of the corrected power in the top bands, and strx's top band reaches 22.4 kHz.
The grid now spans the 31 bands edge to edge; a grid up to Nyquist would also count the power above hearing, which at 96 kHz would decide the level by what nobody hears.

Faust/C++ A/B (`tools/faust-bastone-ab.sh`): 288 cases, FLAT on and off at 48 kHz and at 96 kHz, worst difference 2.2e-16.

seam-host: `seam_check_bastone` green; a full check (not `--gate`) runs the `bypass` scenario on BASTONE now that it has a bypass parameter.

## Final review

No Critical findings, one Important: the processor re-sends the eight piece sections on every block, and each call recomputed the flat gains (about 50 us a block, some 27 % more CPU).
They are now recomputed only when a target really moves (test "the flat gains are computed only when a target moves").

Known limits, left as they are:

- In test W, FLAT is about 1.1 dB louder than corrected at 48 kHz and 1.4 dB at 96 kHz: `gf` is weighted for four equal inputs, and test W sends one input at twice the amplitude. Not a speaker risk, and FLAT measurements are refused by the fit anyway.
- At 96 kHz, the pieces' rate, the reviewer's probe gives +0.14 dB in Normal; the level test runs at 48 kHz only.
- FLAT equals the corrected chain bit for bit only with nothing to remove; with a piece section on at 0 dB it is equal within rounding.

## What the tests cannot show

- That Reaper and Nuendo route their bypass button to a `kIsBypass` parameter: Giuseppe checks it in both.
- The departure from VST3's convention is deliberate: a bypassed plugin is expected to sound like its input, and for a decoder that input is not a usable sound.

## Next

BASTOOGE has the same host-bypass hole (no calibration blocks, so a small jump, but raw AmbiX on the faces); its own change, after this one.
