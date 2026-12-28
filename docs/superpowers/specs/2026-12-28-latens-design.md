# LATENS — measuring the latency of each path to a STONE, and handing it to the delays

Status: proposal, not yet a plan.
`LATENS` is a working name.
Scope of the first step: the measuring plugin and its line on the hub's sheet.
Scope of the second step: ADDELAY and DDELAY use the measure.
Written by the agent on Giuseppe's request; what Giuseppe decided is marked as his.

## Intent

In transparent amplification each STONE is delayed by its distance, and the system that feeds it already has a latency of its own: converters, buffers, amplifier DSP.
Today `addelay` and `ddelay` know the distance and ignore the system, so the sound arrives later than the distance asks.
LATENS measures the real latency of each path, in place, and puts it on the hub, where the delays can take it into account (Giuseppe: the latency should be computed and managed where the hub is).

The first use is the control room of the *sidereus lileo* study in `dream-tetrarec`: two Fireface 800, two RME ADAT converters, an Audient ASP 880, an SSL BiG SiX and a Thomann Quadro 500.
The measures also feed that study's report.

## Goals

- Measure one path's latency automatically, to the sample, with its spread.
- Say which path it is: the STONE, the mode, a label for the chain.
- Post the measure on the hub, so that it is in the session sheet and other plugins can hear it.
- Let ADDELAY and DDELAY subtract it, each delay staying a prime number of samples.

## Non-goals and anti-goals

- No choice of buffer size, no driver control, no reading of the device's name.
- Anti-goal: a delay must never change by itself while sound is running. The hub's rule stands: a proposal is applied only by the operator (`byOperator = 1`).
- Anti-goal: an uncertain measure must never look like a good one.

## Measuring

One instance measures one path.
Stereo in, stereo out; the operator declares the STONE and a short label for the chain.

**Probe.** A short band-limited sweep, found again by cross-correlation (`_common/seam_fft.h`).
It resists room noise better than a single click.
The latency is the **first** arrival above a threshold relative to the strongest one, not the strongest: a reflection can be louder than the direct sound.

**Two modes.**

| Mode | What goes in | What it measures |
|---|---|---|
| Round trip | the probe leaves the Mac and returns on input 1 | DA, both buffers, amplifier, air, AD |
| Difference | input 1 is the reference, input 2 the end of the chain | only what lies between the two inputs |

The round trip contains the same stages as live sound going from a microphone, through the Mac, to a loudspeaker.
The difference mode serves the all-analog chain and the comparison between the Fireface's outputs and those of the ADAT converter; the two inputs must belong to the same converter.

**Repetitions.** Eight.
The result is the median, with the spread and the polarity.
The measure is refused, with a message, when the spread is above one sample, when the peak does not stand out from the noise, or when an input clips.

**Air.** The operator gives the distance from microphone to cone and the temperature; the time of flight is subtracted.
With a cable the distance is 0.

**Validity.** A measure holds for one sample rate and one block size.
If either changes, it is shown as expired.
A change of device or of the driver's buffer may not reach the plugin: the operator measures again.
The same goes for an aggregate device after a restart.

**Host.** LATENS reports 0 samples through `getLatencySamples`: a declared latency would make the host delay the other tracks to compensate.
The probe is sent only by a gesture, at a level the operator sets, and stops at bypass.
The audio thread only plays the probe and records into preallocated memory; the correlation runs elsewhere.

## On the hub

A new proposal type, `kSeamHubLatency = 18` (`latency` in the sheet), with its own arm in the payload union:

- mode, samples, milliseconds, spread, polarity, repetitions;
- sample rate, block size;
- distance and temperature used for the air;
- the label of the chain.

The STONE is the proposal's `stoneId`, so the hub's existing rule already sends each measure to the right receivers.
The arm fits in `raw`, so `SEAM_HUB_VERSION` stays 1.
What changes: `seam_hub.h` (type, arm, pinned size), the type's name and the rows in `seam_hub.cpp` and `seam_hub_sheet.h`, `tools/hub-sheet.py`, the hub's README.
LATENS needs the rebuilt dylib for its rows to be written.

## In ADDELAY and DDELAY (second step)

Neither is on the hub today.
Each registers, declares its STONE, hears `latency`, shows the pending measure and applies it by a gesture.
The applied value is saved in the plugin's state, because the hub's store ends with the session.
A state saved before this change loads with latency 0 and sounds as it did.

**The subtraction comes before the prime** (Giuseppe, 2026-12-28):

```
target    = round(distance * fs / c)          samples asked by the distance
remainder = target - latency                  what is left for the plugin to add
inserted  = nextPrime(remainder)              the delay actually inserted
total     = latency + inserted
```

The delay that the plugin inserts is the one that must be prime: only so can the STONEs have different primes in transparent amplification.
Taking the prime first and subtracting afterwards would leave in the line a number that is in general not prime.

What follows from this order:

- The total is no longer exactly the distance: it exceeds it by the step to the next prime.
  Up to 30 m, with c = 343 m/s, that step is about 6 samples on average and at most 34, at 48 and at 96 kHz: 0.71 ms and 0.35 ms at worst.
  The window shows target, latency, inserted and total, so the excess is visible.
- With latency 0 the result is the present one, sample for sample.
- As today, a remainder of 0 or 1 is inserted as it is.
- A negative remainder means that the system is already late: the plugin inserts 0 and shows by how much, in milliseconds and in metres.
- Two STONEs with close remainders can get the same prime.
  The rule does not prevent it by itself; the plugins publish their inserted delay, so a repeated prime can be shown.
  Whether to only show it or to move one STONE to the next free prime is Giuseppe's decision.

Example, 96 kHz, 5 m, latency 391 samples (4.07 ms): target 1399, remainder 1008, inserted 1009, total 1400.

**Before this step: the speed of sound (#15).**
`addelay` and `ddelay` use 331.4 m/s.
At 3.4 m the difference from 343 m/s is 0.35 ms, as large as the errors this work removes.

## Tests

SDK-free, on synthetic signals:

- a known delay is found to the sample, at 48 and 96 kHz;
- noise added: still found, or refused, never wrong in silence;
- a reflection louder than the direct sound: the first arrival is reported;
- inverted polarity: same latency, polarity reported;
- no signal, clipped signal, unstable delay: refused;
- `inserted` is prime for every remainder from 2 up; latency 0 gives the present delay; the example above; a negative remainder inserts 0;
- the hub: a posted `latency` reaches only receivers of its STONE, and its sheet lines pass `tools/hub-sheet.py --check`.

In the room, before anything else: a cable from output to input, then the same with a known delay added.
The measure must grow by exactly that delay.

## Order of work

1. LATENS and the `latency` proposal: enough to take the measures and read them from the sheet.
2. The speed of sound (#15).
3. The hub in ADDELAY and DDELAY, with the subtraction above.

## Open questions, for Giuseppe

- The name.
- A repeated prime: show it, or move to the next free one?
- Applying by a gesture, as proposed here from the hub's rule: confirmed?
