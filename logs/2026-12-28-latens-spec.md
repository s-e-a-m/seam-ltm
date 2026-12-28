# 2026-12-28 — LATENS: proposal of a spec

Spec: `docs/superpowers/specs/2026-12-28-latens-design.md`.

Giuseppe asked for a plugin that measures the latency of the system and hands it to the STONE delays through the hub, starting from the control room of the *sidereus lileo* study in `dream-tetrarec`.
The agent read the hub, `addelay` and `ddelay` and wrote the proposal; no code was changed.

Giuseppe's decision: the measured latency is subtracted **before** the next prime is taken, so that the inserted delay is prime and the STONEs can have different primes in transparent amplification.
The agent had proposed the opposite order.
The cost, computed by the agent: the total exceeds the distance by about 6 samples on average, at most 34, up to 30 m.

Still open: the name, what to do when two STONEs get the same prime, the gesture that applies the measure.
