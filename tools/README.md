# tools

Repository-level tooling.
Nothing here is required to build the suite; each script is a check or a
generator run on demand.

## `check-uidesc.py` — UI standard lint

Checks every `plugins/*/resource/*.uidesc` against `doc/style/ui-style.md`:
XML validity first, then title, palette, absence of `TextDim`, explicit
white `font-color` on text, and the vertical order of SETUP, OPS and FINE.
Four further rules leave the XML for `plugins/*/source/`, each plugin's
`CMakeLists.txt`, and the README gallery.
One scans every `.h` and `.cpp` for the name `TextDim`, because the five
plugins that draw text from custom views name their colours in C++ where no
`.uidesc` rule can see them.
The second reads the display name each `*_processor.cpp` registers with the
VST3 factory, in its `DEF_CLASS2` block, and requires the same
`SEAM <NAME>` the window title carries: the host draws that string in its
title bar and its plugin browser, so a plugin has two names, and until this
rule existed only the one inside the window was ever checked.
It parses the macro's argument list, so both `DEF_CLASS2` formattings in the
suite read alike; it checks the audio effect registration and skips a
processor file that registers no class.
The third reads two more names: `CMakeLists.txt`'s
`DESCRIPTION "SEAM <NAME> – ..."`, which names the CMake target for build
tooling and packagers, and `version.h`'s
`#define stringFileDescription "SEAM <NAME> – ..."`, the file-version
resource a file manager reads for "Get Info" or the Details tab — checking
every occurrence, since some plugins `#define` it twice, once inside a
64-bit conditional.
A plugin's name is written out by hand in four files (window, host title
bar, CMake description, file-version string); this rule and the factory-name
rule together are what closed the gap left by checking only the first of
them, which is how a stale name survived unnoticed in the other three for a
full development cycle.
Only the name is checked, never the subtitle after the dash, since the
subtitle is prose allowed to differ between files; a file with no
`SEAM <NAME>` prefix, or that does not exist, is skipped rather than flagged.
The fourth reads `README.md` and `docs/img/`: every plugin that ships a GUI
must be photographed at `docs/img/<name>.png` and shown in the README
gallery.
Both misses are warnings, not errors — a missing screenshot embarrasses the
documentation, it does not ship a broken plugin — and the check exists
because the gallery drifted by hand three times, leaving eight windows
un-shown until they were added back one afternoon.
HEADER and FOOTER placement is not checked; see doc/style/ui-style.md
("Running the lint") for the exact comparisons and how each zone is
recognised.

```bash
python3 tools/check-uidesc.py                 # every plugin
python3 tools/check-uidesc.py path/to.uidesc  # one file
```

All four whole-suite scans belong to the whole-suite run: naming one
`.uidesc` asks about that document alone.
Errors exit non-zero; zone-order findings are warnings and do not.
Standard library only — no virtualenv, no pip step.

The summary line counts `.uidesc` documents, and its error and warning
totals count messages rather than distinct defects: one `font-color="TextDim"`
trips both the palette rule and the absence rule, so a single mistake can
be reported twice.

Wired into the build as two ctests:

```bash
ctest --test-dir build -C Release -R uidesc
```

The `-C Release` is required because the suite is generated with Xcode, a
multi-config generator: without a named configuration `ctest` finds no test
to run and exits 8.

`uidesc_lint_selftest` runs `test_check_uidesc.py`, which proves each rule
against inline fixture XML; `uidesc_lint` runs the lint over the real
plugins.
The self-test exists because a lint that is only ever run against files it
already passes is a lint nobody has tested.

XML validity leads for a reason: no part of the build parses a `.uidesc`.
On 2026-07-21 a `--` inside a comment produced an empty editor in the host
while the compiler and the VST3 validator both reported success.

### `--dat` — the filter bank as a pgfplots table

```bash
python3 tools/decode-tamp-preset.py PRESET --dat bank.dat --channel 1
```

Writes one column per active filter plus their sum, on a 400-point log grid
from 20 Hz to 20 kHz, so a figure of the correction descends from the preset
instead of being transcribed from it.

