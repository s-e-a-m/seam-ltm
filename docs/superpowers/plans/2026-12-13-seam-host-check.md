# seam-host `check` Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** `seam-host check <bundle>` runs a text-scenario transition matrix on the shipped binary, gates the undisputed invariants in `ctest`, and leaves a per-plugin report (`make -C doc check`).

**Architecture:** Host core splits into a module loaded once and instances created from it; an engine renders scenario timelines through `IAudioProcessor::process` with a playing `ProcessContext`, splitting blocks at gestures; the host judges five gate checks and writes `check.json` plus WAV excerpts; a Python script (numpy + matplotlib) reads them into `report.md`.

**Tech Stack:** C++17 / Objective-C++ on macOS, VST3 SDK hosting (`sdk_hosting`, `PlugProvider`), doctest for SDK-free units, Python unittest (stdlib) for the CLI, numpy + matplotlib in `.venv` for the report.

**Spec:** `docs/superpowers/specs/2026-12-13-seam-host-check-design.md` (roadmap: `docs/superpowers/specs/2026-12-13-seam-host-roadmap.md`).

## Global Constraints

- Code, comments, commits and docs in English; Giuseppe talks in Italian.
- Build: `cmake --build build --config Release --target <t>`; the build tree is `build/` (Xcode generator), SDK passed as `-DSEAM_VST3SDK_DIR=/Users/giuseppe/Documents/github/seam/sdk/vst3sdk` if reconfiguring. Never configure a throwaway tree that builds plugins (it hijacks the VST3 symlinks).
- Host core depends only on the VST3 SDK and system frameworks. No SEAM-only fact (hub, `.uidesc`, registry, parameter titles) in the core; SEAM facts live in `seam_layer.{h,mm}` only, switched on when the factory vendor is `SEAM`.
- Writes only to the `-o` directory and the per-run `$TMPDIR/seam-host.XXXXXX` (hub isolation via the existing `isolateHubSheets()`).
- Exit codes: 0 ok / gate holds, 1 usage, 2 load error, 3 editor error (shot), 4 gate broken.
- Gate comparisons are exact (bit-for-bit float equality) unless the plan names a tolerance.
- Instances of the same plugin run one after another (each destroyed before the next) except in the side-by-side probe.
- The doc generator and `tools/` stay standard-library only, except `tools/seam-check-report.py`, which needs numpy + matplotlib from `.venv` (`requirements.txt`).
- Python tests are stdlib `unittest`; the report test runs only when `.venv/bin/python` imports numpy and matplotlib.
- Verify each test by mutation where the plan says so: break the code, watch it go RED.

## Review Focus

1. A gesture at a time that is not a block boundary: the engine must split the block there, and parameter steps must land at the exact sample offset — a test pins a step at t = 1.0 s with a 512 block (48000 is not a multiple of 512).
2. A plugin whose single output bus is deactivated: the engine must keep processing with the SDK's rules for inactive buses and not crash or read freed buffers — `bus-out` on `sdmx` runs in the CLI test.
3. A plugin with zero parameters (`sdmx`): `param *` scenarios expand to nothing and say so in `notes`, they do not fail — pinned in Task 4.
4. Hub isolation under `check`: every instance registers on `setActive`; the operator's sheet folder must stay untouched — the existing hub test pattern is repeated for `check` in Task 3.
5. A third-party plugin that is silent at defaults or refuses an arrangement: `check` reports it at the top of `notes` and still exits 0 if no gate check could run — exercised by the Melda acceptance run in Task 5.

---

### Task 1: Module and instance — the host core learns to process

**Files:**
- Modify: `tools/seam-host/source/host_core.h`, `tools/seam-host/source/host_core.mm`
- Modify: `tools/seam-host/source/shot.mm`, `tools/seam-host/source/main.mm` (use the new types)
- Modify: `tools/seam-host/CMakeLists.txt` (static library `seam_host_core` linked by `seam-host` and the test)
- Create: `tests/seam_host_core_test.cpp`
- Modify: `tests/CMakeLists.txt` (register under the existing `if(APPLE AND SEAM_BUILD_PLUGINS AND TARGET seam-host)` block)

