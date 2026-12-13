# seam-host phase 1 — `check`: the routine checks, automated

Date: 2026-12-13.
Roadmap: `2026-12-13-seam-host-roadmap.md` (this is phase 1; architecture C applies).
Builds on: `2026-12-12-seam-host-shot-design.md` (phase 0, `seam-host shot`).

## Intent

After every build Giuseppe checks each plugin by hand in Reaper.
He feeds it plugin sources or audio files, tampers with the routing and switches things off and on, "touching a bit of everything", and watches for three symptoms: a click at the gesture, a residue that stays after the signal stops, and a sound (or a silence) that does not come back as it should.
For generators, nothing may come in.
For parameters, he checks ranges, steps, the numbers shown and clicks on change.

`check` does this systematically, on the shipped binary, for every plugin, and leaves a record.
The undisputed part gates `ctest`; the rest goes into a per-plugin report Giuseppe reads and judges.

## Goals

- A **transition matrix**: every kind of gesture, executed while signal flows, observed through the same three measures.
- **Scenarios as text files** the host executes (approach B, chosen over a fixed C++ matrix): the standard matrix is a set of committed scenario templates expanded per plugin; Giuseppe can write his own without touching C++; phase 2 measurements will be more scenarios in the same format.
- A **gate** of hard invariants, red in `ctest`.
- A **report** per plugin, Markdown plus figures, in a git-ignored folder.
- Everything the core needs is read from the binary, so a third-party plugin goes through the same checks.

## Non-goals

- Phase-2 analyses: sweeps, impulse responses, magnitude/phase/group delay, THD/IMD.
- Instruments that need note events (MIDI); event buses are reported, not driven.
- Editor interaction; `shot` covers the window.
- Windows and Linux.
- Fixing plugins. Findings from the first full run are reported to Giuseppe and handled as separate work.

## Anti-goals (a failure even if it works)

- A flaky gate. A check whose threshold is not understood stays in the report; a gate that is red for reasons nobody can explain would teach everyone to ignore it.
- Writing anywhere except the chosen output directory and the per-run temp directory (the hub stays isolated exactly as `shot` does it).
- Any dependency in the core on SEAM-only facts (`libseamhub`, `.uidesc`, `doc/plugins.toml`, parameter names).
- Re-implementing in C++ the readings that belong to Python (architecture C).

## What the code already gives us (survey, 2026-12-13)

- All 24 plugins have exactly one audio input bus and one audio output bus; arrangements are mono, stereo, quad and first-order Ambisonic; `hilbert` is mono in, stereo (I/Q) out.
- Four plugins declare the subcategory `Fx|Generator`: `ltburst`, `ltglide`, `multipink`, `lmo`. None reads its input in source today.
- Side effects: `strx` writes a file only from its editor's save button; `lessness` reads `HOME` only to display a path; hub members register on `setActive`, which `shot` already isolates per run (`isolateHubSheets()` in `tools/seam-host/source/main.mm`).
- `host_core` (`tools/seam-host/source/host_core.{h,mm}`) loads, connects and activates a plugin at 48 kHz / 512 but never processes.
- Seven plugins have a parameter titled `Power`; six default it to off (`alogos`, `choir`, `delrm`, `dslar`, `lmo`, `stunedrev`), only `multipink` defaults to on.
  No SEAM plugin flags a parameter `kIsBypass`; `bastone` and `bastooge` have their own Bypass toggle, deliberately not `kIsBypass`, because it keeps the decode matrix.
- `ltglide` sounds only while `ProcessContext` says the transport is playing; with no context at all it stays silent by design.
- Only `alogos` declares a tail (`kInfiniteTail`); every other plugin returns 0, delays and reverbs included.
- `multipink` seeds each instance from its 64-slot pool: instances alive at the same time get different noise, instances created one after another reuse slot 0 and are identical.
- Third-party plugins installed on this machine for acceptance: MeldaProduction free bundle, e.g. `MUtility` (effect) and `MNoiseGenerator` (generator), under `/Library/Audio/Plug-Ins/VST3/MeldaProduction/Tools/`.

## Design

### The transition matrix

Gestures:

