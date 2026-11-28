# The fit and the first exchange, strx → BASTONE — Implementation Plan (plan 4 of the hub)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Close the first exchange of the hub: `strx` proposes a band table that knows the decoder's mode, BASTONE shows it as pending, and on the operator's gesture fits second-order sections into its common or difference block, crossfades them in, and says them on the hub.

**Architecture:** The fit is a deterministic weighted least-squares solver over the 31 ISO 266 bands, written twice with the same algorithm: a standard-library Python reference in `tools/seam_fit.py`, and an SDK-free C++ header `plugins/_common/seam_fit.h` that must agree with it.
The targets (what each block should be, from one table or a W/D pair) and the receiver's rules (which tables may feed which block) live in a second SDK-free header, `plugins/_common/seam_decoder_exchange.h`, so every refusal is unit-tested without the SDK.
`strx` gains a PROPOSE gesture and a `decoder:` line; BASTONE gains the pending list, the gestures, the fit settings and the stored difference data in its state.

**Tech Stack:** C++17, CMake (Xcode generator), doctest, VST3 SDK + VSTGUI, Faust 2.88 (specification and A/B only), Python 3 standard library only (no numpy: the reference must run on a bare `python3`, as `tools/check-uidesc.py`).

**Spec:** `docs/superpowers/specs/2026-11-25-seam-hub-design.md` — *Design 5* (the first exchange, what is measured and which block it feeds, iteration, the fit), *Design 1* (the `band-table` and `sections` payloads, the lifecycle), *Design 6* (the state), *Order of work* step 4, *Verification* (the fit).
Plans 1–3 built the hub, `lessness`, the engine and BASTONE; the hub's map is `plugins/_common/hub/README.md`; BASTONE's is `plugins/bastone/doc/README.md`.

## Decisions taken with Giuseppe (2026-11-28)

- **`strx` writes the decoder's state into every saved table** (a `decoder:` line), which plan 3 had claimed and not done; Giuseppe's measurement of 2026-11-28 found it.
- **`strx` restarts its band averages when the decoder it attaches changes state**, so a table saved after a mode switch does not carry the previous mode in its low bands (τ = 50/B, about 11 s at 20 Hz) while `settled` reads 1.00 ("assolutamente sì").
- **The window keeps the cell grid** of 2026-11-28 (600 px wide, cells of 20 px on rows of 24, label left and control right, frequencies as number boxes); the calibration keeps its eight rows, which this plan fills.

## Decisions taken by the agent (the spec leaves them to the builder)

- **Section response**: each type's analog prototype (as `fi.svf`, A = 10^(g/40)) evaluated at Ω = tan(πf/fs)/tan(πf_c/fs), which is the exact magnitude of the TPT SVF (bilinear, prewarped at f_c); fitting at the decoder's sample rate fits what the decoder plays.
  - peak: (s² + s·A/Q + 1)/(s² + s/(A·Q) + 1)
  - low shelf: A·(s² + s·√A/Q + A)/(A·s² + s·√A/Q + 1)
  - high shelf: A·(A·s² + s·√A/Q + 1)/(s² + s·√A/Q + A)
- **The solver** (identical in Python and C++, in double):
  - parameters per section (log2 f, log2 Q, g); bounds f ∈ [20 Hz, 0.45·fs], Q ∈ [0.3, 10], g ∈ [−18, +18] dB, and Q ≤ 4.318 (one third of an octave) when f is below the room limit;
  - a block's response in dB is the sum of its sections' (cascade), so the Jacobian of the error is built section by section, by central differences with h = 1e-6 in parameter space;
  - Levenberg–Marquardt on the weighted squared error: λ₀ = 1e-3, divided by 10 on an accepted step and multiplied by 10 on a rejected one, parameters clamped to their bounds after each step, at most 60 iterations, stop when an accepted step lowers the error by less than 1e-10 relative or λ exceeds 1e10; the normal equations solved by Gaussian elimination with partial pivoting;
  - growth: start from the empty block; if its weighted RMS error is already under the threshold, the block stays empty; otherwise add one section at a time, trying three candidates, each followed by a joint LM on all sections, and keeping the best: (a) a peak at the weighted band of largest |error| (lowest index on ties), Q 2, gain the error there, clamped; (b) a low shelf at 2·fitLo, Q 0.707, gain the weighted mean error below it; (c) a high shelf at fitHi/2, Q 0.707, gain the weighted mean error above it; a candidate with no weighted band in its range is skipped;
  - stop when the weighted RMS error is at most 1.0 dB (the threshold), when the maximum count is reached (8 common, 4 difference), or when the best candidate lowers the RMS by less than 0.05 dB, in which case it is not added;
  - fewer than 4 weighted bands: no fit, an error.