**Interfaces:**
- Produces:
  - `class PluginModule { static std::shared_ptr<PluginModule> load(const std::string& bundle, std::string& error); const std::string& name() const; const std::string& vendor() const; const std::string& subCategories() const; bool isGenerator() const; std::unique_ptr<Instance> create(std::string& error); }` — loads the `.vst3` once; `isGenerator()` is `subCategories()` containing `Generator`.
  - `class Instance` (all members return `bool` success unless stated):
    - `IEditController* controller() const`
    - `struct BusInfo { std::string name; int channels; SpeakerArrangement arr; }; std::vector<BusInfo> inputs() const, outputs() const`
    - `struct ParamInfo { ParamID id; std::string title, units; int32 stepCount; double defaultNorm; int32 flags; }; std::vector<ParamInfo> params() const`
    - `bool setup(double rate, int32 maxBlock)` (setupProcessing; leaves the instance inactive), `bool setActive(bool)`, `bool setProcessing(bool)`, `bool activateBus(bool input, int index, bool on)`
    - `void setTransport(bool playing)`; the engine-facing `bool process(const float* const* in, float* const* out, int32 frames, const std::vector<std::pair<ParamID,double>>& changesAtStart)` — builds `ProcessData` with a `ProcessContext` (playing per `setTransport`, `kContTimeValid`, tempo 120, continuous sample time advancing by `frames`) and `ParameterChanges` at offset 0; also mirrors each change to the controller with `setParamNormalized`.
    - `bool getState(std::vector<char>& component, std::vector<char>& controller)`, `bool setState(const std::vector<char>& component, const std::vector<char>& controller)` (component state also passed to `controller->setComponentState`, as a host does).
    - `uint32 latency() const`, `uint32 tail() const`
  - `HostedPlugin` is removed; `shot` takes `Instance&`.
- Consumes: nothing new.

- [ ] **Step 1: Write the failing tests** in `tests/seam_host_core_test.cpp` (doctest; bundle paths from environment variables `SEAM_HOST_SDMX`, `SEAM_HOST_HILBERT`, `SEAM_HOST_LTGLIDE`, set by the `add_test` ENVIRONMENT property; `SEAM_HUB_CONF` pointed at a per-test temp conf as `isolateHubSheets()` does):
  - `"sdmx processes a sine to finite, non-silent stereo"` — setup 48000/512, active, processing, 20 blocks of a 1 kHz sine at −12 dBFS on both inputs → all output samples finite, peak > 0.
  - `"hilbert is mono in, stereo out"` — `inputs()[0].channels == 1`, `outputs()[0].channels == 2`.
  - `"ltglide is silent without transport and sounds with it"` — Power-free generator: 2 s with `setTransport(false)` → peak == 0; fresh instance, `setTransport(true)` → peak > 0.
  - `"ltglide is a generator, sdmx is not"` — `isGenerator()`.
  - `"two instances from one module, one after another, give identical output"` — sdmx, sine in, 10 blocks each, outputs equal sample for sample.
  - `"state round-trips"` — hilbert: set every parameter to normalised 0.37 via `process` changes, `getState`, fresh instance `setState`, same 10 blocks of sine → identical output to the first.
