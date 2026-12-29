# Suite roadmap — ready for the anechoic room

Date: 2026-12-29.
Status: the direction is Giuseppe's (2026-12-29); the order in detail is the agent's proposal, to be confirmed.
Each step gets its own design before it is built.
Related: `2026-11-25-seam-hub-design.md` (the hub), `2026-12-13-seam-host-roadmap.md` (the host).

## The direction

The anechoic room is not settled: the dialogue with its contact person has not happened yet, and there is no date.
Giuseppe's decision:

- close now only what can be closed at LEAP;
- leave the system as ready as possible for the anechoic room;
- the tetrahedral measurements must already work when the room opens.

The hub is the control plane of the suite: a member measures and proposes, the operator accepts by a gesture, another member applies, the sheet records.
That cycle runs today for the timbre of a STONE (`strx` → BASTONE).

## The path to the anechoic room

| Step | What | Done when |
|---|---|---|
| 1 | The LEAP session on S.T.ONE (plan 5 of the hub) | the calibration procedure runs to its end, and the sheet and the tables are in `dream-stone` |
| 2 | `strx` with tetrahedral and cubic inputs | four and eight microphones are read, saved and proposed |
| 3 | The decoder receives those measurements | BASTONE fits from them, by gesture |
| 4 | The rehearsal at LEAP | the whole anechoic procedure is run once in the "wrong" room, from a written protocol |

After step 4 the room changes only the data.

### Step 1 — what closes at LEAP

Done on 2026-12-29 (`dream-stone`, `logs/2026-12-29-stone-cavo-rotazione-calibrazione.md`), except the Nuendo bypass of #23.
The rotation was explained by an inverted cable on one face.
DIFF is not to be used until #25 is decided.

- The calibration procedure (`plugins/bastone`, README) on S.T.ONE, a minute before every save.
  Its parts were tried on 2026-11-30 and 2026-12-04; the complete session is still open.
- The rotation test, postponed since 2026-11-28: Test X at 0°, 90°, 180°, 270° about Z.
  On that day the rotation did not swap lobe and null, and the cause is unknown.
  It matters for step 2: until it is understood, a reading of the dipoles cannot be trusted.
- The checks still open on BASTONE in the host, #23 (the Nuendo bypass) included.

### Step 2 — `strx`, tetrahedral and cubic

Two TETRARECs can be mounted around S.T.ONE at LEAP (Giuseppe, 2026-12-29), so the cubic input is tried in the room.

What is known:

- Tetrahedral is one TETRAREC around the instrument: four omnidirectional microphones on the regular tetrahedron inscribed in the 1 m cube, 0.866 m from the centre.
  Cubic is two of them, upright and inverted on z: the eight corners of the cube.
- `abmodulexw(dual, ...)` in `seam.ambisonics.lib` already holds both orientations.
- Giuseppe linearises the power, not the frontal response, and stays agnostic on what the two TETRARECs will show (2026-11-25).
- `strx` accepts two channels only (`setBusArrangements`), and its analysis is stereo throughout.

Proposed by the agent, for the design:

- The main reading is the mean power over the microphones.
  For a source of order 0 and 1 the four vertices already give the exact mean over the sphere (the tetrahedron is a spherical 2-design); the eight of the cube also cancel the products of first and second order.
  Where the two readings differ, the instrument radiates above the first order.
- Every microphone is kept in the table: the mean alone would hide a wrong cable or an unequal gain.
- The microphones need a level match before the measurement, since an unequal sensitivity reads as directivity.
  It is done before, by a plugin of its own, GRAPPOLO (`2026-12-29-grappolo-design.md`), and `strx` applies no correction (Giuseppe, 2026-12-29).
- The hub needs a compact arm: four or eight tables in the present `SeamHubBand` (32 bytes a band) exceed the 4096 bytes of the payload.
  Level and settled as floats, 31 bands by 8 microphones, take 1984.

### Step 3 — the decoder

If `strx` also posts the mean power in the shape of today's `band-table`, COMMON needs little or no change.
Whether DIFF should read the modes from the tetrahedral table is part of the design.
BASTONE already carries the S.T.OOGE mk2g body, so the anechoic room does not wait for the second edition of BASTOOGE.

### Step 4 — the rehearsal

It yields the written protocol: positions, levels, order of the measures, names of the files, what to check before leaving the room.

## What waits for the anechoic data

- BASTONE's Fit Low default, the boost below it, the hand-over to the sub, the number of sections.
- The CALIB gesture.
- The guitar glissando, for S.T.OOGE only.

## What comes after, or beside

None of these blocks the anechoic room.

- **Time and place**: the speed of sound (#15), the spreading reference (#14), LATENS (`2026-12-28-latens-design.md`), then ADDELAY and DDELAY on the hub.
  LATENS repeats the hub's cycle in a second domain; its spec stays a proposal.
  For the *sidereus* report the latency can be read from a loopback recorded in the DAW.
- **BASTOOGE, second edition** (plan 6 of the hub).
- **Scene**: #18, #19, #20.
- **Proof**: `seam-host measure` and the measured chain in the documentation (its own roadmap).

## Open, for Giuseppe

- Which other STONEs go to the anechoic room, since BASTONE needs a body model for each.
