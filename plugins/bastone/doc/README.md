# BASTONE

BASTONE is the generic decoder of the STONE family, the tetrahedral loudspeakers of the doctoral research *canto alla durata*.
It decodes first-order AmbiX (ACN: W, Y, Z, X) to the four faces of a body (LFU, RFD, RBU, LBD), with BASTOOGE's chain in front of the matrix and a body model to choose.
It is the first plugin built on the decoder engine shared with BASTOOGE (`plugins/_common/seam_decoder.h`), plan 3 of the SEAM hub (`docs/superpowers/specs/2026-11-25-seam-hub-design.md`, *Design 6*).
Its Faust specification is `stt.bastone` in `faust-libraries/src/seam.st.lib`; the C++ is written by hand from it and checked against it by `tools/faust-bastone-ab.sh`.

BASTONE and BASTOOGE are separate on purpose: BASTOOGE is also Francesco Palmieri's plugin and will be finalised for the guitar; BASTONE is the decoder of the family, and the two are expected to diverge.

## Signal flow

```
AmbiX ─┬─ W ─────── bell(fc) → all-pass(fc) → [difference block] ─┐
       └─ X, Y, Z ─ high-pass LR4(fc) ─────────────────────────────┴─ matrix ─ [common block] ─ [piece/room] ─ [sub high-pass] ─ 4 faces
                                                                              ▲ calibration     ▲ choice, by hand
```

- **The bell, the all-pass and the dipole high-pass** are BASTOOGE's (`plugins/bastooge/doc/README.md` says why a decoder and not the amplifier); the bell comes from the body model.
- **The difference block** (on W, after the bell and the all-pass) and **the common block** (on the four faces, after the matrix) are the calibration: second-order sections (peak, low shelf, high shelf), state only, never automatable, readable as a list of type, frequency, Q and gain, which is what makes them transposable to an analogue circuit.
  In this edition nothing fills them: the fit from `strx` band tables, and the gesture that applies it, arrive with plan 4 of the hub, and the window lists both blocks as `empty`.
  A new calibration is crossfaded in over 50 ms, so nothing clicks.
- **Piece/room** is a parametric of eight sections set by hand, after the calibration and apart from it, so that a choice of timbre never touches the calibration.
  Its sections are VST3 parameters and may be automated: frequency, Q and gain glide over 20 ms, and a section switched off or changed in type first glides to 0 dB, where every type is the identity, so neither clicks.
- **The sub high-pass** is a fourth-order Linkwitz-Riley, 40–200 Hz, off by default, that a subwoofer's LR4 low-pass at the same frequency matches; switching it is a 20 ms crossfade.
- **Bypass** removes the bell, the all-pass, the dipole high-pass, the difference, common and piece/room blocks, and keeps the matrix and the sub high-pass, which belongs to the system rather than to the correction.
  As in BASTOOGE every filter keeps running and only the output is chosen.

With the S.T.OOGE mk2g model, both calibration blocks empty, every piece/room section off and the sub high-pass off, BASTONE's output equals BASTOOGE's sample for sample (`tests/seam_decoder_test.cpp`).

## Body models

| Model | Hub number | f1 | Provenance |
|---|---|---|---|
| S.T.ONE | 1 | 344 Hz | measurement by modes, 2026-11-19 (`dream-stone`, `logs/2026-11-19-stone-modi-bastone.md`, `data/stone-bastone.dat`) |
| S.T.OOGE mk2g | 2 | 359.3 Hz | measurements of 2026-11-18 (`dream-stone`, `logs/2026-11-18-stooge-mk2g-primo-ruggito.md`) |

Both follow the dipole/W model r(f) = x²/(1+x²), x = f/f1; each has its own sixteen-row bell table over the same cut range, 100–250 Hz (`plugins/_common/seam_st.h`).
The S.T.ONE bell sits 3–4 Hz lower and 0.1–0.2 dB higher than mk2g's, under the 2 dB repeatability of the measurement: the 2026-11-19 log already concluded that BASTOOGE decodes S.T.ONE as it is, and BASTONE is where each body's own decoding can grow.
The mk2g model is here so that S.T.OOGE can be measured through BASTONE too.
STONED and S.T.ON3L enter, as numbers 3 and 4, when they have been measured by modes.
A model change glides the bell over 20 ms.

## Parameters

| Parameter | Range | Default | Automatable |
|---|---|---|---|
| Body | S.T.ONE, S.T.OOGE mk2g | S.T.ONE | no |
| STONE | ?, 1..8 | ? | no |
| Dipole cut | 100–250 Hz, logarithmic | 160 Hz | yes |
| Test | Normal, W, X, Y, Z | Normal | yes |
| Bypass | off / on | off | yes |
| Sub high-pass | off / on | off | yes |
| Sub cut | 40–200 Hz, logarithmic | 80 Hz | yes |
| Analyser tap | Input, Matrix | Input | no |
| P1..P8 on, type, Hz, Q, dB | Peak / Low Shelf / High Shelf, 20–20000 Hz, Q 0.3–10, ±18 dB | off, Peak, 63 Hz to 8 kHz by octaves, Q 1, 0 dB | yes |

STONE says which physical unit is decoded; it travels on the hub, so a band table can later be matched to the unit it was measured on.

## The analyser

Third-octave levels of W, X, Y and Z on the ISO 266 bands of `strx` (the same band filters, `plugins/strx/source/strx_bands.h`), so that a reading here and a reading in `strx` name the same bands.
The Input tap reads what the decoder decodes (after the test selector, which in Normal is the input); the Matrix tap reads what the matrix receives, after the pre-matrix filters.
Levels are raw mean squares in dB, averaged over max(0.125 s, 10/B) per band.
It runs only while the window is open: it costs 4 × 31 sixth-order band-passes per sample and changes no sound.

## The hub

BASTONE registers on `libseamhub` as `bastone`, says the `decoder` state (test mode, bypass, body, cut, STONE, piece/room on, sub high-pass) and hears nothing yet.
`lessness` lists it, and the sheet records its changes.
`strx` hears the state but does not yet write it into a saved band table: until plan 4, a table's mode is read from the sheet by its time (Giuseppe's measurement of 2026-11-28 found it).
Without the dylib BASTONE decodes exactly the same and its footer reads `HUB UNAVAILABLE`.
Nothing it could hear changes its sound.

## State

178 little-endian doubles, under the suite's append-only contract (`plugins/_common/seam_state.h`; layout in `plugins/bastone/source/bastone_state.h`): the eight settings, the eight piece/room sections, then the difference and common blocks (count and sixteen sections each).
The first three fields are BASTOOGE's, in BASTOOGE's order.
The calibration passes through the same gate as every outside source (`sections::sanitize`), and it reaches the audio thread whole, through a triple buffer, when a preset is recalled while playing.

## Window

600 × 765, strx's width and its two columns (270 px at x = 20 and x = 310), on one cell: every control is 20 px high, menus and number boxes alike, and rows repeat every 24 px.
In each column a row is a label on the left edge and a 140 px control on the right; the two cuts are number boxes, not sliders.
This departs from the suite's slider blocks on purpose, as an experiment to carry back to the other plugins if it holds.

| Left | Right |
|---|---|
| SETUP: STONE, body, analyser tap | DECODER: dipole cut, test, sub cut, then the sub high-pass and bypass toggles |
| PIECE / ROOM: the eight sections, by hand | CALIBRATION: the two blocks, read only, in the same columns |

Across both columns, the analyser (W white, X azure, Y gold, Z red) and two readout rows, then the logo.
The readout shows only what no control shows: the bell in force, and the mode with the hub.
