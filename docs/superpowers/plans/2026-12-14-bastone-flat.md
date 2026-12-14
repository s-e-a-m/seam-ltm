# BASTONE FLAT Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Replace BASTONE's Bypass by FLAT: the corrective blocks out at the same pink-noise level, crossfaded, flagged `kIsBypass`; fix the fit's state fields (#23).

**Architecture:** A pure function computes the two flat gains from the targets (`seam_decoder_flat.h`); the engine (`seam_decoder.h`) runs both paths, glides the gains and crossfades between them; the processor flags the parameter `kIsBypass`; the Faust `stt.bastone` takes `flat, gw, gf` and the A/B passes the engine's gains in.

**Tech Stack:** C++17, VST3 SDK, doctest, Faust (spec only), bash/python A/B.

**Spec:** `docs/superpowers/specs/2026-12-14-bastone-flat-design.md`

## Global Constraints

- BASTONE only; BASTOOGE (`bastooge_dsp.h`, its processor, its tests) is not touched.
- Parameter id `kBypass = 2`, its state slot and the state layout do not change; the hub ABI (`SeamHubDecoder::bypass`) does not change.
- FLAT removes the difference, common (with its broadband gain) and piece/room blocks; keeps body bell, W all-pass, dipole LR4 high-passes, matrix, sub high-pass.
- Gains: pink-noise power on the 1/24-octave grid 20 Hz–20 kHz (below Nyquist), weighted by what reaches the block; computed from targets; glide one-pole 20 ms stepped every 16 samples; switch = linear crossfade 50 ms before the sub high-pass.
- Level tolerance: FLAT vs corrected broadband RMS within 0.5 dB per face, independent pink on the four inputs.
- Never generate plugin DSP with Faust; the Faust is the spec.
- Configure builds with `-DSEAM_VST3SDK_DIR`; test tree is `build`, run `ctest --test-dir build -C Debug`.
- Hub mutations or host checks run with HOME moved (never write the operator's `~/Documents/SEAM/sheets`); the ctest `seam_check_*` targets already do.
- Code, commits, docs in English.

## Review Focus

- A calibration change while FLAT is on: the gains must glide, not step (the level follows the new calibration without a jump).
- Cut automation while FLAT is on: the face gain depends on the cut; it must glide with it.
- Toggling FLAT during a running crossfade: it reverses from where it is, no step.
- Test modes (W/X/Y/Z) with FLAT on: the dipole high-pass stays (the old "DIPOLE WITHOUT HIGH-PASS" case is gone).
- Empty blocks and piece off: the gains are exactly 1.0, so FLAT equals corrected bit for bit (and BASTOOGE with bypass off, mk2g).

---

### Task 1: The fit's state fields default to valid values

**Files:**
- Modify: `plugins/bastone/source/bastone_state.h:67-70` (`FitData`)
- Test: `tests/bastone_state_test.cpp`

**Interfaces:** Produces nothing others consume.

- [ ] **Step 1: Write the failing test** `TEST_CASE("state: a fresh instance's save, load, save is byte-identical")`: write the state of a default `Box` + `FitData{}` + empty sets, read it back with `readState` into fresh objects, write again; compare the two byte streams equal (use the helpers already in the test file for writeState/readState). Also `CHECK(FitData{}.diff.body == 1); CHECK(FitData{}.diff.cutHz == kCutDefault);`.
- [ ] **Step 2: Run** `cmake --build build --config Debug --target bastone_state_test && ctest --test-dir build -C Debug -R bastone_state_test --output-on-failure`. Expected: FAIL (bytes differ / body 0).
- [ ] **Step 3: Implement**: `FitData` gets a default member initialiser so a fresh one has `diff.body = 1` and `diff.cutHz = kCutDefault` (e.g. a static helper returning the initialised `DiffData`), without touching `exchange::DiffData`. `readState`'s `fd = FitData{}` then starts from those values.
- [ ] **Step 4: Run** the same command. Expected: PASS. Then `ctest --test-dir build -C Debug -R seam_check_bastone --output-on-failure`. Expected: `state-roundtrip` passes (the check may still fail elsewhere only if a pre-existing issue shows; record it).
- [ ] **Step 5: Commit** `fix(bastone): a fresh fit state reads back the same (#23)`.

### Task 2: The flat gains

**Files:**
- Create: `plugins/_common/seam_decoder_flat.h`
- Create: `tests/seam_decoder_flat_test.cpp`; register in `tests/CMakeLists.txt` like `seam_decoder_test`.

**Interfaces:**
- Produces: `namespace Seam::decoder::flat { struct Gains { double w = 1.0, f = 1.0; }; Gains gains(const sections::Set& diff, const sections::Set& common, const piece::PieceSection (&piece)[piece::kSections], const st::Bell& bell, double cutHz, double fs); }` — linear amplitude gains.

The computation (fixed by the spec; write it as such):
- grid `f_k = 20 · 2^(k/24)` while `f ≤ 20000` and `f < 0.5 fs`;
- `B(f) = |bell|²` (peak section of `bell.f0, bell.q, bell.gainDb`, same response as `fit::sectionDb`, in power), `L(f) = (u⁴/(1+u⁴))²` with `u = tan(πf/fs)/tan(π·cut/fs)` (two Butterworth high-passes, Q √½), `D(f) = |difference set|²` including `10^(gainDb/10)`, `C(f) = |common set|² · |piece on-sections|²` including the common gain;
- `w² = Σ B·D / Σ B`;
- `f² = Σ (B·D + 3L)·C / Σ (B·w² + 3L)` (a face receives ¼(W + three dipoles) from independent equal-power inputs);
- exactly `w = 1.0` when the difference set is empty with gain 0; exactly `f = 1.0` when, in addition, the common set is empty with gain 0 and no piece section is on (bit-equality of FLAT and corrected with nothing to remove).
- Work in power ratios, not dB, and precompute nothing global (the engine calls it rarely); the function must not allocate.

- [ ] **Step 1: Write the failing tests**:
  - `"flat: nothing to remove is exactly unity"`: empty sets, piece all off → `g.w == 1.0 && g.f == 1.0`.
  - `"flat: a broadband gain is its own flat gain"`: common = 0 sections, gainDb −6 → `f ≈ 10^(−6/20)` within 1e-12; difference gainDb −3 alone → `w ≈ 10^(−3/20)` within 1e-12.
  - `"flat: the difference block's mean is weighted by the bell"`: difference = one peak at the bell's f0 vs one at 5 kHz, same gain/Q → the two `w` differ (the bell weight matters), and both lie between 1 and the peak's linear gain.
  - `"flat: the dipole cut weighs the face mean"`: common = low shelf 65.5 Hz Q 0.7 −15 dB; `f` at cut 100 vs cut 250 differ by more than 0.01 dB.
  - `"flat: piece sections count only when on"`: one piece section with gain −6 off → same `f` as none; on → smaller.
- [ ] **Step 2: Run** `cmake --build build --config Debug --target seam_decoder_flat_test && ctest --test-dir build -C Debug -R seam_decoder_flat_test --output-on-failure`. Expected: FAIL (header missing).
- [ ] **Step 3: Implement** `flat::gains` as specified, with a header comment citing the spec section and explaining the two weights.
- [ ] **Step 4: Run** the same. Expected: PASS.
- [ ] **Step 5: Commit** `feat(decoder): the flat gains, pink-noise power as it reaches the blocks (#23)`.

### Task 3: The engine's FLAT

**Files:**
- Modify: `plugins/_common/seam_decoder.h` (header comment, `setBypass` → also `setFlat` alias not needed: keep `setBypass`/`bypass()` names, document them as FLAT; `process`, `step`, `prepare`, members)
- Test: `tests/seam_decoder_test.cpp`

**Interfaces:**
- Consumes: `flat::gains(...)` (Task 2).
- Produces: `Engine::flatGains() const -> flat::Gains` (the settled targets, for the A/B dump and tests); `Engine::flatMix() const -> double` (0 corrected … 1 flat).

Behaviour:
- Targets: the engine keeps the latest sanitised difference and common sets given to `setCalibration` and reads piece targets from `piece_[0].target(i)`; the bell target is `st::bodyBell(body_, cutTarget_)`. Any setter that changes one of these (setCalibration, setPiece, setCut, setBody) marks the gains dirty; `step()` recomputes `flat::gains` once when dirty and glides `gw_`, `gf_` toward them with `alpha_`, snapping to the target within 1e-9 (relative). `prepare()` computes them and sets the running gains to the targets.
- Per sample: `wPre = wAp(wBell(r0))`; corrected `w = diff(wPre)`; flat `wF = gw_·wPre`; dipoles `df` in both. Two `bamodulex::decode` calls; corrected face `p = piece(common(o))`, flat face `q = gf_·oF`. Mix `m`: `m == 0` → `p`, `m == 1` → `q`, else `(1−m)p + m q`; then `sub_`.
- `m` moves linearly by `1/(0.050·fs)` per sample toward `bypass_ ? 1 : 0`; `prepare()` sets it to the target.
- Analyser matrix tap: W is `m < 0.5 ? w : wF`, dipoles `df`.

- [ ] **Step 1: Rewrite the tests that encode the old Bypass**:
  - `"engine: mk2g with empty blocks is BASTOOGE"`: BASTONE with flat on or off must equal BASTOOGE with bypass **off** (FLAT keeps the bell/all-pass/high-pass, and with nothing to remove the gains are exactly 1).
  - Replace `"engine: bypass removes calibration and piece, not the sub"` by `"engine: FLAT with nothing to remove is the corrected chain"` (empty blocks, piece off, sub on: flat on vs off outputs bit-identical).
- [ ] **Step 2: Add the new tests**:
  - `"engine: FLAT keeps the level on pink noise"`: independent pink noise on the 4 inputs (seeded, ≥ 4 s at 48 kHz, discard the first 0.5 s), cut 160, body S.T.ONE; for each of three calibrations — LEAP-like common (`2,65.5,0.7,-15`; peaks `111,2,-3`, `406,2,-2`, `1516,2,-4`; `3,16000,0.7,18`) with gain `fit::headroomDb` of it, plus difference `1,300,1.5,2` gain −1.5; tilted (common = low shelf 65.5 Hz −15 only, gain 0); LEAP-like plus piece `3150 Hz Q 4 −3 on` — the RMS of each face, flat vs corrected, within 0.5 dB. Use the suite's pink generator (`seam_noise.h`) if it offers independent seeded streams, else the existing LCG through a pink filter from `_common`.
  - `"engine: the toggle crossfades without a click"`: sine 1 kHz at −6 dBFS on W only with the LEAP-like calibration; toggle FLAT on mid-run, then off during the fade; the largest sample-to-sample step of each face never exceeds 1.5 × the largest step of the settled signal on either side.
  - `"engine: FLAT keeps the dipole high-pass"`: 30 Hz sine on X (ACN 3), cut 160, FLAT on, settled: face RMS more than 20 dB below the same sine at 1 kHz.
  - `"engine: a calibration change under FLAT glides the gain"`: FLAT on, settled; set the common block to a −12 dB broadband gain; `flatGains().f` jumps to the target but the per-block change of the output RMS envelope (16-sample blocks) stays under 1 dB.
- [ ] **Step 3: Run** `cmake --build build --config Debug --target seam_decoder_test && ctest --test-dir build -C Debug -R seam_decoder_test --output-on-failure`. Expected: FAIL.
- [ ] **Step 4: Implement** as described; rewrite the header comment's Bypass paragraph (FLAT: what it removes and keeps, the gains, the crossfade) and the chain diagram's `[bypass: dry]` marks.
- [ ] **Step 5: Run** the same. Expected: PASS. Mutation check: set `gf_` to 1 in the flat path → the level test fails; revert.
- [ ] **Step 6: Commit** `feat(decoder): FLAT — the corrections out at the same level, crossfaded (#23)`.

### Task 4: The Faust spec and the A/B

**Files:**
- Modify: `../faust-libraries/src/seam.st.lib` (`stt.bastone`, on a branch `feat/bastone-flat` in faust-libraries)
- Modify: `tools/bastone-ir-dump.cpp`, `tools/faust-bastone-ab.sh`

**Interfaces:**
- Consumes: `Engine::flatGains()` (Task 3).
- Produces: `stt.bastone(body, fc, test, flat, gw, gf, dg, diff, cg, common, piece, subon, subhz)`; `bastone-ir-dump ... gains` prints `gw gf` with `%.17g`.

- [ ] **Step 1: Change the Faust**: `bypass` → `flat`, new `gw, gf` after it; `wp = r0 : bell : ap`; `w = select2(flat != 0, wp : gsections(dg, diff), wp : *(gw))`; dipoles always `bastooge_d(fc)`; `post = _ <: select2(flat != 0, gsections(cg, common) : sections(piece), *(gf)) : sub_hp(subon, subhz)`. Rewrite the doc comment (what FLAT removes/keeps; gw, gf are linear gains chosen by the decoder, see the seam-ltm design; "with body 2, every block empty, both gains 0, flat 0 and the sub off it is bastooge").
- [ ] **Step 2: Change the dump**: argument `<bypass>` becomes `<flat>`; a 10th optional argument `gains` prints `flatGains().w` and `.f` instead of the response.
- [ ] **Step 3: Change the A/B script**: per case, get the gains from `cppir ... gains` and pass `$GW, $GF` after `$B`; rename "bypass" to "flat" in the comment and output.
- [ ] **Step 4: Run** `tools/faust-bastone-ab.sh > /private/tmp/claude-501/s/285635186082/scratchpad/ab.log 2>&1; echo $?; grep -c PASS …; grep FAIL …`. Expected: exit 0, 272 PASS, no FAIL (about ten minutes; run in background).
- [ ] **Step 5: Commit** in faust-libraries `seam.st.lib: stt.bastone flat, gw, gf — the corrections out at the decoder's gains (seam-ltm #23)`; in seam-ltm `tools(bastone): the A/B passes the engine's flat gains (#23)`.

### Task 5: Parameter, window, texts, docs

**Files:**
- Modify: `plugins/bastone/source/bastone_processor.cpp:80-83` (title "Flat", flags `kCanAutomate | kIsBypass`, comment rewritten), `plugins/bastone/source/bastone_ids.h:17` (comment), `plugins/bastone/source/bastone_processor.h` (comments that say bypass), `plugins/bastone/source/bastone_state.h:20` (comment: slot 2 is FLAT, named bypass in the hub)
- Modify: `plugins/bastone/resource/bastone.uidesc:108` (`title="Flat"`), and the uidesc comment lines 31, 38
- Modify: `plugins/_common/seam_decoder_readout.h:76-81` (`FLAT`, no dipole branch), `tests/seam_decoder_hub_test.cpp:57,61`
- Modify: `plugins/_common/seam_decoder_exchange.h:82,102` ("measured with FLAT on"), `tests/seam_decoder_exchange_test.cpp:47,107,109` (`"FLAT"`), `plugins/_common/seam_decoder_receiver.h:85,94` ("· flat")
- Modify: `plugins/bastone/doc/README.md`
- Test: a processor-level check that the parameter has `kIsBypass`: add to the existing bastone processor/state test if one constructs the controller; otherwise rely on `seam_check_bastone` (the host finds the bypass parameter by `kIsBypass` and runs `scenarios/bypass.scn`).

- [ ] **Step 1: Update the readout and exchange tests first** to the new strings; run `ctest --test-dir build -C Debug -R "seam_decoder_hub_test|seam_decoder_exchange_test" --output-on-failure`. Expected: FAIL.
- [ ] **Step 2: Change readout, exchange, receiver strings**; run the same. Expected: PASS.
- [ ] **Step 3: Change the processor parameter, comments, uidesc, README.** Run `python3 tools/check-uidesc.py plugins/bastone/resource/bastone.uidesc` (or the ctest lint target). Expected: OK.
- [ ] **Step 4: Run** `cmake --build build --config Debug` then `ctest --test-dir build -C Debug -R seam_check_bastone --output-on-failure`. Expected: PASS, and its log shows the `bypass` scenario ran (it is skipped for plugins without `kIsBypass`).
- [ ] **Step 5: Run the light suite** `ctest --test-dir build -C Debug -LE heavy -j8`. Expected: 100 % pass (count grows by the new test).
- [ ] **Step 6: Commit** `feat(bastone): FLAT is the host's bypass; window, readout and fit texts (#23)`.

### Task 6: Log

**Files:** Create `logs/2026-12-14-bastone-flat.md`.

- [ ] **Step 1:** Write what changed and why, the measured level differences from the Task 3 test (print them in the test with `MESSAGE` and copy), the A/B result, the deviation from VST3 bypass convention, the acceptance left to Giuseppe (Reaper/Nuendo honour `kIsBypass`), and BASTOOGE as the next step.
- [ ] **Step 2: Commit** `log: BASTONE FLAT (#23)`.
