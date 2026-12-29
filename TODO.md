# TODO

Order of work: `docs/superpowers/specs/2026-12-29-suite-roadmap.md` (ready for the anechoic room).

## Bugs

- [ ] ([#25](https://github.com/s-e-a-m/seam-ltm/issues/25)) `bastone`: DIFF cuts W by up to 20 dB below the dipole cut, where only W carries the low end; COMMON then pays for it in level. Until it is decided, calibrate with COMMON only (2026-12-29). #seam #avanza
- [ ] ([#13](https://github.com/s-e-a-m/seam-ltm/issues/13)) `multipink` and `ltburst` let the input through. Nothing inside the plugins can do it; likely the host passing the track channels the plugin does not own (`ltburst` is mono out). Reproduce with host and track width first.
- [ ] ([#14](https://github.com/s-e-a-m/seam-ltm/issues/14)) `addelay` unusable in concert: the air filter costs about 1 dB at 8 kHz at 10 m, but Spreading On applies `1/r` against 1 m, −20 dB. Spreading relative to the speaker's real distance.
- [ ] ([#15](https://github.com/s-e-a-m/seam-ltm/issues/15)) Speed of sound: `isos = 331.4` is the 0 °C value, inherited by `ddelay`, `addelay`, `delrm`; `addelay` ignores its own Temperature for the delay. Fix `seam.math.lib` first. Found on dream-tetrarec.

## Enhancements

- [ ] ([#16](https://github.com/s-e-a-m/seam-ltm/issues/16)) `strx`: more detail in the grid. Decide which grid first.
- [ ] ([#24](https://github.com/s-e-a-m/seam-ltm/issues/24)) `multipink` filters all 64 pool streams even when it plays four: about 60 % of a core at 96 kHz. After the S.T.ONE measures (2026-12-29).
- [ ] ([#17](https://github.com/s-e-a-m/seam-ltm/issues/17)) `multipink` with four stones in the corners: the instances are uncorrelated, so the sum is +6 dB flat; a low-frequency rise is the room. Measure one against four before compensating anything.
- [ ] ([#18](https://github.com/s-e-a-m/seam-ltm/issues/18)) `m2xhgr` stays Haar; the Linkwitz-Riley encoder in Hz becomes a separate plugin with its own name.
- [ ] ([#19](https://github.com/s-e-a-m/seam-ltm/issues/19)) `m2xhgr`: input and output meters.
- [ ] ([#20](https://github.com/s-e-a-m/seam-ltm/issues/20)) Draw the rotation vector in `m2xhgr`, `lr2xhgr`, `b2xrot`, `xyprrot`: one shared view in `_common/`.

- [ ] After the anechoic preparation (2026-12-29) — LATENS (working name): a plugin that measures the latency of each path to a STONE and posts it on the hub, then ADDELAY and DDELAY subtract it before the next prime. Proposal: `docs/superpowers/specs/2026-12-28-latens-design.md` (Giuseppe and the agent, 2026-12-28).

## Documentation

- [ ] ([#9](https://github.com/s-e-a-m/seam-ltm/issues/9)) Fill in the Faust counterpart for the plugins that still have none in `doc/plugins.toml`: `B2XROT` and `XYPRROT` have no library-side match, and `DDELAY` only matches `seam.math.lib` weakly. Leave the field empty rather than guess.
- [ ] ([#10](https://github.com/s-e-a-m/seam-ltm/issues/10)) The links to the Faust libraries point at the sources on GitHub, not at the published reference: apart from `basic` and `math`, the library pages do not exist yet because those `.lib` files have no documented functions. Point them at the reference as it becomes available.

- [ ] `doc/scripts/test-doc.sh` checks the plugin count in the registry but not in the prose of the README and of `publish.py`: add a check, so the number cannot go stale again (2026-11-04).

- [x] `lessness`: checked in Reaper (Giuseppe and the agent, 2026-11-26): `resumes` in the sheet, NEW SHEET, FOLDER (fixed: VSTGUI handed AppKit a nil type list and no chooser appeared), the red mark on a force-detached disk image, the return with the 6 held lines moved to `sheets-held/`, `tools/hub-sheet.py --check` on every sheet; screenshot `docs/img/lessness.png` added.
- [x] `lessness`, from the Reaper check: a sheet opened by NEW SHEET starts with a `present` line per member, and the recent lines start empty with each new sheet (Giuseppe chose both, the agent implemented them, 2026-11-27).
- [ ] `bastone` (plan 3 of the hub, built 2026-11-28 by the agent): Giuseppe's check in Reaper at LEAP on S.T.ONE, with `strx` and `lessness` — `bastone#1` listed with its stone, a table saved in Test W reading `decoder=W`, piece/room glides and type changes silent, the analyser showing W only in Test W, Bypass keeping the sub high-pass. The window is approved and photographed (`docs/img/bastone.png`, 2026-11-28).
- [ ] `bastone`, minor and deferred from plan 3's final review (2026-11-28): a piece section turned on again at 0 dB keeps the coefficients it had before going off (|y−x| ≈ 7e-5, `design()` on wake); Bypass and Test switch instantly, as in BASTOOGE and the Faust, and with a calibration in place the step can be large (crossfade, or say it is a measurement switch, before plan 4 fills the blocks); `analyserWanted_` is one flag per instance, so with two editors of one instance closing one stops the other's analyser; a body reversed within its 20 ms glide restarts from the last target; `CalMailbox::ui_` relies on the VST3 rule that setState, getState and the views run on the UI thread, unstated in a comment; `Engine::prepare` does not reset the 16-sample step counter (as BASTOOGE).
- [ ] The cell grid of BASTONE's window (2026-11-28, Giuseppe and the agent): every control 20 px high, rows every 24 px, label left and a 140 px control right, frequencies as number boxes; write it into `doc/style/ui-style.md` if it holds, then carry it to the other two-column plugins, and teach the zone-order lint that a window without sliders has no first fine control. #seam #avanza
- [x] `strx` and the decoder state, for plan 4 (Giuseppe's measurement of S.T.ONE through BASTONE, 2026-11-28): write a `decoder:` line into a saved band table (test, cut, sub, bypass, body), which today only the sheet says, by time; and restart the band averages when the decoder state changes, since a table saved a few seconds after a mode switch still carries the previous mode in its low bands (tau = 50/B, ~11 s at 20 Hz) while `settled` reads 1.00. #seam #blocca
- [x] Plan 4 of the hub: the fit (Python reference in `tools/`, then C++), "propose" in `strx`, the pending proposal and the gesture in BASTONE; the fit settings appended to BASTONE's state (2026-11-28, `logs/2026-11-28-seam-hub-fit-exchange.md`).
- [ ] Plan 4, minor and deferred from its final review (2026-11-28): DIFF fits the pair at the tables' cut and body, so if they moved since the block is stale at once (REFIT fixes it; `moveDiffData` before the fit would avoid it); `localtime_r` and `M_PI` do not build on MSVC; the four-weighted-bands rule counts weights near zero; bands invalidated by a cut move are not restored by moving it back; the stale-difference test checks `moveDiffData` against its own formula (synthesise tables at two cuts instead); `seam_decoder.h`'s header comment still shows `stt.bastone` without `dg` and `cg`. #seam #avanza
- [x] The fit refines, grows, prunes (2026-12-04, `logs/2026-12-04-bastone-fit-refine.md`): Giuseppe's check (done the same evening: the structure held, 4–6 sections at rms 0.4–0.5 dB; RESET and the piece/room defaults confirmed) in Reaper on S.T.ONE — RESET, then COMMON several times in a row, and the structure of the common block should hold while the residual stays near 0.5 dB; RESET's two clicks; the piece/room sections back to their defaults in the host. #seam
- [ ] Open from the fit's refine (2026-12-04): whether eight and four sections are enough (Giuseppe: rediscuss only if they are not), and whether two sections of different types on one spot (on the reference tables: a +13.8 dB low shelf at 101 Hz against a −17.7 dB peak at 76 Hz on mk2g, a −3.9 dB low shelf at 4.9 kHz against a −7.8 dB high shelf at 5.7 kHz on S.T.ONE) should be refused as well. #seam #avanza
- [ ] The fit range defaults of BASTONE (Giuseppe, 2026-12-04): on S.T.ONE in the hall, Fit Low 90 Hz gave a flatter result than 100 and 110 Hz; an empirical datum, the defaults wait for the anechoic measurements. With them: whether the block may boost below Fit Low beyond its level at the edge (the evening's session reached +20 dB there, `logs/2026-12-04-bastone-fit-refine.md`), and where the sub takes over. #seam #esplora
- [ ] Calibration at several sound levels, as a perspective (Giuseppe, 2026-12-29): curves taken at e.g. 70, 80 and 90 dB, up to five in the anechoic room, and a general gain that moves the calibration between them. First see whether the curve of a STONE changes with the level at all: three tables at LEAP. #seam #esplora
- [ ] A CALIB gesture in BASTONE, as a perspective (Giuseppe, 2026-11-30): once the anechoic curve of an instrument is official, the hall only refines it, and one gesture could run the steps of the calibration procedure itself — Normal, COMMON, W, Normal, DIFF, Normal, COMMON — waiting each time for strx's table to settle. It needs strx to propose on its own when ready, and the amplifier's gain to stay fixed during the run. Not now. #seam #esplora
- [ ] Plan 5 of the hub, Giuseppe at LEAP on S.T.ONE (spec, *Order of work* step 5): D and W measured through BASTONE, proposed, applied, remeasured, a minute before every save; the sheet of the session into `dream-stone` beside the measurements. #seam #blocca
- [ ] The rotation test at LEAP, with plan 5: Test X at 0°, 90°, 180°, 270° about Z on S.T.ONE; on 2026-11-28 the rotation did not swap lobe and null (`dream-stone`, `logs/2026-11-28-stone-modi-bastone-misura.md`). #seam #blocca
- [ ] `strx` with tetrahedral and cubic inputs, ready and tried at LEAP before the anechoic room (Giuseppe, 2026-12-29); its own design first. #seam #blocca
- [ ] Plan 6 of the hub: BASTOOGE, second edition, on BASTONE's engine; the anechoic room does not wait for it. #seam #avanza
- [ ] `lessness`: a live session with no usable sheet path (every name taken, `HOME` unset) and held lines reads as "no session" with no red mark; `sheetAlarm` should rise on `pendingLines > 0` whatever the path (final review of plan 2, 2026-11-26).
- [ ] `lessness`, minor and deferred from plan 2's reviews: timers started in the constructors rather than in `attached()`; output channels beyond the input count not zeroed; no test for a null input channel; `SEAM_LESSNESS_PURE` split rather than a pure header; `tildePath` with `HOME` ending in `/`; the footer's dropped count is process-wide; lock-order comments in `seam_hub.cpp` omit `lifeMutex`.

## Repository structure

- [ ] ([#11](https://github.com/s-e-a-m/seam-ltm/issues/11)) The repository has both `doc/` (style, study, the plugin registry) and `docs/` (screenshots, audio, superpowers). The workspace convention keeps one `docs/` for documentation source and `refs/` for reference material. Decide the final layout and move things once, rather than adding to both.

## Studies

- [ ] ([#12](https://github.com/s-e-a-m/seam-ltm/issues/12)) Quadrature pair: the same RBJ all-pass sections realised in direct form (`fi.tf2`, as `seam.filters.lib` does now) and as SVFs (`fi.svf.ap`), after GRAME moved `filters.lib` to SVF sections for float accuracy (#261, #262). Phase error in float and double from 44.1 to 192 kHz, CPU. A necessary step before proposing SEAM work to GRAME.
