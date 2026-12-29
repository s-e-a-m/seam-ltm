# GRAPPOLO — matching four or eight microphones as pressure probes

Date: 2026-12-29.
Who: Giuseppe (the method, the name, the decisions marked as his); the agent (Claude: drafting, the rest).
Status: approved by Giuseppe, 2026-12-29. Plan: `docs/superpowers/plans/2026-12-29-grappolo.md`.

## Intent

The tetrahedral and cubic measurements of a STONE need four or eight microphones that read the same pressure in the same way; an unequal gain would read as directivity.
The same is needed for every TETRAREC in concert.

Giuseppe already does it by hand, and the plugin follows his method:

1. eight inputs of the Audient preamplifier, all set alike;
2. pink noise from a source, a STONE or another loudspeaker;
3. the microphones in a cluster on one stand, close together, at 1 m;
4. the gains set by reading the levels on TotalMix.

He uses omnidirectional microphones only, as pressure probes in the field, all equal, and never sets a gain "for the instrument".
The gain also ties the digital level to the sound level meter: with `multipink` at −23 dBFS and the STONE at, say, 90 dB(C), the input is brought to −23 dBFS as well, so a reading in dBFS is a reading in dB(C), and 0 dBFS is 113 dB(C).

In a cluster every microphone receives the same field at the same point, so the source and the room almost cancel in the comparison.

## Goals

- Say, for each microphone, how many dB its gain must go up or down to match microphone 1.
- Say when microphone 1 stands at the level of `multipink`, on the absolute scale (Giuseppe).
- Say when a microphone is wired in inverted polarity.
- Write the result to a file.

## Non-goals and anti-goals

- No automatic compensation: the gains are turned on the preamplifier (Giuseppe).
- No goniometer and no spectrum (Giuseppe): there would be no means to correct what it shows.
- The audio passes unchanged, bit for bit.
- Not a sound level meter: the dB(C) are the ones the operator reads and enters.

## What it reads

| Reading | How | Green |
|---|---|---|
| Microphone 1, absolute | broadband RMS in dBFS against the target | within ±0.5 dB |
| Microphones 2–8 | level minus that of microphone 1, 250 Hz–2 kHz | within ±0.2 dB |
| Polarity | sign of the correlation with microphone 1, 250–800 Hz | same sign |

- **Why a middle band for the differences.** Above it the few centimetres between the capsules matter; below it, the rumble of the room.
- **Why broadband for microphone 1.** It is the reading of TotalMix that Giuseppe uses, and the one `multipink`'s number is defined on.
- **Microphone 1 is the reference, always.** A mean would move at every knob turned.
- Averages: 3 s; a reading counts once ten seconds have passed since the start or RESET.
- The polarity is said only when the correlation is clear (above 0.5 in magnitude), otherwise `?`.
  The microphones fall in two groups by their sign, and the smaller one is inverted, even when it is microphone 1's own; of two equal groups neither is named, and the window says `OPPOSED` (from the final review).
- A microphone with no signal, or one that clips, says so instead of a number.

**The target.** The level that `multipink` publishes on the hub, Reference plus Trim, when one is sounding.
Without the hub, with none sounding, or with several at different levels, the target is the number set by hand (default −23 dBFS), and the window says which of the two is in use.
GRAPPOLO only reads the hub: it does not register, posts nothing, and works the same without the dylib.
At 96 kHz the total RMS of `multipink` is 0.28 dB above its number (`multipink_ids.h`), inside the tolerance.

**The sound level.** An optional number, the dB(C) read on the meter beside the cluster.
With it the window says what 0 dBFS stands for: with 90 dB(C) at −23 dBFS, `0 dBFS = 113 dB(C)`, the loudest peak the chain takes.

## The window

```
GRAPPOLO
MICROPHONES [ 4 | 8 ]    TARGET [ hub | manual ]  -23.0 dBFS    METER [ 90.0 ] dB(C)

    1       2      3      4      5      6      7      8
 -23.1    +0.4   -0.1    0.0   -1.2   +0.1    0.0   -0.2
   ●        ▼      ●      ●      ▲      ●      ●      ●
            +      +      +      +      -      +      +
                                     INVERTED

 [ RESET ]  [ SAVE TABLE ]        target: multipink#1    0 dBFS = 113 dB(C)
```

The sign is that of the difference: +0.4 means the microphone reads high, so ▼, turn it down.
It follows `doc/style/ui-style.md`; the exact layout is left to the builder, and Giuseppe approves it from a rendering.

## The file

SAVE TABLE writes a text file in a folder of its own, `/Volumes/Aleph/grappolo`, apart from `strx`'s tables, which describe the STONE and not the microphones (Giuseppe).
The folder is created when the volume is mounted and it is missing; with the volume not mounted, the window says so and nothing is written.
The file carries the date, the sample rate, the target and its origin, the dB(C), and for each microphone the level, the difference and the polarity.
It is the proof, beside a measurement, that the microphones were matched.

## Approaches

1. **Inside `strx`**, with a MATCH gesture that stores corrections: refused, since the gains are turned on the preamplifier and the matching is also needed live, where `strx` is not.
2. **A plugin of its own**: chosen by Giuseppe.
3. **On the meters of TotalMix**, as today: it works, and stays the way out if the plugin is not at hand; it does not say the differences, nor the polarity.

## Constraints

- The suite's conventions: hand-written C++, the Faust specification first (`seam.analyzers.lib`: band level differences and the sign of the correlation, beside `correlation`), `SingleComponentEffect`, `FixedEditor`, the uidesc lint, append-only state.
- Four or eight channels in and out, chosen in the window and never guessed from the width of the track.
- State: the number of microphones, hub or manual, the manual target, the dB(C).
- Nothing on the audio thread locks, allocates or touches the disk or the hub.
- The registry, the README and the counts of plugins go from twenty-four to twenty-five.

## Tests

SDK-free, on synthetic signals, at 48 and 96 kHz:

- the same pink signal at known gains: the differences are found within 0.05 dB;
- one channel inverted, then microphone 1 inverted: each is named;
- independent noise on every channel: the polarity reads `?`;
- low-frequency rumble added to one channel does not move its difference by more than 0.1 dB;
- microphone 1 at the target: green; 1 dB away: not;
- silence and clipping are said;
- the target: one `multipink`, none, two at different levels, no dylib.

In the room: the eight OM1 in a cluster, matched with GRAPPOLO, then read on TotalMix; and one cable inverted on purpose.

## Left for later

- A warning when a microphone differs from the others only in the lows or only in the highs: not to correct it, but to know it is faulty.
- An acoustic calibrator, for the absolute scale in the anechoic room (Giuseppe's purchase list): the adapter for the OM1's diameter is to be checked first.