The per-filter columns are **exact**: they follow only from decoded
parameters. The **total is provisional** — the amplifier's topology is not
published, so the sum assumes the RBJ Audio EQ Cookbook forms as digital
biquads at 48 kHz (`--dsp-fs` to change it) and Butterworth cascades for the
BW slopes. Until it has been checked against the curve the QUADRO 500
software draws for the same preset, plot the total as a hypothesis.
Bessel (BE) slopes are deliberately not modelled and are excluded from the
sum rather than guessed.

## `seam-host/` — the suite's command-line host

A small macOS host, built from the SDK's `editorhost` sample, that loads a built `.vst3` the way a DAW does.
Two commands: `shot` photographs a plugin's real editor, `check` runs the routine checks Giuseppe does by hand in Reaper.
The roadmap (`docs/superpowers/specs/2026-12-13-seam-host-roadmap.md`) leads from here to the analysis host of [#6](https://github.com/s-e-a-m/seam-ltm/issues/6).

### `shot` — the window, rendered

```
seam-host shot <bundle.vst3> -o <file.png>
```

The image is the plugin's own window at 2x, custom views included, with no host chrome.
It is what Reaper shows when the plugin sits on a track at rest: the component is activated (48 kHz, 512 samples) but no audio runs, so meters stand at their floor.
Settings a plugin reads from the machine (a folder in `strx`, the hub's instance numbers) appear as they are on the machine that renders.

`make -C doc shots` runs it over every bundle in `build/VST3/Release` that has a plugin in `plugins/`, and writes `docs/img/auto/<name>.png`; see `doc/Makefile`.
A leftover bundle of a renamed plugin is skipped with a warning.
Each image depends on the bundle's binary and the plugin's `.uidesc`, so a rebuild renders only what changed.
`docs/img/auto/` is git-ignored; `make -C doc promote P=<name>` copies an approved image to `docs/img/`, which the site publishes.

Plugins that join `libseamhub` register when activated, and the hub would start a session sheet among the operator's real ones.
So unless `SEAM_HUB_CONF` is already set, `seam-host` writes its own conf in a new directory `$TMPDIR/seam-host.XXXXXX/` for every run, and the sheets of a screenshot run go to its `sheets/`.
One directory per run, because the hub re-reads its conf at every sheet start and falls back to the operator's folder on an empty one: a conf shared by concurrent runs (`make -j`) could be read mid-rewrite.

Exit codes: `0` ok, `1` usage, `2` the bundle does not load, `3` no editor or the capture failed; the PNG is written only on success.

How the capture works, and why `cacheDisplayInRect` does not, is in `source/shot.mm`: VSTGUI draws into a CALayer of its own and redraws only the rectangles it has recorded as invalid.

### `check` — the Reaper round, automated

```
seam-host check <bundle.vst3> -o <dir> [--scenarios <dir>] [--gate]
```

Runs scenarios on the plugin, the way Giuseppe takes a build through Reaper: signal in and out, transport, buses, deactivation, sample-rate changes, bypass, POWER, every parameter stepped and swept.
Every run is paired with a reference run without the gesture, so the difference is the gesture's effect alone.
Everything the core needs is read from the binary (buses, parameters, subcategories), so a plugin we did not write goes through the same checks; what only SEAM plugins have (POWER, the hub) lives in `source/seam_layer.mm` and switches on when the factory vendor is `SEAM`.
Design: `docs/superpowers/specs/2026-12-13-seam-host-check-design.md`.

**The gate** — five checks, exact unless stated, red in ctest (`seam_check_<plugin>`, label `heavy`, `--gate`):

| check | what must hold |
|---|---|
| `finite` | no NaN or Inf in any output of the check: every run, reference, fresh instance and probe |
| `fresh-return` | after a gesture that restarts the plugin (`active`, `rate`), the output equals a fresh instance restored from the state, and placed at the transport position, the plugin had at the restart |
| `input-unread` | a generator (subcategory `Generator`) gives the same output with white noise in as with silence |
| `state-roundtrip` | save, load into a new instance, save again: the same bytes, and parameter values within 1e-6 |
| `block-invariant` | with nothing moving, the output does not depend on the block size |

A bus gesture restarts the plugin too (VST3 switches a bus only while the plugin is inactive), but the bus scenarios are report-only.
A run that fails part-way (a plugin refusing a sample rate, say) is recorded with its error and shown in the report; it never stops the check.
When the plugin is silent at the operating point, the first note says so.
Instances run one after another, each destroyed before the next, so they share no module state; a side-by-side probe reports whether two live instances differ (for `multipink` that is the intended decorrelation).
A determinism probe runs two fresh instances first: if they differ, the sample-exact checks are skipped with a note.

**Scenarios** are text files, one statement per line; the standard matrix is `seam-host/scenarios/*.scn`, each saying which Reaper gesture it stands for.
The grammar is at the top of `source/scenario.h`: `signal`, `length`, `rates`, `blocks`, `when generator|seam|bypass`, `at <s> <gesture>`, `expect <check>`; `param *` and `bus in|out *` expand to one run per parameter or bus.
Positions are exact: a gesture falls on its own sample, not on the next block boundary.

**`check.json`** holds `plugin` (name, vendor, subcategories, `seam`, `generator`, `deterministic`, latency, declared tail, buses, and per parameter its range, steps, default and the text shown at several values with the value it parses back to), `runs` (scenario, expansion, rate, block, and per gesture its time, `sample`, the excerpt's start `from`, `kind` clearing/preserving, the `run` and `reference` WAV excerpts), `gate`, `probes` and `notes`.
Excerpts span 0.1 s before a gesture to 0.5 s after (2 s after `signal off`); a reference identical to its run points at the run's file.

**The report**: `seam-check-report.py <dir>` (numpy + matplotlib from `.venv`) writes `<dir>/report.md`: the gate, the probes, the parameter table, and per gesture the click (peak of the difference in the 5 ms after it, in dB re the reference's RMS), how long the output takes to come back to the reference (below −120 dBFS, or "never" within the excerpt), and after `signal off` the residue beside the declared tail; a figure for every click above −60 dB or return that never comes.
`make -C doc check` runs both for every built plugin into `build/check/<name>/` (git-ignored), incrementally on the bundle, the scenarios and `seam-host` itself; the full matrix takes about three minutes for the suite and half a gigabyte of excerpts.

Exit codes: `0` the gate holds, `1` usage or a scenario error (with `file:line`), `2` the bundle does not load, `4` the gate does not hold.
A hidden `SEAM_HOST_FAULT=nan|return|input|state|block|blockfail|gesture|silent` injects a fault so the tests can watch each gate check go red.

The loading groundwork (`source/host_core.{h,mm}`: a module loaded once, instances made from it) serves both commands.
Tested by `seam_host_core_test` (the core on real bundles), `seam_host_units_test` (signals, WAV, scenario parser), `seam_host_test` (`test_seam_host.py`: both commands, the hub sheets, the gate and its faults) and `seam_check_report_test` (`test_seam_check_report.py`, when `.venv` has numpy and matplotlib).

## `hub-sheet.py` — the hub's session sheet parser

Parses the text sheet the hub writes per session (grammar: `plugins/_common/hub/seam_hub_sheet.h`), with the standard library only.

```bash
python3 tools/hub-sheet.py --check FILE       # exit 0 if every line is an event or its continuation
python3 tools/hub-sheet.py --count FILE       # number of events
python3 tools/hub-sheet.py --check-dir DIR    # --check on the single *-seam-sheet.txt in DIR
```

## `check-minos.py` — minimum-macOS lint

Reads the `LC_BUILD_VERSION` load command out of every built bundle and out of
`libseamhub.dylib`, one slice of the universal binary at a time, and fails
when any of them declares a minimum macOS newer than the floor the suite ships
for.

Run by hand over a build tree:

```bash
python3 tools/check-minos.py build/VST3/Release
```

It is registered as the `minos_lint` ctest on macOS, pointed at this build
tree's `VST3/<config>` directory and at the calibration bus.

Left to itself CMake initialises `CMAKE_OSX_DEPLOYMENT_TARGET` from the macOS
of the machine running the build, and the binaries then refuse to load on
anything older — with no build warning, no host error, and nothing visible
but a prohibitory badge on the bundle in the Finder. It is invisible to the
person who compiled them, because their own machine always satisfies its own
version. v0.2.0 and v0.3.0 both shipped pinned to macOS 15.7 this way. The
root `CMakeLists.txt` now sets the floor explicitly, and this lint is what
notices if that ever stops being true.

The ceiling lives in the script as `MAX_MINOS`, deliberately **not** read from
`CMAKE_OSX_DEPLOYMENT_TARGET`: a check whose threshold comes from the variable
it is checking rises with it and can never fail. For the same reason the script
exits non-zero when it finds no Mach-O at all, rather than reporting a clean
run over nothing.

## `gen-faust-doc.sh` — Faust reference documentation

Regenerates, per plugin, the `-svg/` block diagrams and the mathdoc PDF
from the `.dsp` files that point at the SEAM Faust libraries.

```bash
tools/gen-faust-doc.sh
```

Requires `faust`, `faust2mathdoc`, `svg2pdf`, and `pdflatex` (with the
`breqn` package) on the PATH.
The output is committed documentation, so run it when the Faust
specification changes, not on every build.

## `decay-from-glide.py` — reverberation time from an `ltglide` pass

Reads T60 out of a recorded `ltglide` pass, so a calibration can state where
its own measurement stops describing the loudspeaker and starts describing
the room.

```bash
.venv/bin/python tools/decay-from-glide.py REC.wav \
    --t 120 --f0 315 --f1 40 --delta 2.0 --volume 96
```

Requires `numpy`, `scipy` and `soundfile` (`requirements.txt`); the rest of
`tools/` is standard-library only.

`ltglide` emits Linkwitz bursts — five cycles under a Hann window — each
followed by `delta` seconds of silence, so every burst is its own
interrupted-excitation experiment in the sense of ISO 3382-2.
A pass therefore yields **T60(f)**, one estimate per burst, which is what
matters below the Schroeder frequency where decay is individual modes
ringing rather than a room average.

The burst onsets are **reconstructed, not detected**: the head Dirac fixes
the timeline and `GlideTransport` puts the glide exactly `kLeadSec` later, so
the schedule follows from `f0`, `f1`, `T`, `delta` and the two modes — the
same reasoning the `ltglide` receiver uses to regenerate its reference.
The measured span is checked against `kLeadSec + T + kTailSec` and a
mismatch is reported, because wrong parameters otherwise produce a
plausible-looking table.

The head Dirac's own 5 s of silence is an integrated-impulse-response
measurement — the ISO 3382 reference method — and is analysed as a second
opinion per octave band.
It is gated on both the noise floor and the standard's curvature criterion,
so it either agrees with the bursts or says nothing; one sample of impulse
carries little energy, and "nothing resolved" is the ordinary outcome.

Record **through the calibration preset**, at the level the calibration used.
T60 is a property of the room and does not depend on the source spectrum, but
the preset's electrical curve is the inverse of the loudspeaker's acoustic
one, so with it in circuit every burst arrives at the microphone at the same
SPL and one `ltglide` level clears the noise floor across the whole band.
Bypassing it restores the raw response, and reaching the weakest band then
means driving the strongest one tens of dB harder.

Validated against synthetic passes convolved with a known exponentially
decaying impulse response: true 0.8 / 1.5 / 2.5 s read back as
0.86 / 1.60 / 2.44 s, so the Schroeder frequency it derives is good to a few
percent.
With the noise floor raised to −35 dBFS it declines to estimate at all
rather than returning the wrong number.

## `bench-pink.cpp` — the pinking filter's CPU cost, and the pole density it settles

Answers one question: does `multipink`'s 64-stream pinking filter cascade
(`plugins/multipink/source/multipink_pink.h`) cost an amount of CPU that
justifies its accuracy, and would a denser pole ladder (`kPolesPerOctave`
1.5 instead of 1.0) still be affordable? It is not wired into the build —
CPU cost is a design decision made once, not a regression a ctest should
gate.

```bash
cd tools && clang++ -O3 -std=c++17 -I../plugins/multipink/source \
    -o bench-pink bench-pink.cpp && ./bench-pink
```

It measures two loop orders at two sample rates (48 kHz, 192 kHz), 7 repeats
each, and reports min/mean/max so the numbers describe a spread, not one
lucky run.
Order A is the production code itself — `Seam::multipink::pinkFilterBlock`
in `plugins/multipink/source/multipink_pink.h`, the function the processor
calls (section-outer, channel-middle, sample-inner): correct, but 16-18 full
passes over the 128-256 KB scratch buffer per block, which does not fit
L1/L2.
It used to be a hand-copied mirror of the processor's loop; calling the
shared function instead was checked against the copy it replaced by running
both binaries alternately, and order A's timings moved no more than order
B's, whose code did not change at all — so the numbers recorded below still
mean what they meant.
Order B interchanges it (channel-outer, sample-middle, section-inner),
keeping one channel's row resident in L1 and carrying only the ≤18 filter
state scalars per channel through the inner loop; it is roughly 2x faster
in every cell measured, and is a candidate for a later change to the
production loop — this tool only measures, it does not touch
`multipink_processor.cpp`.

Density is read from whatever `kPolesPerOctave` the included
`multipink_pink.h` currently has, so comparing densities means editing the
header and rebuilding.
On the Intel Core i7-8850H (x86_64) this was measured on, 1.5 poles/octave
at 192 kHz costs 72-129% of one core depending on loop order — far past the
5% ceiling that would justify it — so the suite ships `kPolesPerOctave =
1.0`, which costs 8-88% of one core across the same cells and meets the
SMPTE ST 2095-1 tolerance with 0.07-0.08 dB of margin against 0.25 dB.
Full numbers, both loop orders, both rates, both densities:
`.superpowers/sdd/2026-08-19-pink-filter-mz/task-6-report.md`.

## `faust-pink-ab.sh` — the Faust spec and the C++ port, compared rather than asserted

`multipink_pink.h`'s `PinkDesign` was written before its Faust
specification (`sfi.pink_filter_mz` in `seam.filters.lib`), which inverts
the suite's usual "Faust is the spec" order. This script is what closes
that gap: it feeds a unit impulse through both implementations, at 48 kHz
and 96 kHz, and diffs the two responses sample by sample. A comparison of
impulse responses exercises the whole filter — section count, coefficients,
and the fixed correction section — where a spectral summary could hide a
disagreement that only shows up at particular frequencies.

```bash
tools/faust-pink-ab.sh
```

It compiles `sfi.pink_filter_mz` with `faust -lang cpp` into a scratch
directory (`mktemp -d`, removed on exit) using the architecture file
`faust-ab-arch.cpp` — a minimal `main()` that runs one impulse through the
generated `mydsp` and prints the output, nothing a real plug-in needs. This
is the suite's one sanctioned use of Faust-generated C++
(`seam-ltm/CLAUDE.md`, "Core convention"): scratch comparison only, never
copied into `plugins/*/source/`. The other side, `pink-ir-dump.cpp`, runs
the same impulse through `PinkDesign::design()` directly, using its own
`y = b0*x + b1*x[n-1] - a1*y[n-1]` update — the same convention
`fi.tf1` uses, which is what makes the comparison meaningful rather than an
apples-to-oranges mismatch of filter forms.
`faust-ab-arch.cpp` defines `FAUSTFLOAT double` before including
`faust/dsp/dsp.h`: that header's own `#ifndef FAUSTFLOAT` guard would
otherwise win the race and leave the I/O buffers in `float` regardless of
`faust -double`, which only widens the *internal* arithmetic. Defining it
in the architecture file (rather than as a `clang++ -D` flag) keeps the fix
attached to the tool that needs it.
The pass threshold is 1e-12 worst-sample difference and the script does not
expose a flag to loosen it: measured worst differences are 3.766e-17
(48 kHz) and 1.637e-17 (96 kHz) — five orders of margin under the gate, and
close to the ~1e-17 floor double-precision arithmetic sets for a 16-17
section cascade. A passing run means the two descriptions of the filter
agree to double-precision rounding, not "close enough".

Requires `faust`, `clang++` (C++17), and `python3` on the PATH; not wired
into CMake or ctest because it needs the `faust` binary, which the suite
deliberately does not require to build.

`sfi.pink_filter_mz`'s ladder depth is a function of the sample rate, but
Faust's `seq`/`par` repeat counts are resolved at compile time, before the
runtime sample rate (`ma.SR`) is known — so the cascade in
`seam.filters.lib` is built to a fixed maximum depth (32 sections, mirroring
`PinkDesign::kMaxSections`) with every section past the sample rate's actual
requirement switched to the identity pair `(b0=1, b1=0, a1=0)`, an exact
no-op rather than an approximation. That is a structural difference from
the C++ (fixed array with a runtime bypass, vs. a variable-length loop) that
this A/B is what proves does not become a numerical one.

## `faust-bastooge-ab.sh` — the BASTOOGE chains, Faust against C++

Same idea as the pink A/B, for the S.T.OOGE mk2g decoder's two correction
chains: `stt.bastooge_w(fc)` (bell from the `mk2g_bell` table, then an
all-pass at `fc`) and `stt.bastooge_d(fc)` (two cascaded 1/sqrt(2)
high-passes, a fourth-order Linkwitz-Riley) in `seam.st.lib`, against
`Seam::Svf` and `Seam::st::mk2gBell` driven by `bastooge-ir-dump.cpp`
(`bastooge-ir-dump <w|d> <fc> <fs> <n>`); then the whole decoder,
`stt.bastooge(fc, test, bypass)`, against `Seam::bastooge::Engine`
(`bastooge-ir-dump e <fc> <fs> <n> <test> <bypass> <in> <face>`).

```bash
tools/faust-bastooge-ab.sh
```

It feeds a unit impulse (8192 samples) through both sides at fs 48 kHz and
96 kHz: chain w at fc 90, 100, 117, 132, 137, 160, 179, 202, 228, 250, 300 Hz
and chain d at fc 100, 137, 250 Hz, 28 cases in all. Each case prints
`PASS|FAIL chain fc fs worst=<max |faust-cpp|>`.
The decoder cases run at fc 160 Hz and fs 48 kHz: test 0..4 (Normal, W, X,
Y, Z) times bypass 0/1 times the four output faces, with the impulse on a0
(40 cases), and for test 0 also with the impulse on a1, a2 and a3 (24
cases), 64 in all and 92 with the chains. The Faust side is
`process = _ : (_,0,0,0) : stt.bastooge(160,T,B) : ba.selector(F,4);`
(the impulse moved to the input under test), so the one-in, one-out
`faust-ab-arch.cpp` serves unchanged; each case is one Faust build, and the
whole script takes about a minute and a half. Each case prints
`PASS|FAIL bastooge test= bypass= in= face= worst= peak=`.
The bell lookup uses rows i and i+1 with i = int(min(u, 14)), so the w list
is chosen so that all 16 rows of the table are reached (u about 0, 2.5, 4.5,
5.5, 7.5, 9.5, 11.5, 13.5, 15), and the values between grid points (117, 132,
137, 179, 202, 228) exercise the interpolation as well as the rows.
90 and 300 Hz exercise the clamp to [100, 250]: `bastooge_w` in
`seam.st.lib` hands the unclamped fc to the all-pass and the clamped one to
the bell, and `bastooge-ir-dump` does the same (`mk2gBell` clamps internally,
the all-pass receives fc as given).
The gate is a worst absolute sample difference of 1e-12, with no flag to
loosen it. Measured worst differences are between 7e-18 and 1.1e-16 on the
chains and at most 6.1e-17 on the decoder (exactly 0 with bypass on), five
orders of margin. The C++ `Svf` flushes state below 1e-30 to zero and Faust
does not; that difference is far below the gate.
Sanity of the gate: perturbing the interpolation parameter `t` by 1e-6
gives a worst difference of 4.9e-10 and FAIL; perturbing the row-11 `q`
entry (0.938721 -> 0.938821) fails the fc = 202 cases (6e-07). Swapping
the X and Y entries of the selector's `kAcn` table in `bastooge_dsp.h`
fails the eight test X and Y cases on faces RFD and LBD (worst 1.94 with
the filters, 2.0 in bypass), where the two modes differ in sign.

Requires `faust`, `clang++` (C++17) and `python3`; not wired into ctest, for
the same reason as the pink A/B (the suite does not require the `faust`
binary to build). Generated Faust C++ stays in the scratch directory.

## `faust-bastone-ab.sh` — the decoder engine, Faust against C++

The same A/B for the decoder engine of the STONE family (plan 3 of the hub): `stt.bastone(body, fc, test, bypass, dg, diff, cg, common, piece, subon, subhz)` in `seam.st.lib` against `Seam::decoder::Engine` (`plugins/_common/seam_decoder.h`), driven by `bastone-ir-dump.cpp`.

```bash
tools/faust-bastone-ab.sh
```

The cut is 160 Hz.
At 48 kHz it runs both bodies (1 S.T.ONE, 2 S.T.OOGE mk2g) times two fixed configurations, `empty` (every block empty, sub off) and `full` (one difference section with a block gain of −1.5 dB, three common sections covering the three types with a block gain of −6 dB, one piece/room section, the sub high-pass on at 80 Hz), times test 0..4, times bypass 0/1, times the input and face routing of `faust-bastooge-ab.sh`: 256 cases.
Then the `full` S.T.ONE chain in Normal at 96 kHz, 16 cases.
The Faust has no glides, so `bastone-ir-dump` sets everything before `prepare()`, which snaps it: the A/B compares the static chain, and the glides are tested in the unit tests (`seam_piece_test`, `seam_subhp_test`, `seam_sections_test`, `seam_decoder_test`).
The gate is 1e-12, as for BASTOOGE; each case is one Faust build and the whole script takes about ten minutes.
Each case prints `PASS|FAIL bastone body= case= test= bypass= in= face= fs= worst= peak=`.
Measured on 2026-11-28: 272 cases PASS, worst difference 4.4e-16 at 48 kHz and 1.1e-16 at 96 kHz; again with the block gains of plan 4, worst 1.1e-16.
Agreement with `stt.bastooge` follows by transitivity: this A/B, `seam_decoder_test`'s exact equality of the engine (mk2g, blocks empty) with `Seam::bastooge::Engine`, and `faust-bastooge-ab.sh`.

## `seam_fit.py` — the fit of a calibration block, the Python reference

The fit of plan 4 of the hub (`docs/superpowers/plans/2026-11-28-seam-hub-fit-exchange.md`), in the Python standard library: the specification of `plugins/_common/seam_fit.h`, since the fit is not DSP and has no Faust.

```bash
python3 tools/test_seam_fit.py                                  # its tests (ctest seam_fit_py_test)
python3 tools/seam_fit.py --emit-ref tests/ref/seam_fit_ref.h   # the cases the C++ is held to
```

Second-order sections (peak, low shelf, high shelf) fitted in dB by Levenberg–Marquardt, one at a time from three candidates, within the spec's limits (Q 0.3–10, ±18 dB, no section narrower than a third of an octave below the room limit), until the weighted RMS error is under 1 dB.
The response of a section is its analog prototype at the prewarped frequency, exactly the TPT SVF's (within 3e-9 dB of `Svf`, `seam_fit_test`).
The fit runs on a 1/9-octave grid that reads the target linearly between the band centres, so that no section narrower than the bands can hide between them; on S.T.ONE's difference of 2026-11-19 the band-only fit had put a +16 dB peak at Q 9 between 630 and 800 Hz.
It also carries the reference targets (`common_target`, `difference_target`) and reads `strx`'s tables (`read_strx_table`); the four tables of `tests/data/fit/` are S.T.OOGE mk2g of 2026-11-18 and S.T.ONE of 2026-11-19, D and W.
`seam_fit_test` holds the C++ to it on its eleven cases: same count and types, the response within 0.01 dB per band.
