# 2026-12-29 — the suite's roadmap, towards the anechoic room

Roadmap: `docs/superpowers/specs/2026-12-29-suite-roadmap.md`.

Before planning LATENS, Giuseppe asked where it fits in the prospects of the hub and of the suite.
The agent read the TODOs, the issues, the logs and the specs here, and the TODOs and logs of `dream-stone` and `dream-tetrarec`.

Giuseppe's decision: the anechoic room is not settled (the dialogue with its contact person has not happened), so only what can be closed at LEAP is closed now, and the system is left as ready as possible, tetrahedral measurements included.

Consequences, drawn by the agent: `strx` with tetrahedral and cubic inputs comes right after the LEAP session; LATENS and the delays wait.
No code was changed.

From the reading of LATENS's spec, to be settled when it is resumed:

- the delays need a state type on the hub, or they hear the latencies of every STONE;
- only Round trip measures may be subtracted, never Difference ones;
- in Round trip the input must never reach the output;
- the applied value must carry its sample rate and block size, to be shown as expired;
- the threshold of the first arrival must stay above the side lobes of the correlation.