1. Signal starts and stops (source on/off); transport play and stop.
2. Input or output bus deactivated and reactivated (`activateBus`).
3. Plugin deactivated and reactivated (`setActive`), processing stopped and restarted (`setProcessing`).
4. Bypass, through the parameter flagged `kIsBypass` when the plugin has one (none of ours does; this is for third-party plugins).
   SEAM layer: POWER, found by its title `Power`. POWER is not a bypass: off means silence (`doc/style/ui-style.md`, "on means sounding"), so the expected output while off is silence, then Return.
   The Bypass toggles of `bastone` and `bastooge` are ordinary parameters and are exercised by gesture 6.
5. Sample-rate change: deactivate, `setupProcessing` at the new rate, reactivate.
6. Parameter moves: a step (for clicks) and a walk across the whole range.

Observations, for every gesture:

- **Click**: how abrupt the output is at the gesture compared with the signal around it.
- **Residue**: after the signal stops, the output must fall silent within the tail the plugin declares (`getTailSamples`); anything beyond is residue.
- **Return**: after the gesture is undone, the output must come back to what it would have been. What "back" means depends on whether the gesture clears the plugin's memory:
  - **Clearing gestures** (deactivate/reactivate, sample-rate change): the plugin starts over, so from the moment it restarts its output must equal a freshly created instance fed the same signal from that point, sample for sample (latency-aligned using `getLatencySamples`).
    This is exact and gates.
  - **Preserving gestures** (bus off/on, processing stop/start, transport, POWER, parameter step and back): delay lines and filter memory stay full, so no fresh instance can match.
    The output is compared with the reference run (below); the measure is how long the difference takes to fall below −120 dBFS, and whether it ever does.
    This is the "sound that does not come back" symptom, and it is report-only in phase 1 until its threshold is understood.

Every run that contains a gesture is paired with a **reference run** without it, same signal, same parameters, fresh instance.
The difference between the two is the effect of the gesture alone; click, residue and preserving-gesture Return are read from it.

### Operating point

A check of a silent plugin proves nothing, so before the matrix the host brings the plugin to a sounding state:

- The core always supplies a `ProcessContext` with a playing transport, a valid continuous sample time and a tempo; play and stop are gestures, not the default.
- SEAM layer: POWER is switched on for the base runs.
- Every other parameter stays at its default.
- If the output is still silent with signal in (or, for a generator, at all), the report says so at the top; for a third-party plugin a scenario can set the parameters that make it sound.

### Instances

Instances run **one after another**, each destroyed before the next is created, so the fresh instance, the reference run and the determinism probe all see the same module-level state (`multipink`'s slot 0, the hub's instance numbering).
A separate **side-by-side probe** keeps two instances alive together on the same signal and only reports whether their outputs differ: for `multipink` a difference is the intended decorrelation, not a fault.

### Determinism probe

Before anything else the host runs two fresh instances, one after the other, on the same signal.
If their outputs differ, the plugin is marked non-deterministic: every sample-exact gate check except NaN/Inf moves to the report, where it is judged on level and spectrum.
With sequential instances none of the 24 is expected to be non-deterministic; the probe exists for third-party plugins.

### The gate

Red in `ctest` when broken:

- Return to the fresh-instance output after every clearing gesture (deterministic plugins).
- A generator (subcategory contains `Generator`) never reads its input: noise in gives output identical to silence in.
- No NaN or Inf in any output.
- State saved (component and controller), loaded into a fresh instance, gives identical output.
- With constant parameters, output does not depend on block size.

Each gate check states its tolerance in the design of its test; the default is exact equality, because the same binary on the same machine is deterministic, and any tolerance has to be argued.

### The report

Everything measured, gate or not: per-gesture click, residue and preserving-gesture Return values, the parameter table (id, title, unit, range, step count, default, the shown string at several values and the value → string → value round-trip), latency, declared tail against measured decay, bus arrangements, determinism, the sample rates and block sizes run.
For each gesture whose click or residue stands out, a figure of the waveform around the gesture (run, reference, difference).

### Residue and declared tail

Residue is read against the measured decay, not only the declared tail: the report gives both, the time for the output to fall below −120 dBFS after the signal stops, and the tail the plugin declares.
Since 23 of the 24 declare 0, every delay and reverb will show a measured decay longer than its declaration.
That mismatch is itself a finding worth reporting (a host may stop processing a plugin whose declared tail is over), not noise to suppress.
For `kInfiniteTail` only the measured decay is reported.

### Scenario format