- [ ] **Step 2: Run, expect RED** — `cmake --build build --config Release --target seam_host_core_test` fails to compile (`PluginModule` undefined).
- [ ] **Step 3: Implement** `PluginModule` / `Instance` in `host_core.{h,mm}`. One `HostApplication` per process as today. `getComponent()`/`getController()` wrapped in `owned()`. Factory vendor from `factory.info().vendor()`; subcategories from the class info. Bus arrangements via `IAudioProcessor::getBusArrangement`. Move `shot` and `main` to the new types. Destruction order as today: deactivate, component, controller, provider; the module outlives every instance (`shared_ptr`).
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R "seam_host"` → `seam_host_core_test` and `seam_host_test` pass (shot unchanged in behaviour).
- [ ] **Step 5: Mutation** — make `process` drop the `ProcessContext` (pass null) → the ltglide test goes RED; restore.
- [ ] **Step 6: Commit** — `feat(seam-host): module and instance; the core processes audio`.

### Task 2: Signals, WAV, scenarios — the SDK-free parts

**Files:**
- Create: `tools/seam-host/source/signals.{h,cpp}`, `tools/seam-host/source/wav.{h,cpp}`, `tools/seam-host/source/scenario.{h,cpp}`
- Create: `tests/seam_host_units_test.cpp`; register in `tests/CMakeLists.txt` outside the APPLE/plugins guard (SDK-free, runs everywhere)

**Interfaces:**
- Produces:
  - `struct SignalSpec { enum Kind { Silence, Sine, White, Pink, Impulse } kind; double hz = 0, dbfs = -18; uint32_t seed = 1; };` and `class Signal { Signal(const SignalSpec&, double rate); void render(float* out, int frames); }` — White from `plugins/_common/seam_noise.h`, Pink = that white through `plugins/multipink/source/multipink_pink.h` (SEAM before std before new); Impulse is one sample at the level then zeros; every channel gets the same signal.
  - `bool writeWav(const std::string& path, const std::vector<std::vector<float>>& channels, double rate, std::string& error)` — 32-bit float WAV (format 3), interleaved.
  - Scenario model and parser:
    ```
    struct Gesture { double t; std::string what; std::vector<std::string> args; int line; };
    struct Scenario { std::string name, file; SignalSpec signal; double length = 3.0;
                      std::vector<double> rates{48000}; std::vector<int> blocks{512};
                      std::vector<Gesture> gestures; std::vector<std::string> expects;
                      std::vector<std::string> when; };
    std::optional<Scenario> parseScenario(const std::string& text, const std::string& file, std::string& error);
    ```
  - Grammar (one statement per line, `#` to end of line is a comment, blank lines ignored, `scenario` first):
    - `scenario <name>`
    - `signal silence | sine <hz> <dbfs> | white <dbfs> | pink <dbfs> | impulse <dbfs>` (optional trailing `seed <n>`)
    - `length <seconds>`, `rates <hz>...`, `blocks <n>...`
    - `when generator | when seam | when bypass` (scenario runs only if the plugin has that property)
    - `at <seconds> <gesture>` with gestures: `signal on|off`, `transport play|stop`, `bus in|out <index|*> on|off`, `active on|off`, `processing on|off`, `bypass on|off`, `power on|off`, `param <id|*> <norm|default>`, `param <id|*> walk <from> <to> <seconds>`, `rate <hz>`
    - `expect finite | fresh-return | input-unread | state-roundtrip | block-invariant`
    - Errors carry `file:line: message`; unknown statements, unknown gestures, gestures out of time order, times beyond `length` are errors.
- Consumes: nothing.

- [ ] **Step 1: Write the failing tests** in `tests/seam_host_units_test.cpp`:
  - `"sine at -6 dBFS peaks at 0.5012 within 1e-4"`, `"impulse is one sample then zeros"`, `"white with the same seed repeats, with another seed differs"`, `"pink has more energy below 1 kHz than above 4 kHz"` (one-pole split is enough), `"silence is zeros"`.
  - `"wav header says float, rate and channel count; data round-trips"` — write 2 channels × 100 samples, read back raw bytes: `fmt ` tag 3, rate 48000, channels 2, samples equal.
  - Parser: `"a full scenario parses"` (one of each statement), `"unknown statement is an error with file:line"`, `"gestures must be in time order"`, `"time beyond length is an error"`, `"comments and blank lines are ignored"`, `"param * walk parses with its four arguments"`.