- **Python/C++ agreement**: same count and the same types in order, fitted response within 0.01 dB at every band, offset and residuals within 0.01 dB.
- **Headroom**: the common block gets a broadband gain, `offsetDb` = −max(0, the highest value of the fitted response on a 1/24-octave grid from 20 Hz to 20 kHz), so its highest gain is 0 dB; the difference block's offset is always 0.
  The gain is part of a calibration set (`sections::Set::gainDb`) and crossfades with it; in Faust it is a gain before the cascade.
- **Common target**: T = C + comp_db, where C is the response of the common sections in force (without their offset: `comp_db` is already normalised to the table's mid-band mean).
  Weight 1 on bands with `settled` ≥ 1, below the table's `bandCount`, and between fitLo and fitHi; 0 elsewhere.
  Accepted tables: test Normal, bypass off, a pink emitter with at least four slots (the D case), measured under the common block in force (`decoder.commonId` equal to the id BASTONE says).
- **Difference target**, from a W table (test W) and a D table: P_dip = (4·P_D − P_W)/3 from `level_db`, the measured ratio R = 10·log10(P_W/P_dip), and R₀ = R − D_meas, the ratio an empty difference block would give (D_meas is the difference block in force when both were measured).
  The block is always fitted whole to T = −R₀.
  Weight: the dipole high-pass's power response x⁸/(1+x⁴)², x = f/cut, on bands valid in both tables, between fitLo and fitHi, and where P_dip > 0.01·P_D; 0 elsewhere.
  Refused: source levels differing by more than 0.05 dB, different `stoneId`s, either table with bypass on, a W table not in test W, a D table not in the D case, the two tables measured under different difference blocks, or under a body or cut other than each other's.
  The operator confirms the position with a second click.
- **Stale difference**: BASTONE stores R₀, the validity of each band, and the body and cut the tables were measured under; when the operator moves the cut or the body, the stored R₀ is moved by the known change of the model, R₀' = R₀ + (bell_new − bell_old) − 10·log10(hp_new/hp_old) (bands where hp_old < 1e-6 lose their weight), the block is marked stale, and REFIT fits it at once without remeasuring.
- **Which decoder a table carries**: the first member, in the hub's order, with an active `decoder` state whose `stoneId` is the table's or 0 (or any, when the table's is 0).
  The same choice drives the restart of the band averages.
- **BASTONE says `decoder` and `sections`, hears `band-table`**; `strx` says `band-table`.
  The pending list shows the three newest band tables BASTONE hears that are `arrived` or `shown`; showing one moves it to `shown` (not by the operator); COMMON, DIFF and IGNORE are gestures (`byOperator` 1), with `detail` "block common" or "block difference".
  A fit posts a `sections` proposal (block, count, residuals, offset, fit limits, room limit, the ids it came from), and BASTONE's `decoder` state carries its id as `commonId` or `differenceId`.
- **The fit runs on the GUI thread** at the gesture; Task 4 measures it, and the Release budget is 250 ms for eight sections.
- **Fit settings are three non-automatable parameters**: Fit Low (20–1000 Hz, default 63), Fit High (1–20 kHz, default 16000), Room Limit (0–1000 Hz, default 200; 0 in the anechoic room), ids 8, 9, 10.
- **BASTONE's state** appends 70 fields after the 178 of plan 3 (Task 7).
  Hub ids are session-scoped and are not stored: after a reload `commonId` and `differenceId` are 0, and only tables measured since then are accepted.

## Global Constraints

- Anti-goals of the spec hold for every task: nothing on the audio thread locks, allocates or touches the disk; a plugin's sound never depends on the hub's dylib; nothing a member hears changes its sound without the operator's gesture.
- No hub ABI change: `SEAM_HUB_VERSION` stays 1; `seam_hub.h` is not edited (`SeamHubBandTable` and `SeamHubSections` already carry every field this plan needs).
- Calibration sections are state only, never VST3 parameters; types are `SeamHubSectionType` (1 peak, 2 low shelf, 3 high shelf).
- Fit limits from the spec: count ≤ 8 common, ≤ 4 difference; Q 0.3–10; gain ±18 dB; below the room limit no section narrower than a third of an octave; defaults fitLo 63 Hz, fitHi 16 kHz, room limit 200 Hz.
- Faust is the specification for DSP: the block gain exists in `seam.st.lib` first, and the C++ matches it within 1e-12 on impulse responses (`tools/faust-bastone-ab.sh`).
- BASTOOGE and `stt.bastooge*` are not modified (plan 6).
- Window: the cell grid of `plugins/bastone/resource/bastone.uidesc` (cells 20 px, rows every 24 px, columns of 270 px at x = 20 and 310), all text `TextLight`, gesture labels ALL CAPS; `tools/check-uidesc.py` with 0 errors and 0 warnings.
- Comments say *why* and cite files; Markdown one sentence per line; English in `seam-ltm` and `faust-libraries`, Italian in `dream-stone`.
- Tests: `build-test` (`ctest --test-dir build-test -C Debug -R <name>`); plugins and validator in `build-hub`; the `build` tree only for Giuseppe's check, with Reaper closed (`pgrep -l REAPER` empty); never `make -C doc publish`.
- Branches: `fit-exchange` in `seam-ltm`, `feat/st-gain` in `faust-libraries`.
- Attribution: every log and commit body says who intervened (Giuseppe, the agent).

## Review Focus

1. **A table measured under another calibration** (the operator applies a fit, then applies an older table): refused with a message, nothing changes — test in Task 5 (`exchange: common table under another calibration is refused`).
2. **A W/D pair taken at different source levels, or a D table that is not decorrelated**: refused before any fit — tests in Task 5 (`exchange: difference pair refusals`).
3. **Too few weighted bands** (narrow limits, an unsettled table, a 44.1 kHz table missing its top bands): no fit, a message, the block unchanged — tests in Task 3 (`fit: fewer than four weighted bands`) and Task 5.
4. **The cut moved after a difference fit**: the block is marked stale and REFIT reproduces what new tables would give under the model — test in Task 5 (`exchange: stale difference follows the model`).
5. **A proposal evicted from the hub's store (64) between showing and applying**: a message, no crash, no change — test in Task 8 (`receiver: evicted proposal`).

---

### Task 1: The block gain, in Faust and in the engine

**Files:**
- Modify: `../faust-libraries/src/seam.st.lib` (branch `feat/st-gain`)
- Modify: `plugins/_common/seam_sections.h`, `plugins/_common/seam_decoder.h`, `tools/bastone-ir-dump.cpp`, `tools/faust-bastone-ab.sh`
- Test: `tests/seam_sections_test.cpp`, `tests/seam_decoder_test.cpp`

**Interfaces:**
- Produces: `sections::Set::gainDb` (double, default 0); `sanitize` clamps it to [−48, +24]; `same()` compares it; `CalBlock` applies 10^(gainDb/20) before the cascade and crossfades it with the set.
  Faust: `stt.gsections(g, lst) = *(ba.db2linear(g)) : sections(lst)`; `stt.bastone(body, fc, test, bypass, dg, diff, cg, common, piece, subon, subhz)`, the two gains before their blocks.

- [ ] **Step 1: Write the failing tests**: `sections: block gain` (a set with no sections and gainDb −6 scales by 10^(−6/20) within 1e-15; `same()` tells two sets apart by gainDb alone); `calibration: gain change crossfades` (a gain step from 0 to −12 dB moves monotonically over 50 ms, no step larger than the fade's own slope plus 1e-12).
- [ ] **Step 2: Run them**: `ctest --test-dir build-test -C Debug -R "seam_sections|seam_decoder"` → FAIL to compile (no `gainDb`).
- [ ] **Step 3: Implement** the gain in `Set`, `sanitize`, `same`, `CalBlock`; the Faust `gsections` and the new `bastone` signature on `feat/st-gain`; `bastone-ir-dump` and the A/B script pass `dg = 0`, `cg = -6.0` in the `full` case and 0 in `empty`.
- [ ] **Step 4: Run** the two tests → PASS; then `bash tools/faust-bastone-ab.sh` → every case PASS, worst ≤ 1e-12.
- [ ] **Step 5: Commit** both repositories (`feat(stt): a gain before each calibration block`; `engine: a broadband gain in a calibration set`).

### Task 2: The section response, in Python and C++

**Files:**
- Create: `tools/seam_fit.py` (response part), `tools/test_seam_fit.py`, `plugins/_common/seam_fit.h` (response part), `tests/seam_fit_test.cpp`
- Modify: `tests/CMakeLists.txt` (the C++ test and a ctest `seam_fit_py_test` running `python3 tools/test_seam_fit.py`, as `uidesc_lint_selftest`)

**Interfaces:**
- Produces (C++, namespace `Seam::fit`): `struct Section { int type; double hz, q, gainDb; }` (types as `SeamHubSectionType`); `double sectionDb(const Section&, double f, double fs)`; `double blockDb(const Section* s, int n, double f, double fs)` (the sum).
  Python: `section_db(type, hz, q, gain_db, f, fs)`, `block_db(sections, f, fs)` with sections as `(type, hz, q, gain_db)` tuples.

- [ ] **Step 1: Failing tests**: C++ `fit: section response is the SVF's` — for each type, at 48 and 96 kHz, f_c ∈ {63, 1000, 16000}, Q ∈ {0.5, 2, 8}, g ∈ {−12, +6}, the magnitude of `Svf` (`seam_svf.h`) measured with a 2-second sine at f ∈ {40, 250, 2000, 12000} Hz (amplitude over the last second) equals `sectionDb` within 0.01 dB; Python `test_section_db_values` — the same formulas at five pinned points, values printed by the C++ test and copied in, within 1e-9.
- [ ] **Step 2: Run** → FAIL (missing header and module).
- [ ] **Step 3: Implement** the three prototypes of *Decisions* at Ω = tan(πf/fs)/tan(πf_c/fs), in both languages.
- [ ] **Step 4: Run** both → PASS.
- [ ] **Step 5: Commit** (`fit: the section response, Python and C++`).

### Task 3: The solver, Python reference

**Files:**
- Modify: `tools/seam_fit.py`, `tools/test_seam_fit.py`
- Create: `tests/data/fit/` with four tables copied from `/Volumes/Aleph/strx/` (S.T.OOGE mk2g 2026-11-18 `183259` D and `184027` W; S.T.ONE 2026-11-19 `114458` D and `114910` W), each with a first line `# copied from <path> for the fit tests (plan 4)`

**Interfaces:**
- Produces: `fit(hz, target_db, weight, fs, max_count, fit_lo, fit_hi, room_limit) -> FitResult` with `sections` (list of tuples), `offset_db` (0; the caller sets it), `rms_db`, `max_db`, `error` (None or a string); `headroom_db(sections, fs) -> float` (the offset of *Decisions*); `read_strx_table(path) -> dict` (hz, comp_db, level_db, settled lists and `band_count`); `emit_ref(path)` writing `tests/ref/seam_fit_ref.h`.

- [ ] **Step 1: Failing tests** in `tools/test_seam_fit.py`:
  - `test_recovers_one_peak`: target = block_db of [(1, 400, 2.0, −6.0)] at the 31 centres, all weights 1, fs 48000 → one peak, hz within 2 %, Q within 5 %, gain within 0.1 dB.
  - `test_recovers_three_sections`: target from [(2, 120, 0.7, −8), (1, 1500, 2.0, −4), (3, 9000, 0.7, +5)] → rms ≤ 0.2 dB, count ≤ 4.
  - `test_flat_target_stays_empty`: target all 0.3 dB → no sections.
  - `test_room_limit_widens`: a 1/6-octave dip at 100 Hz, room limit 200 → every section below 200 Hz has Q ≤ 4.318; room limit 0 → a section with Q > 4.318 is allowed.
  - `test_bounds_hold`: a +30 dB target band → every gain within ±18, every Q within 0.3–10.
  - `test_fewer_than_four_weighted_bands`: three weights 1, the rest 0 → `error` set, no sections.
  - `test_headroom`: a fitted high shelf of +6 dB → `headroom_db` = −6.0 within 0.05.
  - `test_real_common`: the two D tables as common targets (T = comp_db, weights of *Decisions*, limits 63–16000, room 200, fs 96000) → count ≤ 8, rms ≤ 1.5 dB.
  - `test_real_difference`: the two W/D pairs as difference targets (empty D_meas, cut 160) → count ≤ 4, every weighted band's residual finite.
- [ ] **Step 2: Run** `python3 tools/test_seam_fit.py` → FAIL.
- [ ] **Step 3: Implement** the solver exactly as *Decisions* describes, in the standard library; `emit_ref` writes the inputs (hz, target, weight per case, fs, settings) and the outputs (count, sections, the fitted response per band, rms, max, headroom) of every case above as C arrays.
- [ ] **Step 4: Run** → PASS; run `python3 tools/seam_fit.py --emit-ref tests/ref/seam_fit_ref.h` and keep the file.
- [ ] **Step 5: Commit** (`fit: the Python reference, with its cases`).

### Task 4: The solver in C++, agreeing with the reference

**Files:**
- Modify: `plugins/_common/seam_fit.h`, `tests/seam_fit_test.cpp`

**Interfaces:**
- Produces: `struct Settings { int maxCount; double fitLo, fitHi, roomLimit, thresholdDb = 1.0; }`; `struct Result { int count; Section s[16]; double rmsDb, maxDb; const char* error; }`; `Result solve(const double* hz, const double* targetDb, const double* weight, int n, double fs, const Settings&)`; `double headroomDb(const Section*, int, double fs)`.
  No allocation (fixed arrays of 31 bands and 16 sections), so a later move off the GUI thread costs nothing.

- [ ] **Step 1: Failing test** `fit: C++ agrees with the Python reference`: for every case of `tests/ref/seam_fit_ref.h`, same count and types in order, response within 0.01 dB at every band, rms, max and headroom within 0.01 dB; and `fit: eight sections within budget`: `test_real_common`'s S.T.OOGE case timed, printed, and under 2 s in Debug.
- [ ] **Step 2: Run** `ctest --test-dir build-test -C Debug -R seam_fit` → FAIL.
- [ ] **Step 3: Implement** the same algorithm; on a disagreement, the ledger records which side moved and why (the Python is the reference).
- [ ] **Step 4: Run** → PASS; time the same case in a Release build of the test and record it in the ledger against the 250 ms budget.
- [ ] **Step 5: Commit** (`fit: the C++ solver, agreeing with the reference`).

### Task 5: Targets and the receiver's rules

**Files:**
- Create: `plugins/_common/seam_decoder_exchange.h`, `tests/seam_decoder_exchange_test.cpp`

**Interfaces:**
- Consumes: `fit::solve`, `fit::blockDb`, `st::bodyBell`, `sections::Set`, `SeamHubBandTable`.
- Produces (namespace `Seam::exchange`):
  - `const char* checkCommon(const SeamHubBandTable&, uint64_t commonIdInForce)` → nullptr or the message the window shows;
  - `const char* checkDifference(const SeamHubBandTable& w, const SeamHubBandTable& d, uint32_t stoneW, uint32_t stoneD, uint64_t differenceIdInForce)`;
  - `struct Target { double hz[31], db[31], w[31]; int n; }`;
  - `Target commonTarget(const SeamHubBandTable&, const sections::Set& inForce, double fs, double fitLo, double fitHi)`;
  - `struct DiffData { double r0[31]; uint8_t valid[31]; int body; double cutHz; }` (what the state stores);
  - `DiffData diffData(const SeamHubBandTable& w, const SeamHubBandTable& d, const sections::Set& diffInForce, double fs)`;
  - `DiffData moveDiffData(const DiffData&, int body, double cutHz, double fs)` (the model change of *Decisions*);
  - `Target differenceTarget(const DiffData&, double fitLo, double fitHi)`;
  - `sections::Set toSet(const fit::Result&, double gainDb)`.

- [ ] **Step 1: Failing tests**:
  - `exchange: common table accepted` (Normal, bypass off, pink with 4 slots, commonId equal) and refused for each of: test W, bypass on, 1 slot, a glide emitter, `commonId` 7 against 0 in force (message names the reason).
  - `exchange: common table under another calibration is refused`.
  - `exchange: common target adds the block in force`: a block in force of one peak at 1 kHz +3 dB and a flat `comp_db` → target at 1 kHz = 3.0 within 1e-9.
  - `exchange: difference pair refusals`: levels −23.0 and −22.9; stones 1 and 2; W in test X; D with 1 slot; bypass on in either; differenceIds 3 and 0; cuts 160 and 180 → each refused with its own message.
  - `exchange: difference ratio`: synthetic levels with P_W = P_dip in every band → R₀ = −D_meas; with P_W four times P_dip → R = 6.02 dB within 0.01.
  - `exchange: difference weight follows the high-pass`: weight at the cut = 0.25 within 1e-9, at cut/4 below 1e-4.
  - `exchange: stale difference follows the model`: data at cut 160, body 1, moved to cut 200 → R₀' equals R₀ plus the bell difference minus the high-pass power ratio, at three bands, within 1e-9; bands with hp_old < 1e-6 invalid.
  - `exchange: too few bands`: a common table settled only in three bands → the solve returns the error, `toSet` is not reached.
- [ ] **Step 2: Run** `ctest --test-dir build-test -C Debug -R seam_decoder_exchange` → FAIL.
- [ ] **Step 3: Implement** as *Decisions* states.
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** (`exchange: targets and the receiver's rules`).

### Task 6: strx proposes, writes the decoder line, and restarts on a decoder change

**Files:**
- Create: `plugins/strx/source/strx_proposal.h`, `tests/strx_proposal_test.cpp`
- Modify: `plugins/strx/source/strx_export.h` (`ExportContext::decoder`, the `decoder:` line), `strx_hub_digest.h` (`decoderFor`, `decoderKey`), `strx_hub_watch.h` (a `bandEpoch` atomic), `strx_dsp.h` (`restartBands()`), `strx_processor.{h,cpp}` (says `band-table`; the band epoch), `strx_savebutton.h` (two boxes, SAVE TABLE and PROPOSE), `plugins/strx/doc/README.md`, `tests/strx_export_test.cpp`, `tests/strx_hub_digest_test.cpp`, `tests/strx_dsp_test.cpp`

**Interfaces:**
- Produces: `const SeamHubMember* decoderFor(const SeamHubMember* recs, int n, uint32_t stoneId)`; `uint64_t decoderKey(const SeamHubMember*)` (0 for none; changes with the member, test, bypass, model, cut, commonId, differenceId, pieceOn, subOn, subHz); `std::string decoderLine(const SeamHubMember*)`, e.g. `bastone#1 - test W - cut 160 Hz - bypass off - model 1 - sub on 50 Hz - piece off - common 0 - difference 0`, or `none on the hub`; `SeamHubBandTable makeBandTable(const AnalysisFrame&, double fs, const std::string& source, const SeamHubState* emitter, const SeamHubMember* decoder)`.

- [ ] **Step 1: Failing tests**: `strx: decoder for a table` (first active decoder of the same stone or 0; a decoder of stone 2 skipped for a stone-1 table); `strx: decoder key changes` (each listed field changes it; a pink level change does not); `strx: decoder line` (the exact string above); `strx: export carries the decoder line` (the line sits after `source:`); `strx: band table payload` (bands, `bandCount`, integration, `sourceLevelDb` from the pink state, `emitterKind` pink, `emitterSlots` 4, `hasDecoder` 1 and the decoder copied); `strx: restartBands clears the band averages only` (`secondsObserved()` 0 after it, the spectrum's hold untouched).
- [ ] **Step 2: Run** `ctest --test-dir build-test -C Debug -R strx` → FAIL.
- [ ] **Step 3: Implement**; `HubWatch::poll` bumps `bandEpoch` when `decoderKey` of the decoder for the emitter's stone changes (not on the first poll); `process()` calls `analyzer_.restartBands()` on a new band epoch; PROPOSE writes the file exactly as SAVE, then posts, and its status reads `proposed #<id> · saved <name>`, or the refusal; without the hub it says `NO HUB: saved <name>, not proposed`.
- [ ] **Step 4: Run** → PASS; build `strx` in `build-hub`, validator PASS; lint 0/0.
- [ ] **Step 5: Commit** (`strx: propose, the decoder line, and a restart on a decoder change`).

### Task 7: BASTONE's fit settings and state

**Files:**
- Modify: `plugins/bastone/source/bastone_ids.h` (ids 8 FitLo, 9 FitHi, 10 RoomLimit), `bastone_state.h`, `bastone_processor.{h,cpp}` (parameters, non-automatable), `plugins/_common/seam_decoder_hub.h` (`makeDecoderState` gains `commonId`, `differenceId`), `tests/bastone_state_test.cpp`, `tests/seam_decoder_hub_test.cpp`

**Interfaces:**
- Produces: state fields appended after 177: [178] common gain dB, [179] difference gain dB, [180] fit low Hz, [181] fit high Hz, [182] room limit Hz, [183] difference data valid (0/1), [184] its body, [185] its cut Hz, [186..216] R₀ per band, [217..247] validity per band; `kStateFields == 248`; `ParamBox` gains the three settings; `CalMailbox` carries `gainDb` in each set (Task 1).

- [ ] **Step 1: Failing tests**: `bastone state: round trip of the fit fields`; `bastone state: a plan-3 blob of 178 keeps the new defaults` (63, 16000, 200, gains 0, data invalid); `bastone state: broken fit fields are clamped` (NaN, −5, 1e9 → defaults or bounds; R₀ outside ±60 dB invalidates its band); `decoder state: carries the calibration ids`.
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement**; ranges Fit Low 20–1000 Hz, Fit High 1000–20000 Hz, Room Limit 0–1000 Hz, all log-normalised except Room Limit (linear, so 0 is reachable).
- [ ] **Step 4: Run** → PASS.
- [ ] **Step 5: Commit** (`bastone: fit settings and the difference data in the state`).

### Task 8: BASTONE hears tables, applies them by gesture, says sections

**Files:**
- Create: `plugins/_common/seam_decoder_receiver.h` (SDK-free, testable with a fake hub), `tests/seam_decoder_receiver_test.cpp`
- Modify: `plugins/bastone/source/bastone_processor.{h,cpp}` (registers saying `decoder` and `sections`, hearing `band-table`; owns a `Receiver`; publishes `commonId`/`differenceId`)

**Interfaces:**
- Consumes: Task 5's checks and targets, Task 4's `solve` and `headroomDb`, Task 7's state.
- Produces: `class Receiver` over an interface `HubPort { proposals, lifecycle, transition, post }` (the real one wraps `HubClient`); `struct Row { uint64_t id; int test; bool bypass; int slots; double integrationSec; int64_t postedUnixMs; bool undeclared; }`; `int pending(Row out[3])` (newest three `arrived`/`shown`, marking newly shown ones); `Outcome applyCommon(uint64_t id)`, `Outcome armDifference(uint64_t id)` (first click: finds the partner, returns the confirmation text), `Outcome confirmDifference()`, `Outcome ignore(uint64_t id)`, `Outcome refitDifference()`; `struct Outcome { bool changed; std::string message; }`; `bool differenceStale(int body, double cut) const`.

- [ ] **Step 1: Failing tests** with a fake `HubPort`: `receiver: pending shows three newest and marks them shown`; `receiver: apply common fits, posts sections, transitions applied with detail block common` (the posted payload's block, count, offset, limits and `fromIds`); `receiver: ignore transitions by the operator`; `receiver: difference needs a partner and a second click`; `receiver: evicted proposal` (the id is gone from `proposals` → message `band-table #<id> is no longer on the hub`, nothing posted, the set unchanged); `receiver: refit after the cut moved`; `receiver: no hub` (every action answers `HUB UNAVAILABLE`, nothing changes).
- [ ] **Step 2: Run** → FAIL.
- [ ] **Step 3: Implement**; an applied set goes to the audio thread through `CalMailbox` (plan 3), never directly; the stored difference data is written with the set.
- [ ] **Step 4: Run** → PASS; BASTONE in `build-hub`, validator PASS with the hub and with `SEAM_HUB_PATH` missing.
- [ ] **Step 5: Commit** (`bastone: the pending tables, the gestures, and the sections it says`).

### Task 9: BASTONE's window

**Files:**
- Modify: `plugins/bastone/resource/bastone.uidesc`, `plugins/bastone/source/bastone_views.h` (a `ProposalsView` with the rows and their COMMON, DIFF, IGNORE boxes, a status line and REFIT when stale; the calibration view shows each block's gain and `stale`), `bastone_processor.cpp` (the custom view)

**Interfaces:**
- Consumes: Task 8's `Receiver`.

- [ ] **Step 1: Layout**, on the cell grid: SETUP gains three rows (Fit Low Hz, Fit High Hz, Room Limit Hz) under Analyser; a full-width `— PROPOSALS —` zone between PIECE / ROOM · CALIBRATION and the analyser: three rows of `#12 · D · 14:32 · 646 s` (with `· undeclared` when it applies) and three 64 px boxes, then one status row; the calibration view's block rows read `COMMON -3.2 dB` and `DIFF stale` when they apply.
- [ ] **Step 2: Lint and build**: `python3 tools/check-uidesc.py` → 0 errors, 0 warnings; BASTONE in `build-hub`, validator PASS.
- [ ] **Step 3: Commit** (`bastone: the proposals zone and the fit settings in the window`).

### Task 10: Documentation, logs, and Giuseppe's check

**Files:**
- Modify: `plugins/bastone/doc/README.md`, `plugins/strx/doc/README.md`, `plugins/_common/hub/README.md` (who says and hears what), `doc/style/ui-style.md` (PROPOSE, COMMON, DIFF, IGNORE, REFIT in the vocabulary of GUI-thread gestures), `TODO.md`, `logs/2026-11-28-seam-hub-fit-exchange.md` (new), `tools/README.md` (the fit reference)
- In `dream-stone`: `logs/` and `TODO.md`

- [ ] **Step 1: Write** the documents; mark the plan-4 items of `TODO.md` done and add Giuseppe's check: at LEAP on S.T.ONE, D and W measured, proposed, applied, remeasured (spec *Order of work* step 5), with a minute before every save.
- [ ] **Step 2: Verify**: full `ctest --test-dir build-test -C Debug` green; `bash tools/faust-bastone-ab.sh` PASS; `make -C doc test` OK; lint 0/0.
- [ ] **Step 3: Commit**; then the final review, and the `build` tree for Giuseppe with Reaper closed.