Plain text, one statement per line, `#` comments, times in seconds; parseable in C++ with no dependency.
A scenario names its signal sources, a timeline of gestures, and what to record.
Templates expand over what the host reads from the binary (each bus, each parameter, each sample rate), so one committed template becomes many concrete runs.
The exact grammar is left to the builder within these rules:

- Readable by Giuseppe without a manual; a line reads like the gesture it describes.
- Unknown statements are an error with the file and line, never ignored.
- The standard matrix lives in committed files under `tools/seam-host/scenarios/`.
- A SEAM-layer statement (e.g. POWER) is skipped with a note when the plugin is not SEAM, not an error.

Sources for phase 1: silence, sine (frequency, level), white noise, pink noise, impulse.
Noise is seeded and reproducible.

### Commands and outputs

- `seam-host check <bundle.vst3> -o <dir> [--scenario <file>]...`: runs the standard matrix (or the given scenarios), writes `<dir>/check.json` (all measurements and the gate verdicts) and WAV excerpts around each gesture.
  Exit code 0 when the gate holds, 4 when it does not; load errors keep code 2.
- A Python script (numpy + matplotlib) reads `<dir>` and writes `<dir>/report.md` with the figures.
- `make -C doc check` runs both for every built plugin into git-ignored `build/check/<plugin>/`, incremental on the bundle as `make shots` is.
- `ctest`: one test per plugin, label `heavy`, gate only (no Python).
  Budget: about 10 s per plugin, a few minutes for the suite.
  The gate runs on a subset: all clearing gestures, the generator and NaN/Inf checks, state and block size, at 48 kHz plus one run at 44.1 and 96 kHz.
  The full matrix (every parameter walk, every sample rate × block size) runs only in `make -C doc check`, for the report.

### SEAM layer

Switched on when the plugin's factory vendor is SEAM.
Phase 1 uses it for POWER and for the hub: while the plugin runs, the report notes what the plugin published to the hub (via the per-run isolated hub), without gating on it.

## Acceptance

- All 24 plugins run through the standard matrix; the gate is green, or every red is a real finding written up for Giuseppe (not a host bug).
- `MUtility` and `MNoiseGenerator` run through the same matrix with the SEAM layer off and produce a report.
- A mutation per gate check, by host-side fault injection (a hidden option that corrupts one output sample, reads the input in a generator's place, alters state on reload, and so on) makes that check red.
  No broken test plugin: it would be a 25th VST3 target, against the registry count, the uidesc lint and the rule that every plugin ships a GUI.
- The operator's folders are untouched (same verification as phase 0).

## Calls I made (Giuseppe to check)

- Reports go to `build/check/`, not `docs/`: they are working material; what reaches the documentation is phase 3's business.
- POWER and the hub are SEAM-layer; the core knows only the VST3 bypass flag.
- MIDI-driven instruments are out of phase 1.
- Findings in our plugins are reported, not fixed, inside this project.
- Return is exact (gate) only for gestures that clear memory; for the others it is a convergence measure in the report (builder check, 2026-12-13).
- The core always plays the transport; the SEAM layer switches POWER on; instances run one after another, plus a side-by-side probe.
- The SEAM layer may find POWER by its title; the core never uses names.
- The `ctest` budget and the gate subset above.
- Residue against measured decay, with the declared tail reported beside it.
- Mutations by host-side fault injection, not a broken plugin.

## Left to the builder

- The scenario grammar, within the rules above.
- The click measure's exact definition (computed in Python from the run/reference difference); it is report-only in phase 1.
- The JSON layout of `check.json`, documented next to the code.
- How an inactive bus is presented in `ProcessData`, following the VST3 SDK's hosting rules.

## Amended during implementation (2026-12-13)

Recorded in the plan's ledger and the session log; listed here so the design reads true.

- The command takes `--scenarios <dir>` (a directory of `.scn` files), not repeated `--scenario <file>`.
- Bus gestures restart the plugin: VST3 lets a host call `activateBus` only while the plugin is inactive. They are clearing, not preserving; the bus scenarios stay report-only.
- `state-roundtrip` compares bytes (save, load, save) and controller values within 1e-6, not the output of a loaded instance against one set through parameter changes: smoothing would make that comparison flaky.
- The fresh instance of `fresh-return` is restored from the running instance's state at the restart and placed at its transport position, as a DAW reopening a project would.
- `finite` is judged on every output of the check, not only in scenarios that ask for it.
- Excerpts span 0.1 s before a gesture to 0.5 s after (2 s after `signal off`).
