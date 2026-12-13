# seam-host roadmap — from photograph to analysis host

Date: 2026-12-13.
Status: direction agreed with Giuseppe; each phase gets its own design before it is built.
Continues: `2026-12-12-seam-host-shot-design.md` (phase 0) and issue #6 (test toolkit).

## Why

Every plugin in the suite already travels a path from the Faust block diagram, through the spec, to hand-written C++.
The path stops before the last step: proof, measured on the binary that ships, that the plugin does what the spec says.
Today that proof is manual and partial: Giuseppe loads the plugin in Reaper, toggles inputs and outputs, moves sliders, listens for clicks, and borrows third-party scopes for the rest.
Some measurements are not possible at all, and the ones that are leave no record.

The analysis host closes the path.
For a student the suite then shows the whole chain, Faust diagram → spec → C++ → measurement, for every plugin.
No plugin suite we know of is documented this way, and covering the chain is the pedagogical point.

A second use follows from the same tool: pointed at a plugin we did not write, the host becomes a way to study someone else's process as a black box.

## Where it stands (phase 0, done)

`seam-host shot` loads the real `.vst3`, activates it, opens the editor and writes a 2x PNG; `make -C doc shots` keeps the renders incremental.
The host activates the plugin at 48 kHz / 512 but never calls `process()`: it can look, not listen.
Deferred minors from phase 0 are listed in `logs/2026-12-12-seam-host.md`.

The ad-hoc measurement programs in `tools/` (`bastone-ir-dump.cpp`, `bastooge-ir-dump.cpp`, `pink-ir-dump.cpp`) each recompile one plugin's DSP core to extract a response.
The host generalises them: same measurement, any plugin, on the shipped binary.

## Architecture (approach C)

Work is split by its nature, with a documented file format as the boundary.

- **The host (C++, VST3 SDK)** does everything that needs the live plugin: activation cycles, bus arrangement and bus on/off, parameters, state save and restore, feeding test signals, collecting output.
  It also judges the few invariants that are beyond dispute, so they can gate `ctest` on every build with no dependency beyond the SDK.
  It writes audio as WAV and everything else as JSON.
- **The readings (Python, numpy + matplotlib)** do the analysis: time and frequency responses, spectra, click analysis, the per-plugin report, the figures for the documentation.
  numpy enters only this layer; the documentation generator stays standard-library only, and figures are committed like the short study renders.

Two outputs from the same data:

- **Gate:** a short list of hard invariants, red in `ctest` when broken.
- **Report:** everything else, values, plots and flagged anomalies, read and judged by Giuseppe.
  A check moves from report to gate only once its threshold is understood.

## Constraint from day one: others' plugins

The host's core never depends on anything that only SEAM plugins have.
`libseamhub`, the `.uidesc` files and `doc/plugins.toml` belong to an optional **SEAM layer** that switches on when the plugin is one of ours.
A third-party plugin must go through every phase-1 and phase-2 check that does not need that layer; running one is part of each phase's acceptance.

## Phases

### Phase 1 — `check`: the routine checks, automated

What Giuseppe does by hand in Reaper today, on every plugin after every build.

- Load, activate, deactivate, reactivate; repeated cycles leave no trace in the output.
- Buses: enumerate inputs and outputs, switch them on and off, verify the plugin keeps working.
- Generators: the input bus exists and is never read (noise in, output identical to the silent-input run).
- Parameters: enumerate them; ranges, step counts, defaults; numeric display round-trip (value → string → value).
- Clicks on parameter change: step each parameter during a signal and measure the discontinuity (report first, gate later).
- State: save, reload into a fresh instance, identical output.
- Signal hygiene: no NaN or Inf, silence in gives silence out where the plugin claims it.
- Sample rates 44.1 / 48 / 96 kHz and varied block sizes; output independent of block size.
  The suite's hardest bugs (Haar, UHJ, Di Scipio) were sample-rate dependences; this makes the check repeatable.

### Phase 2 — `measure`: test signals and responses

The two halves named in issue #6.

- Source, in the host: log and linear sweeps, impulse, white and pink noise, multitone, two-tone (IMD), precise sines.
- Readings, in Python: impulse response, magnitude, phase, group delay, THD and IMD, phase difference between outputs (hilbert's quadrature), XY / mid-side views, the same measurement compared across sample rates.
- SEAM layer: while the plugin processes, the host reads the hub's states and proposals directly, since it runs in the same process.

### Phase 3 — the measured chain in the documentation

Each plugin's technical documentation ends with its measurements: Faust diagram → spec → C++ → measured figures and values.
Figures are generated by phase 2, committed, and linked from the registry, so README and site stay generated, never edited by hand.

### Phase 4 — others' plugins

Already a constraint from phase 1; here it becomes a use.
How studies of third-party plugins are written up and where they live is decided when we get here.

## Left open for the phase designs

- Phase 1: the exact list of gate invariants and the click measure.
- Phase 2: the JSON format at the host/readings boundary, and the signal parameters.
- Phase 3: where the measured section lives in each plugin's `doc/` and how the registry points at it.
- Whether and how issue #6 is updated or closed once phase 2 lands.