- [ ] **Step 2: Run, expect RED** — build of `seam_host_units_test` fails (headers missing).
- [ ] **Step 3: Implement** the three units. The parser keeps the raw gesture words in `what`/`args`; expansion of `*` belongs to the engine (Task 3).
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R seam_host_units_test`.
- [ ] **Step 5: Commit** — `feat(seam-host): test signals, float WAV writer, scenario parser`.

### Task 3: The engine and `check` — runs, references, the gate

**Files:**
- Create: `tools/seam-host/source/engine.{h,mm}`, `tools/seam-host/source/check.{h,mm}`, `tools/seam-host/source/seam_layer.{h,mm}`
- Modify: `tools/seam-host/source/main.mm` (`check` subcommand; usage lists both commands), `tools/seam-host/CMakeLists.txt`
- Modify: `tools/test_seam_host.py` (new tests; new args `--ltglide` reuses `--hub-member`, add `--multipink`, `--ddelay`, `--scenarios <dir>`)
- Modify: `tests/CMakeLists.txt` (pass the new args)

**Interfaces:**
- Consumes: Task 1 `PluginModule`, `Instance`; Task 2 `Signal`, `writeWav`, `parseScenario`.
- Produces:
  - CLI: `seam-host check <bundle.vst3> -o <dir> [--scenarios <dir>] [--gate]` — default scenarios dir is `tools/seam-host/scenarios` resolved relative to the executable's build tree via a compile definition `SEAM_HOST_SCENARIOS`; `--gate` runs only scenarios that carry `expect` and skips `walk` gestures.
  - Fault injection for mutations, hidden: environment `SEAM_HOST_FAULT=nan|return|input|state|block` corrupts, respectively, one output sample to NaN, one sample after a clearing gesture, mixes the input into a generator's output, one byte of the reloaded component state, one sample when the block size is not 512.
  - `check.json` (documented in `tools/seam-host/README.md` section of `tools/README.md`), with at least: `plugin {name, vendor, subcategories, seam, generator, deterministic, latency, tail, inputs[], outputs[], params[{id,title,units,stepCount,default,flags,shown[{norm,text,roundtrip}]}]}`, `runs[{scenario, expansion, rate, block, gestures[{t, what, kind: "clearing"|"preserving", run, reference}]}]` where `run`/`reference` are WAV file names of excerpts from t − 0.1 s to the next gesture or the end, capped at 2 s, `signal_off` (time, if any), `gate[{check, scenario, expansion, rate, block, pass, detail}]`, `probes{deterministic, side_by_side_differs}`, `notes[]`.
  - SEAM layer (`seam_layer.{h,mm}`): `bool isSeam(const PluginModule&)` (vendor == "SEAM"), `std::optional<ParamID> powerParam(const Instance&)` (title == "Power"), `void collectHubSheets(const std::string& outDir)` (copies `*-seam-sheet.txt` from the per-run hub dir into `<out>/hub/`).
- Engine rules:
  - Operating point before every run: transport playing; SEAM → Power = 1; other parameters at default.
  - Blocks split at every gesture time (sample = round(t × rate)); parameter steps go in as changes at offset 0 of the block starting at that sample; `walk` = one change per block, linear in normalised value.
  - `kind`: `active`, `rate` are clearing; everything else preserving.
  - Every run with gestures is paired with a reference run: same scenario, same expansion, gestures removed.
  - `fresh-return`: at each clearing gesture's restart sample, a fresh instance (same operating point and same parameter values the run has at that moment, at the run's current rate) processes the same signal from that sample; outputs must be equal from there to the end.
  - `input-unread` (generators only; skipped with a note otherwise): run with signal = white −6 dBFS against the same run with silence; outputs equal.
  - `state-roundtrip`: instance A at operating point, every non-bypass parameter set to 0.37, `getState`, destroyed; instance B `setState`; instance C set like A directly; B and C process the scenario's signal; outputs equal.
  - `block-invariant`: the scenario at each `blocks` size, no gestures; outputs equal to the first size.
  - `finite`: no NaN/Inf in any output of the scenario.
  - Determinism probe first (two sequential fresh instances, 2 s pink −18 dBFS or the generator alone): if they differ, every sample-exact check except `finite` is skipped with a note and the plugin is `deterministic: false`.
  - Side-by-side probe: two live instances, same signal, 1 s; reports whether they differ; never gates.
  - Skips, never failures: `when` not met, `bypass` on a plugin without a `kIsBypass` parameter, `power` on a non-SEAM plugin, `param *` with no parameters, `bus * ` index beyond the bus count. Each skip adds one line to `notes`.

- [ ] **Step 1: Write the failing tests** in `tools/test_seam_host.py` (scenarios written into a temp dir by the test, so this task does not depend on Task 4's files):
  - `test_check_sdmx_gate_holds` — scenario with `expect finite`, `expect fresh-return` (`at 1.0 active off`, `at 1.2 active on`), `expect block-invariant` (`blocks 512 64 1 37`) → exit 0, `check.json` `gate` all `pass`.
  - `test_check_splits_blocks_at_gesture` — `at 1.0 param * 1.0` on hilbert; the reference/run excerpts differ first at sample round(0.1 × 48000) of the excerpt (the gesture lands exactly at t = 1.0 s with 512 blocks).
  - `test_check_generator_input_unread` — ltglide, `when generator` + `expect input-unread` → pass; sdmx with the same scenario → skipped with a note.
  - `test_check_bus_out_off_survives` — sdmx, `at 1.0 bus out 0 off`, `at 1.5 bus out 0 on`, `expect finite` → exit 0.
  - `test_check_zero_params_is_a_note` — sdmx, `at 1.0 param * 1.0` → exit 0, `runs` empty for it, a note names the scenario.
  - `test_check_hub_sheets_stay_in_tmpdir` — as the shot hub test: HOME moved, `SEAM_HUB_PATH` set, operator folder absent afterwards, sheets copied to `<out>/hub/`.
  - `test_check_fault_<name>_breaks_the_gate` for each of `nan`, `return`, `input` (ltglide), `state`, `block` → exit 4, the named check `pass: false`.
  - `test_check_unknown_statement_is_usage_error` — exit 1, stderr has `file:line`.
- [ ] **Step 2: Run, expect RED** — `ctest --test-dir build -C Release -R seam_host_test --output-on-failure`: usage error on `check`.
- [ ] **Step 3: Implement** engine, check, seam layer, main as specified above.
- [ ] **Step 4: Run, expect GREEN** — same command; also `seam_host_core_test`, `seam_host_units_test`.
- [ ] **Step 5: Mutation** — disable block splitting (apply gestures at the next block boundary) → `test_check_splits_blocks_at_gesture` RED; restore. Disable `isolateHubSheets` for `check` → the hub test RED (HOME moved, no pollution); restore.
- [ ] **Step 6: Commit** — `feat(seam-host): check runs scenarios, pairs references, judges the gate`.

### Task 4: The standard matrix and the first full run

**Files:**
- Create: `tools/seam-host/scenarios/*.scn`: `signal.scn`, `transport.scn`, `bus-in.scn`, `bus-out.scn`, `active.scn`, `processing.scn`, `rate.scn`, `bypass.scn`, `power.scn`, `param-step.scn`, `param-walk.scn`, `generator.scn`, `state.scn`, `blocks.scn`
- Modify: `tests/CMakeLists.txt` (one `seam_check_<plugin>` test per entry of `SEAM_PLUGINS`, label `heavy`, command `seam-host check <pkg> -o ${CMAKE_BINARY_DIR}/check-gate/<plugin> --gate`)
- Create: `logs/2026-12-13-seam-host-check.md` (session log; the first-run findings section starts here)

**Interfaces:**
- Consumes: Task 3 CLI and grammar.
- Produces: the committed matrix; the gate subset is exactly the files with `expect`: `signal` (finite), `active` (fresh-return), `rate` (fresh-return, `rates 44100 48000 96000`, gesture `rate` to another of them), `generator` (input-unread), `state` (state-roundtrip), `blocks` (block-invariant, `blocks 512 64 1 37 1024`). All others are report-only.
  - `param-step`: `at 1.0 param * 1.0`, `at 2.0 param * default` (step and back); `param-walk`: `at 0.5 param * walk 0 1 2.0`; `power`: `when seam`, `at 1.0 power off`, `at 1.5 power on`; `bypass`: `when bypass`; `signal`: `at 0 signal on`, `at 1.0 signal off`, `length 4` (residue window).

- [ ] **Step 1: Write the failing test** — `test_standard_matrix_parses` in `tools/test_seam_host.py`: `seam-host check <sdmx> -o tmp --scenarios tools/seam-host/scenarios --gate` exits 0 or 4 (never 1), and every `.scn` file name appears in `runs` or `notes`.
- [ ] **Step 2: Run, expect RED** — the directory does not exist.
- [ ] **Step 3: Write** the fourteen scenario files as above, each with a two-line comment on which of Giuseppe's Reaper gestures it stands for.
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R "seam_host"`.
- [ ] **Step 5: First full run** — `ctest --test-dir build -C Release -L heavy -R seam_check_ --output-on-failure > <workspace>/first-run.txt`; time it (budget: about 10 s per plugin). For every red: decide whether it is a host bug (fix it in this task with a test that failed first) or a plugin finding (record in the log under "First run — findings", with the check, the plugin, the detail, and do not fix the plugin). A plugin finding leaves its `seam_check_<plugin>` red in ctest; mark it `WILL_FAIL` only if Giuseppe says so — otherwise list it in the final message.
- [ ] **Step 6: Commit** — `feat(seam-host): the standard check matrix; ctest gate per plugin` and the log.

### Task 5: The report, `make -C doc check`, the documentation, acceptance

**Files:**
- Create: `tools/seam-check-report.py`, `tools/test_seam_check_report.py`
- Modify: `requirements.txt` (add `matplotlib`)
- Modify: `doc/Makefile` (`check` target), `.gitignore` (nothing new: `build/` is ignored — verify)
- Modify: `tests/CMakeLists.txt` (`seam_check_report_test`, only if `${CMAKE_SOURCE_DIR}/.venv/bin/python` imports numpy and matplotlib at configure time)
- Modify: `tools/README.md` (`seam-host check` section: commands, scenario grammar, gate checks, `check.json` layout, report), `README.md` (one line beside `make -C doc shots`, outside the generated block), `logs/2026-12-13-seam-host-check.md`

**Interfaces:**
- Consumes: `check.json` and excerpts from Task 3.
- Produces:
  - `.venv/bin/python tools/seam-check-report.py <dir>` → `<dir>/report.md` + `<dir>/fig/*.png`. Measures, all from the excerpts:
    - click: peak of |run − reference| within 5 ms after the gesture, in dB relative to the reference RMS over the excerpt (−inf when identical);
    - residue: after `signal off`, time until |run| stays below −120 dBFS, beside the declared tail (`kInfiniteTail` printed as "infinite");
    - convergence (preserving gestures): time until |run − reference| stays below −120 dBFS, or "never" within the excerpt.
    - A figure (run, reference, difference) for every gesture whose click exceeds −60 dB or whose convergence is "never".
  - Report layout: title, a "Silent at operating point" warning when every output was silent, gate table, notes, probes, parameter table, per-scenario measures, figures.
  - `make -C doc check`: per built plugin with a bundle, `../build/check/<p>/check.json` from the bundle binary (incremental like `shots`), then `report.md` from `check.json`; `PYTHON ?= ../.venv/bin/python`.

- [ ] **Step 1: Write the failing tests** in `tools/test_seam_check_report.py` with a synthetic directory (a hand-written `check.json` and WAVs written by the test): `test_click_identical_is_minus_inf`, `test_click_step_is_measured` (a 0.5 step in the run only → about −6 dB re a 0.5-RMS reference, within 0.5 dB), `test_convergence_never`, `test_residue_against_declared_tail`, `test_report_has_gate_table_and_silent_warning`.
- [ ] **Step 2: Run, expect RED** — `.venv/bin/pip install -r requirements.txt` then `.venv/bin/python tools/test_seam_check_report.py` → missing script.
- [ ] **Step 3: Implement** the script and the `make` target.
- [ ] **Step 4: Run, expect GREEN** — the report test, then `make -C doc check` for the whole suite; a second `make -C doc check` → "Nothing to be done"; `touch` one bundle binary → only that plugin re-runs.
- [ ] **Step 5: Acceptance on third-party plugins** — `seam-host check "/Library/Audio/Plug-Ins/VST3/MeldaProduction/Tools/MUtility.vst3" -o build/check-third/MUtility` and the same for `MNoiseGenerator.vst3`; then the report. Expected: exit 0 or 4, SEAM layer off (notes say power skipped), a report produced. Record the outcome and anything surprising in the log. Not in ctest (machine-specific).
- [ ] **Step 6: Documentation** — `tools/README.md` section; README line; log sections: need, what was built, first-run findings, what is left open (phase 2 hooks: more signals, measurement scenarios).
- [ ] **Step 7: Full verification and commit** — `ctest --test-dir build -C Release -LE heavy`, `ctest --test-dir build -C Release -L heavy -R seam_check_`, `make -C doc test`; operator's sheet folder unchanged. Commit `feat(doc): make check writes a report per plugin; docs and log`.
