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
  They are fitted from `strx`'s band tables and applied by the operator's gesture (plan 4 of the hub, *Calibration* below); the window lists both blocks with their sections and gain.
  A new calibration is crossfaded in over 50 ms, so nothing clicks.
- **Piece/room** is a parametric of eight sections set by hand, after the calibration and apart from it, so that a choice of timbre never touches the calibration.
  Its sections are VST3 parameters and may be automated: frequency, Q and gain glide over 20 ms, and a section switched off or changed in type first glides to 0 dB, where every type is the identity, so neither clicks.
- **The sub high-pass** is a fourth-order Linkwitz-Riley, 40–200 Hz, off by default, that a subwoofer's LR4 low-pass at the same frequency matches; switching it is a 20 ms crossfade.
- **Flat** takes the corrections of the place out: the difference block, the common block with its broadband gain, and the piece/room sections. It keeps the body bell (the instrument), the dipole high-pass with the W all-pass (the pair keeps W in phase with the dipoles), the matrix and the sub high-pass (the system).
  Each removed block becomes a flat gain, its power on pink noise as it reaches the block, so FLAT compares colour, not loudness: a plain bypass jumped by the whole attenuation of the calibration, while FLAT stays within a few hundredths of a dB of it on strx's bands (tests/seam_decoder_test.cpp).
  The switch crossfades over 50 ms and the gains glide when the calibration, the cut or the body moves.
  The parameter is the host's bypass (`kIsBypass`): Reaper's and Nuendo's bypass buttons drive FLAT instead of passing raw AmbiX to the faces (#23). It was called Bypass until #23; the id, the state slot and the hub's `bypass` field are unchanged, so sessions and automation carry over.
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
| Flat | off / on | off | yes (the host's bypass) |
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

## Calibration

`strx` measures with BASTONE in the chain, FLAT off and the calibration in force, so every table is a residual (spec, *Design 5*), and PROPOSE posts it on the hub.
BASTONE shows in the PROPOSALS zone the three newest tables it hears that a gesture can use, D and W, `#12 · D · 14:32 · 646 s`.
X, Y and Z tables stay in the sheet and in the files, and never push a D out of the three rows.
The gestures light in SliderActive when pressed and act on the release (`doc/style/ui-style.md`, *Gesture boxes*):

- **COMMON**, on D rows only, fits the common block from a D table: Normal, multipink decorrelated on four slots, measured under the chain in force (the same common and difference blocks, cut and body), with piece/room off.
  The sub high-pass may be on: its known roll-off is left out of the target, so the block never lifts what the sub high-pass removes.
  The target is flat between Fit Low and Fit High (63 Hz and 16 kHz by default): the block in force plus the table's `comp_db`, less its own mean over those bands.
  The fit starts from the block in force and corrects it: it moves the sections already there before it adds one (*The fit*, below).
  The sections correct shape, never level: `comp_db` is referred to the mean of 31.5 Hz–16 kHz, and without that the bands below Fit Low, which the block never lifts, lowered the instrument about 3 dB at every COMMON (2026-11-30).
  The block is then lowered so its highest gain is 0 dB, and that gain is shown with it.
- **DIFF** pairs a W table (test W) with the newest D table of the same STONE, or the other way round, and asks whether they were taken at the same position; DIFF again fits the difference block on W.
  The dipole power comes from the pair, P_dip = (4·P_D − P_W)/3, and the target brings W to the level of the dipoles before their high-pass: the measured ratio aims at −10·log10 of the high-pass's power response, not at 0 dB, so W is not cut in the transition band, where only W carries the low end.
  The target is weighted by the same power response, so bands far below the cut weigh nothing.
  A pair at different source levels, cuts or body models, under another difference block, under different common blocks or sub high-pass settings, or with piece/room on, is refused: everything outside the test selector must cancel in the ratio.
  On 2026-11-30 a pair under two common blocks gave +15.6 dB on W, and a 0 dB target gave −18 dB at 132 Hz; both are now ruled out.
- **IGNORE** says no; the table leaves the list.

The status row under the three rows says the last outcome, and holds two more boxes:

- **REFIT**, when the difference block is stale (below).
- **RESET** empties both calibration blocks and their gain, forgets the pair the difference block was fitted from, and puts the eight piece/room sections back to their defaults: the plugin as if thrown away and opened again, with SETUP (STONE, body, analyser, fit range, room limit) and DECODER (cut, test, sub, FLAT) kept (Giuseppe, 2026-12-04).
  It arms on the first click, as DIFF does, and acts on the second, since a calibration costs a measurement to make again.
  It says both blocks empty on the hub, so the sheet records it and a table measured before it is no longer accepted.

### The calibration procedure

Written with Giuseppe after his test of 2026-11-30 on S.T.ONE.
It defines the instrument's starting point, in the anechoic room; in a hall it refines that point.

Before measuring: STONE set, Fit Low chosen (100 Hz kept the common block's gain at −5.9 dB on S.T.ONE, where 63 Hz cost −19 dB), piece/room off, the amplifier flat.
Every table is proposed once PROPOSE's frame turns green.

1. **The common block.** Test Normal, PROPOSE, then COMMON on the D row.
   BASTONE drops by the block's gain: bring the level back on the amplifier, sound level meter in hand.
2. **The difference block.** Test W, PROPOSE; then Test Normal, PROPOSE: a new D, measured right after the W.
   DIFF on either row, then DIFF again to confirm the position.
   Nothing changes between the two tables: no COMMON, no amplifier gain, no sub high-pass, or the pair is refused.
3. **The common block again.** The difference block changes what a D table measures, so a new D closes the round: Test Normal, PROPOSE, COMMON.

Every COMMON fits the block in force plus what is left, starting from that block, so repeating step 3 refines without adding up and without changing the block's structure; since the sections carry no level only the block's gain moves the instrument's level: once the first jump is made up on the amplifier, later rounds change it by little.
The round is over when a new pass barely moves.
Step 2 can be repeated the same way, always with a fresh W and D in a row.
The amplifier's gain may change between rounds, since the fit reads the shape of the curve, not its level; never between the W and the D of one pair.
A calibration recalled with a preset gets a local id, so only tables measured after the recall are accepted against it.

To start over, RESET, then step 1.

### The fit

The fit is the same in `tools/seam_fit.py` (the reference) and `plugins/_common/seam_fit.h`, to 1e-9 dB: second-order sections only (peak, low shelf, high shelf), up to eight in the common block and four in the difference block, Q 0.3–10, ±18 dB.
It works in three steps (2026-12-04):

1. **Refine.** The sections of the block in force are the starting point, and all of them are moved together (Levenberg–Marquardt) before anything is added.
2. **Grow.** While the weighted residual is over 0.5 dB RMS, one section at a time is tried: a peak at the worst point, a low shelf, a high shelf, each followed by a joint refit of all the sections.
   No section may land within a third of an octave of one of its own type: there the answer is to change that section, which the refit has already tried.
3. **Prune.** A section that is worth less than 0.05 dB goes, and the others are refitted without it.

The threshold was 1 dB until 2026-12-04, and every fit started from an empty block.
On S.T.ONE nine COMMONs in a row stopped at three sections just under 1 dB, and two different blocks took turns, one fuller in the low end, one harsher, while the first fit of the morning, four sections at 0.5 dB, had measured flattest.
A parameter that rides its bound (Q at 0.3 or at the third of an octave, gain at ±18 dB) is held while the others converge, so the fit does not stop short of the optimum.
Below the Room Limit (200 Hz by default, 0 in an anechoic room) no section is narrower than a third of an octave, so the fit cannot dig a hole that exists at one point of the room.
It reads the target between the band centres too, so no section narrower than the bands can hide between them.
A fit says its sections on the hub, so the sheet records every calibration applied, and the new set is crossfaded in over 50 ms.
When the cut or the body moves after a difference fit, the block is marked stale and REFIT fits it again from the stored pair, moved by the known change of the bell and of the high-pass, without measuring again.

## The hub

BASTONE registers on `libseamhub` as `bastone`, says the `decoder` state (test mode, bypass (FLAT), body, cut, STONE, piece/room on, sub high-pass, the calibrations applied) and `sections`, and hears `band-table`.
`lessness` lists it, and the sheet records its changes.
`strx` writes that state into every table it saves or proposes (a `decoder:` line), and restarts its band averages when it changes.
Without the dylib BASTONE decodes exactly the same and its footer reads `HUB UNAVAILABLE`.
Nothing it could hear changes its sound.

## State

248 little-endian doubles, under the suite's append-only contract (`plugins/_common/seam_state.h`; layout in `plugins/bastone/source/bastone_state.h`): the eight settings, the eight piece/room sections, the difference and common blocks (count and sixteen sections each), then the blocks' gains, the three fit settings and the pair the difference block was fitted from.
Hub ids are not stored: after a reload only tables measured since then match the calibration in force.
The first three fields are BASTOOGE's, in BASTOOGE's order.
The calibration passes through the same gate as every outside source (`sections::sanitize`), and it reaches the audio thread whole, through a triple buffer, when a preset is recalled while playing.

## Window

600 × 917, strx's width and its two columns (270 px at x = 20 and x = 310), on one cell: every control is 20 px high, menus and number boxes alike, and rows repeat every 24 px.
In each column a row is a label on the left edge and a 140 px control on the right; the frequencies are number boxes, not sliders.
This departs from the suite's slider blocks on purpose, as an experiment to carry back to the other plugins if it holds.

| Left | Right |
|---|---|
| SETUP: STONE, body, analyser tap, Fit Low, Fit High, Room Limit | DECODER: dipole cut, test, sub cut, then the sub high-pass and FLAT toggles |
| PIECE / ROOM: the eight sections, by hand | CALIBRATION: the two blocks, read only, in the same columns |

Across both columns, PROPOSALS (*Calibration* above), the analyser (W white, X azure, Y gold, Z red) and two readout rows, then the logo.
The readout shows only what no control shows: the bell in force, and the mode with the hub.
