# grappolo — microphones matched in a cluster

`grappolo` says how far each of four or eight microphones is from the first, so that their gains can be turned by hand until all of them read the same.
It is a pass-through plugin: the audio leaves bit for bit as it came, nothing is corrected, and no parameter is automatable.
Its design is in `docs/superpowers/specs/2026-12-29-grappolo-design.md`; the mathematics is in `seam.analyzers.lib` (`leveldiff`, `polarity`).

## The method

It is Giuseppe Silvi's, and it is older than the plugin.
The microphones are omnidirectional and are used as pressure probes in the field: all equal, never with a gain "for the instrument".

1. Set all the inputs of the preamplifier alike.
2. Send pink noise from a STONE or another loudspeaker, for instance with `multipink` at −23 dBFS.
3. Put the microphones in a cluster on one stand, as close together as they go, at 1 m from the source.
4. Turn the gain of microphone 1 until its light is green, then the others, following the triangles.
5. Save the table.

In a cluster every microphone receives the same field, so the source and the room almost cancel in the comparison.
Once the microphones are moved to their places the readings describe the field and no longer the gains: match first, then place them.

## What it reads

| Reading | How | Green |
|---|---|---|
| Microphone 1 | broadband RMS in dBFS, against the target | within 0.5 dB, as shown |
| The others | level over microphone 1, 250 Hz – 2 kHz | within 0.2 dB, as shown |
| Polarity | correlation with microphone 1, 250 – 800 Hz | `+` same, `−` inverted, `?` not clear |

- ▼ means the microphone reads high: turn its gain down. ▲ means turn it up.
- Above 2 kHz the few centimetres between the capsules matter; below 250 Hz, the rumble of the room.
- The averages last 3 s, and a reading counts after 10 s.
  A knob turned while reading is followed within about ten seconds; RESET starts the reading again.
  After a large turn press it: a change of 20 dB would otherwise take twice as long.
- The polarity splits the microphones in two groups, and the smaller one is marked INVERTED, even when it is microphone 1.
- `OPPOSED`: the two groups are equal, as with two microphones only; this one is opposite to microphone 1, and which of the two is wrong cannot be known.
- `no channel`: the track has fewer channels than the microphones asked for.
- `no signal`: below −70 dBFS.
- `CLIP`: full scale reached in the last 3 s.
  The reading of all the microphones then starts again, because what clipped would stay in the averages.
- `no ref`: microphone 1 has no usable reading, so there is nothing to compare with.

## The target and the sound level

With Target on `hub`, the target is the level of the `multipink` that is sounding, Reference plus Trim, read on the SEAM hub.
With none sounding, with several at different levels, or without the hub library, the number in `Manual` is used, and the line at the bottom says so.
`grappolo` only reads the hub: it does not register and does not appear in the session sheet.

`Sound level dB(C)` is optional: the number read on a sound level meter held beside the cluster.
With the target at −23 dBFS and 90 dB(C) on the meter, a level in dBFS is a level in the room, and 0 dBFS stands for 113 dB(C): the loudest the chain takes, known before the concert.
It is said only while microphone 1 stands at the target, because only then it is true.

To compare with TotalMix, switch off its `RMS +3 dB` option: with it on, its meters read 3 dB above `multipink` and `grappolo`.

## The table

SAVE TABLE writes `YYYY-MM-DD-HHMMSS-grappolo.txt` in `/Volumes/Aleph/grappolo`: the date, the sample rate, the target and where it came from, the sound level, and for each microphone its level, difference and polarity.
The folder is created if it is missing; with the volume not mounted, or with no audio, nothing is written, and the window says so.

When the audio stops the readings leave the window within a second, and start again when it comes back.
