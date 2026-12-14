# lr2xhgr — scene rotation and a 0–180° divergence

Date: 2026-12-14.
Issue: [#21](https://github.com/s-e-a-m/seam-ltm/issues/21).
Size: a small change across three places (Faust spec, C++ plugin, Pd external) plus a state migration.

## Intent

LR2XHGR places the two channels of a stereo source in first-order AmbiX: each channel is Haar-decomposed, set at ±half the divergence, summed, and the scene is oriented.
Yaw, pitch and roll were always meant as a rotation of the whole scene. The registry already says so: "finally oriented by a global Yaw/Pitch/Roll".
The spec does something else: pitch and roll act on each channel before the divergence, so pitch raises both sources symmetrically and roll twists each Haar pattern about its own axis. Only yaw rotates the scene.

The divergence is the inner angle between the two channels: 0° is coincident at the front, 90° is ±45°, and 180° is diametrically opposite.
Nothing beyond 180° is needed.

## Decisions (Giuseppe, 2026-12-14)

- **Yaw, pitch and roll rotate the whole scene, once, after the sum.**
- **In the Faust spec, `lr2xhgr` carries no rotation.** It encodes, diverges and sums; the rotation is `rotateYPR`, called after it, as `m2xhgr` already does ("Rotation is applied separately by the plugin with rotateYPR").
- **Divergence 0–180°, default 90°.** The mirror image (L and R swapped) is done in the DAW's routing, not in the plugin.

## What was established

- The fDivergence default bug (0° instead of the declared 90°) is fixed on this branch (`739d0e2`); `seam_check_lr2xhgr` is green.
- **Why 0–180° is enough, measured.** A throwaway spike ran the Haar banks with the global rotation. The result is exact to 1e-16: divergence d > 180° equals divergence 360° − d with L and R swapped, followed by a 180° yaw.
- **A 180° pitch is not a substitute.** It differs by up to 3.5 on a peak of 2, because turning the scene over inverts the polarity of the Haar bands carried on Y and Z.
- The only thing a rotation cannot do is the mirror. That mirror is a swap of the two inputs, because both banks share the same gains.

## Design

**Faust spec** (`faust-libraries/src/seam.ambisonics.lib`, its own repository):

```faust
// Stereo (L,R) to first-order AmbiX via Haar. ... Rotation is applied
// separately, after the sum, with rotateYPR (as for m2xhgr).
lr2xhgr(divergence, g1, g2, g3) =
    par(i, 2, m2xhgr(g1, g2, g3)) :
    rotateYPR(divergence, 0, 0),
    rotateYPR(0 - divergence, 0, 0)
    :> si.bus(4);
```

The plugin's process becomes `lr2xhgr(divergence, g1, g2, g3) : rotateYPR(yaw, pitch, roll)`.
`faust-libraries` already has four local commits that are not pushed. This change goes on top of them, on a branch, and nothing is pushed without asking.

**C++ plugin.**

- `lr2xhgr_dsp.h` follows the spec. `mix(divergence, g1, g2, g3, la, ra, out)` encodes, diverges and sums; the processor then calls `rotateYPR(yaw, pitch, roll)` on the sum.
- The `FAUST REFERENCE` block is updated.
- The Divergence parameter becomes 0–180°, default 90°.
- The processor maps normalized to degrees as `deg = 180 · v`, and the half-angle stays `deg / 2`.

**Pd external** (`pd/lr2xhgr_engine.h`, `lr2xhgr~`).

- It uses the same mix, then the same rotation. The divergence clip goes from 0–360 to 0–180. The inlet and message names stay the same.
- The help patch and the smoke test are updated if they use a divergence above 180.

**State.**

- The format grows by one field, appended: a version number, as the 8th double, value 2. A state with 7 fields is version 1 and is migrated on load:
  - **divergence:** `deg = 360 · v_old`. If `deg > 180`, it becomes `360 − deg`, 180° is added to the yaw (exact when pitch and roll are 0), and L and R must be crossed in the routing. The new value is `v = deg / 180`. (Corrected after the final review: the first version omitted the yaw.)
  - **yaw, pitch, roll:** the numbers are kept. Yaw means what it meant. Pitch and roll now rotate the scene instead of raising and twisting each source. The old meaning has no exact equivalent, so a session that used them sounds different and needs re-aiming by ear.
  - **the three trims** are unchanged.
- The migration is an SDK-free function, so a doctest can reach it.
- How the migration "says" that L and R must be crossed: a host has no channel for a message. It is documented in the plugin's doc and in the log, and the doctest pins the arithmetic.

**Docs.**

- `plugins/lr2xhgr/doc/lr2xhgr.dsp` follows the spec: slider 0–180, rotation after the call. The block-diagram PDF and SVGs are regenerated with `tools/gen-faust-doc.sh`.
- The registry line already describes the global rotation. Its Divergence wording ("half-angle") is checked.
- A session log covers the change.

## Tests (each written to fail first)

- **Scene rotation (doctest on the C++ mix).** For random stereo input and any yaw, pitch and roll, the output equals `rotateYPR(yaw, pitch, roll)` applied to the output at zero rotation, sample for sample. This is the definition of a scene rotation, and it fails on the current structure.
- **Why 0–180° (doctest).** Divergence d and 360° − d with L and R swapped plus a 180° yaw agree within 1e-12. This keeps the spike's result as documentation of the range decision.
- **Migration (doctest).** A version-1 state at 90° loads as 90°. One at 300° loads as 60°, flagged. Trims, yaw, pitch and roll keep their numbers. A version-2 state round-trips.
- **Pd external.** The equivalence test against the plugin DSP is updated to the new structure, and the clip is now 0–180.
- **Host.** `seam_check_lr2xhgr` stays green, and `check-uidesc` stays clean.

## Left to the builder

- Whether `mix` keeps a rotation argument or the rotation is a separate call in the processor. The design says separate, to mirror the spec. A thin wrapper is fine if the Pd engine is simpler with one.
- The wording of the doc's migration note.
