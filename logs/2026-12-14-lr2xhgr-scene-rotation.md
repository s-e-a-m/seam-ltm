# 2026-12-14 — lr2xhgr: the scene rotates, the divergence stops at 180°

Who: Giuseppe (the intent, the decisions), the agent (the analysis, the change, the tests).
Branch: `feat/lr2xhgr-scene-rotation` (seam-ltm) and `feat/lr2xhgr-scene-rotation` (faust-libraries, not pushed).
Issue: [#21](https://github.com/s-e-a-m/seam-ltm/issues/21).
Spec: `docs/superpowers/specs/2026-12-14-lr2xhgr-scene-rotation-design.md`; plan: `docs/superpowers/plans/2026-12-14-lr2xhgr-scene-rotation.md`.

## The need

`seam-host check` found that a fresh LR2XHGR played with divergence 0° while its knob showed 90°.
Looking at it, Giuseppe added two things from his notes.
The divergence is the inner angle between the two channels, so nothing beyond 180° should be needed.
And yaw, pitch and roll were always meant to rotate the whole scene.

## What the code did

The Faust spec, faithfully ported, applied pitch and roll to each channel before the divergence (`rotateYPR(±divergence, pitch, roll)`), and only yaw after the sum.
So pitch raised both sources symmetrically, and roll twisted each Haar pattern about its own axis. Only yaw rotated the scene.
The registry already described the intent ("finally oriented by a global Yaw/Pitch/Roll"); the code did not follow it.

## What was decided and built

- **The default bug.** `fDivergence` now starts at its declared 90°. The host's gate (`fresh-return`) went green.
- **The scene rotation.**
  - In the spec, `lr2xhgr(divergence, g1, g2, g3)` only encodes, diverges and sums. The rotation is `rotateYPR`, applied after it, as for `m2xhgr`.
  - The C++ follows: `mix` stops at the sum and `mixRotate` adds the scene rotation. The Pd external `lr2xhgr~` follows too.
  - A doctest pins the definition: rotating the output equals rotating the scene. It failed on the old structure for every combination, pitch or roll alone included.
- **Divergence 0–180°.** Giuseppe's choice: the mirror image is made by crossing L and R in the routing, not in the plugin.
- **The state** appends a version field (version 2). A version-1 session is migrated on load (`lr2xhgr_state.h`, tested).

## Why 0–180° is enough, measured

A throwaway spike ran the Haar banks with the global rotation. A doctest now keeps the result:

- divergence d > 180° equals divergence 360° − d with L and R swapped, followed by a 180° yaw. The match is exact, to 1e-16.
- a 180° pitch is not a substitute. It differs by up to 3.5 on a peak of 2: turning the scene over inverts the polarity of the Haar bands on Y and Z.

What lies beyond 180° is therefore a mirror. No rotation makes a mirror, but swapping the inputs does, because both banks share the same gains.

## What the migration cannot do

- **Divergence beyond 180°.** A version-1 session saved there loads at 360° − d, and the migration adds 180° to its yaw. With L and R also crossed in the host's routing, it sounds as before, exactly when pitch and roll are 0. The crossing is the one thing no state can do, and the plugin cannot say so: a host has no channel for it, so this log and the state header carry the note.
- **Opening a new session in an older build.** A version-2 state read by a build from before this change plays the divergence at twice the angle. There is no downgrade path.
- **Pitch and roll.** They keep their numbers but now rotate the scene. The old per-source raise and twist has no exact equivalent, so a session that used them needs re-aiming by ear.
- **Automation already recorded on Divergence.** The normalized value now means 180·v degrees instead of 360·v. A host's automation lanes are not in the plugin's state, so nothing can migrate them.

## The Faust documentation

`plugins/lr2xhgr/doc/lr2xhgr.dsp` follows the spec. Its slider is 0–180°, the rotation comes after the call, and the trims are at unity.

The old doc called `sam.lr2xhgr` with four of its seven arguments. Faust accepted it by partial application, so the compiled DSP had five inputs. It now has two: L and R.

The SVG block diagrams are regenerated. The PDF is not: `faust2mathdoc` hung in this session (a GDK display warning, killed after 5 minutes), so `lr2xhgr.pdf` still shows the old structure. Regenerate it with `tools/gen-faust-doc.sh lr2xhgr` where the toolchain runs.

## Final review

A fresh reviewer read the branch and the Faust change. Nothing critical; two fixes:

- **The recovery written for sessions beyond 180° was wrong.** It said "cross L and R", but the branch's own doctest proves the mirror is the crossing plus a 180° yaw; crossing alone would have moved a rear stage to the front. The migration now adds the yaw itself, with a test that failed first.
- **The GUI's reset value was still on the old mapping.** `lr2xhgr.uidesc` had `default-value="0.25"`, so a cmd-click on Divergence went to 45° instead of 90°. It is now 0.5. Nothing checks this automatically yet; `seam-host` could, since it reads the parameters from the binary and the `.uidesc` from the repo.

Also corrected: the Pd README (divergence 0…180) and the engine's header comment.

## Left open

- The PDF, as above.
- `faust-libraries`: the spec change sits on a local branch, on top of four earlier local commits. Push when Giuseppe decides.
