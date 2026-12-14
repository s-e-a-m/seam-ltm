# lr2xhgr scene rotation Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Yaw/pitch/roll rotate the whole lr2xhgr scene after the sum; divergence becomes 0–180°; old sessions migrate.

**Architecture:** `Seam::lr2xhgr::mix` loses its rotation and only encodes-diverges-sums; the processor and the Pd engine call `rotateYPR(yaw, pitch, roll)` on the sum; an SDK-free `migrateState` converts version-1 states; the Faust spec mirrors the C++.

**Tech Stack:** C++17 (VST3 SDK, SDK-free DSP headers), doctest, Faust (`seam.ambisonics.lib`), Pd external.

**Spec:** `docs/superpowers/specs/2026-12-14-lr2xhgr-scene-rotation-design.md` (issue #21).

## Global Constraints

- Code, comments, commits in English. Hand-written C++; Faust is the spec.
- Build: `cmake --build build --config Release --target <t>`; never configure a throwaway tree that builds plugins.
- State rule: append, never reorder. Version field = the 8th double, value 2.0.
- `faust-libraries` is its own repo with 4 unpushed local commits: work on a branch there, never push.

## Review Focus

1. A version-1 state with divergence exactly 180° (normalized 0.5): stays 180°, not folded — pinned in Task 2.
2. A version-1 state with divergence 360° (normalized 1.0): folds to 0° — pinned in Task 2.
3. A truncated state (fewer than 7 fields): defaults fill the rest, version 1 assumed — pinned in Task 2.
4. Automation already recorded on Divergence: the normalized value now means 180·v; documented in the log, no code can migrate host automation.
5. Pd patches sending divergence > 180: clipped to 180 — pinned in Task 3.

---

### Task 1: The mix without rotation; the processor rotates the scene

**Files:** Modify `plugins/lr2xhgr/source/lr2xhgr_dsp.h`, `plugins/lr2xhgr/source/lr2xhgr_processor.cpp`, `tests/lr2xhgr_dsp_test.cpp`.

**Interfaces — Produces:** `template<class T> void mix(T divergence, T g1, T g2, T g3, const T la[4], const T ra[4], T out[4])` (divergence = half-angle, radians); `template<class T> void mixRotate(T divergence, T yaw, T pitch, T roll, T g1, T g2, T g3, const T la[4], const T ra[4], T out[4])` = `mix` then `rotateYPR(yaw, pitch, roll)` on the sum.

- [ ] **Step 1: Write the failing tests** in `tests/lr2xhgr_dsp_test.cpp`, with the Haar banks on random stereo noise (include `m2xhgr_dsp.h`, `seam_rotation.h`):
  - `"pitch and roll rotate the whole scene"` — for (yaw, pitch, roll) in {(0.3, 0.7, -0.4), (0, 1.2, 0), (0, 0, 2.0)}: `mixRotate(d, y, p, r, …)` equals `rotateYPR(y, p, r)` applied to `mixRotate(d, 0, 0, 0, …)` within 1e-12, 2048 samples, d = 35° half-angle.
  - `"a divergence above 180 is 360 minus it with L and R swapped and a 180 yaw"` — total d in {200, 300, 340}: `mixRotate(d/2, 0,0,0)` on (L, R) equals `mixRotate((360-d)/2, π, 0, 0)` on (R, L) within 1e-12.
  - The two existing cases move to `mix(…)` (no rotation arguments).
- [ ] **Step 2: Run, expect RED** — `cmake --build build --config Release --target lr2xhgr_dsp_test` fails to compile (`mixRotate` undefined); after a temporary `mixRotate` that forwards to today's structure, the scene-rotation case fails. Record which.
- [ ] **Step 3: Implement** `mix` and `mixRotate` in `lr2xhgr_dsp.h`; update its `FAUST REFERENCE` block to the new spec form; the processor calls `mixRotate`.
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R "lr2xhgr"` (the Pd engine test is expected RED until Task 3: it still compares against the old `mix` signature — if it does not compile, Task 3's change to it is pulled forward here; record it).
- [ ] **Step 5: Commit** `feat(lr2xhgr): yaw, pitch and roll rotate the whole scene (#21)`.

### Task 2: Divergence 0–180° and the state migration

**Files:** Create `plugins/lr2xhgr/source/lr2xhgr_state.h`; modify `plugins/lr2xhgr/source/lr2xhgr_processor.cpp`; create `tests/lr2xhgr_state_test.cpp`; register it in `tests/CMakeLists.txt` like `lr2xhgr_dsp_test`.

**Interfaces — Produces:** in `Seam::lr2xhgr`: `constexpr int kStateFields = 8; constexpr double kStateVersion = 2.0;` and `struct Migration { bool crossed = false; }; Migration migrateState(double v[kStateFields], int fieldsRead)` — `fieldsRead < 8` means version 1: divergence `deg = 360·v[0]`; if `deg > 180` then `deg = 360 − deg`, `crossed = true`; `v[0] = deg / 180`; `v[7] = 2`. Version 2 is returned unchanged.

- [ ] **Step 1: Write the failing tests** in `tests/lr2xhgr_state_test.cpp`: `"v1 at 90 degrees loads as 90"` (0.25 → 0.5, not crossed), `"v1 at 300 degrees folds to 60 and says crossed"` (300/360 → 60/180, crossed), `"v1 at exactly 180 stays 180"` (0.5 → 1.0, not crossed), `"v1 at 360 folds to 0"` (1.0 → 0.0, crossed), `"v1 keeps yaw pitch roll and trims"`, `"v2 is unchanged"`, `"a truncated state is version 1 with defaults"` (fieldsRead = 3, the caller's defaults in v[3..6] untouched).
- [ ] **Step 2: Run, expect RED** — header missing.
- [ ] **Step 3: Implement** `lr2xhgr_state.h`; the processor: Divergence `RangeParameter(0.0, 180.0, 90.0)`; `process()` maps `fDivergence = (value * 180.0 / 2.0) * π/180`; `setState` reads 8 doubles with defaults (v[7] default 1.0 meaning "absent"), calls `migrateState(v, n)`, applies; `getState` writes 8 doubles with `kStateVersion` last.
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R "lr2xhgr|seam_check_lr2xhgr|uidesc"`; rebuild the plugin first (`--target lr2xhgr`).
- [ ] **Step 5: Commit** `feat(lr2xhgr): divergence 0–180°, version-2 state with migration (#21)`.

### Task 3: The Pd external follows

**Files:** Modify `pd/lr2xhgr_engine.h`, `tests/pd_lr2xhgr_engine_test.cpp`, `pd/lr2xhgr~-help.pd` and `pd/tests/smoke-lr2xhgr.pd` only if they use divergence > 180.

- [ ] **Step 1: Write the failing test** — in `pd_lr2xhgr_engine_test.cpp`, `"clipping to the VST ranges"` expects divergence 300 → 180; the equivalence test compares against `mixRotate`.
- [ ] **Step 2: Run, expect RED**.
- [ ] **Step 3: Implement** — divergence range `{ "divergence", 0.0, 180.0, 90.0 }`; the engine calls `mixRotate`.
- [ ] **Step 4: Run, expect GREEN** — `ctest --test-dir build -C Release -R "lr2xhgr"`.
- [ ] **Step 5: Commit** `feat(pd): lr2xhgr~ follows the scene rotation and the 0–180° divergence (#21)`.

### Task 4: The Faust spec, the doc, the log

**Files:** `../faust-libraries/src/seam.ambisonics.lib` (branch `feat/lr2xhgr-scene-rotation` there); `plugins/lr2xhgr/doc/lr2xhgr.dsp` and its generated SVG/PDF; `doc/plugins.toml` (Divergence wording, if needed); `logs/2026-12-14-lr2xhgr-scene-rotation.md`.

- [ ] **Step 1:** In `faust-libraries`, `git checkout -b feat/lr2xhgr-scene-rotation`; `lr2xhgr(divergence, g1, g2, g3)` as in the design; comment says rotation is applied after with `rotateYPR`.
- [ ] **Step 2:** `lr2xhgr.dsp`: slider `[00]DIVERGENCE` 90, 0, 180; `process = sam.lr2xhgr(divergence, g1, g2, g3) : sam.rotateYPR(yaw, pitch, roll);` (keep the doc's existing trim handling). Verify `faust -I ../faust-libraries/src plugins/lr2xhgr/doc/lr2xhgr.dsp -o /dev/null` compiles (expect RED before Step 1's change, GREEN after).
- [ ] **Step 3:** `tools/gen-faust-doc.sh lr2xhgr`; if the toolchain refuses (known `-mdoc` asserts), keep the old PDF, regenerate the SVGs only, and note it in the log.
- [ ] **Step 4:** Registry wording check; `make -C doc doc` and `make -C doc test` if the registry changed.
- [ ] **Step 5:** Log: the need, the decisions, the spike result (exact 1e-16 / pitch-180 fails), the migration and what it cannot migrate (pitch/roll meaning, host automation), L/R crossing note.
- [ ] **Step 6: Full verification** — `ctest --test-dir build -C Release -LE heavy -j4`, `ctest --test-dir build -C Release -R seam_check_lr2xhgr`, `make -C doc test`. Commit in both repos (faust-libraries: commit only).
