# SEAM-LTM — Learning Through Making

<img src="seam_p_b.png" alt="SEAM logo" width="120" align="right">

A pedagogical VST3 plugin suite for the [SEAM](https://github.com/s-e-a-m)
project (Sustained Electro-Acoustic Music).

Twenty-five plugins built directly on the Steinberg VST3 SDK — no JUCE, no
frameworks. Clean C++17, VSTGUI for the interface, and the minimum code
needed to do the job.

## Plugins

Nineteen fall into three families: converters that move a signal from one
spatial format to another, generators that produce the test signals a room
is measured with, and the measurement and processing tools that listen to
the result.
The other five were written for specific works.
Every window follows the same grammar, described in
[doc/style/ui-style.md](doc/style/ui-style.md) and enforced by
`tools/check-uidesc.py` as part of `ctest`.

<!-- BEGIN plugins (generato da doc/plugins.toml — non modificare a mano) -->

### Format converters and rotators

| Plugin | I/O | Description |
|---|---|---|
| **SDMX** | stereo → stereo | Sum and Difference Matrix (Blumlein M/S). The matrix is involutory (A = A⁻¹), so one instance encodes LR → MS and a second one decodes MS → LR |
| **B2XROT** | B-format 4ch → AmbiX 4ch | B-format (FuMa) to AmbiX with rotation: W is scaled by √2, channels are reordered to ACN/SN3D, then Yaw/Pitch/Roll is applied |
| **XYPRROT** | AmbiX 4ch → AmbiX 4ch | First-order AmbiX rotation (Yaw, Pitch, Roll). Channel A0 is omnidirectional and passes through untouched |
| **M2XHGR** | mono → AmbiX 4ch | Mono to AmbiX via Haar Decomposition: the Haar QMF bank `haarmn(1)` spreads one channel across four spatial components, which are then rotated by Yaw/Pitch/Roll |
| **LR2XHGR** | stereo → AmbiX 4ch | Stereo to AmbiX via Haar (Silvi's method): each channel is Haar-decomposed, placed by a Divergence half-angle, summed, and finally oriented by a global Yaw/Pitch/Roll |
| **ABMODULEX** | A-format 4ch → AmbiX 4ch | Tetrahedral microphone A-format to first-order AmbiX: LFU RFD RBU LBD → A0 A1 A2 A3. Pure matrix, involutory (M² = I), the inverse of BAMODULEX, and the front end of the TETRAREC chain. A SETUP menu reads the four capsules as the dual tetrahedron, LFD RFU RBD LBU: the upright one mirrored in the horizontal plane, Z changing sign |
| **BAMODULEX** | AmbiX 4ch → tetrahedral 4ch | Gerzon's BA-module in the AmbiX domain: a decoder to the LFU · RFD · RBU · LBD vertices, which are the four drivers of a STONE loudspeaker. The Gerzon compensation shelves are omitted by design — the STONE amplifier corrects HF/LF downstream |
| **BASTOOGE** | AmbiX 4ch → tetrahedral 4ch | BAMODULEX with the body of S.T.OOGE mk2g: a bell on W and a Linkwitz-Riley high-pass on X, Y, Z, phase-matched by an all-pass on W, ahead of the BA matrix. The filters come from a measured dipole/W ratio; one control moves the dipole cut (100–250 Hz) and the bell follows it. A TEST menu sends channel 1 to one mode alone, through the filters, for strx measurements |
| **BASTONE** | AmbiX 4ch → tetrahedral 4ch | The generic decoder of the STONE family, on the engine it shares with BASTOOGE: the same bell, all-pass and Linkwitz-Riley high-pass ahead of the BA matrix, with a body model to choose (S.T.ONE, measured by modes at f1 = 344 Hz, or S.T.OOGE mk2g). After the matrix, a calibration block that holds second-order sections readable as an analogue circuit, eight piece/room sections set by hand and automatable, and a Linkwitz-Riley high-pass for a subwoofer. An analyser shows W, X, Y, Z in third octaves on strx's bands, and the decoder says its mode, body and cut on the SEAM hub |
| **X2UHJ** | AmbiX 4ch → UHJ C-format 4ch | First-order AmbiX (ACN/SN3D) to UHJ C-format (L, R, T, Q) — the "UHJ decoder" that makes an Ambisonic mix audible on two channels. The ±90° quadrature pair is designed live at the host sample rate by the shared `seam_quadrature` engine, and the GUI reads out the resulting coefficients together with the achieved maximum phase error |

### Signal generators

| Plugin | I/O | Description |
|---|---|---|
| **LTBURST** | none → mono | Linkwitz shaped tone-burst: N = 5 cycles of a sine under a Hann window, repeated at a fixed frequency. Frequency, Dwell and Level are the whole interface |
| **LTGLIDE** | none → mono | Linkwitz glissando tone-burst: the carrier of each N = 5 grain is latched from a linear or exponential sweep F0 → F1 spread over a Sweep Time, with grains spaced in step or gap timing. It loops, declares a STONE id, and publishes what it is playing on the calibration bus |
| **MULTIPINK** | none → 1..64ch | Multichannel pink noise drawn from a shared 64-slot logical pool, so that separate instances never emit the same stream. Layout-adaptive from mono to 64 channels, band-calibrated (-23/-20/-18 dBFS reference, read as the total RMS at 48 kHz, ±6 dB trim) so that the per-third-octave level an amplifier is set against holds still when the sample rate changes, with a POWER switch, a STONE id, and a calibration-bus announcement |

### Measurement and processing

| Plugin | I/O | Description |
|---|---|---|
| **STRX** | stereo → stereo | Stereo M/S Analyser: goniometer, overlaid M/S Welch spectra, and In L / In R / M / S / Width meters, plus a status line fed by the calibration bus. It observes only — the audio is passed through unchanged and there are no automatable parameters |
| **LESSNESS** | any → same | The hub's detector: members, their states, the proposals with where each receiver stands on them, and the session sheet, in one window. It never registers on the hub, so it opens no session and appears in none. The audio is passed through unchanged and there are no automatable parameters; it changes only the sheet's folder (FOLDER) and starts a new sheet (NEW SHEET) |
| **GRAPPOLO** | 4/8ch → same | Four or eight microphones matched in a cluster, as pressure probes: the level of each over the first, the polarity, and the first against the level of `multipink` read on the SEAM hub. It says which way each gain has to be turned and saves the readings; it corrects nothing, and the audio is passed through unchanged |
| **DSLAR** | mono → mono | Agostino Di Scipio's LAR homeostatic loop, hand-ported from `LAR.pd`: the feedforward half of a Larsen system whose loop is closed acoustically by the room. Drive, loop delay, decorrelation, target, steepness and control smoothing, with live r (Hann RMS) and g (loop gain) readouts |
| **DDELAY** | 4ch → 4ch | Quad Alignment Delay for loudspeaker time-alignment. A distance in metres becomes an integer-sample delay at c = 331.4 m/s, rounded up to the next prime so that several instances stay incommensurable. All four channels share one value |
| **HILBERT** | mono → stereo | Wideband Quadrature Transformer: one input becomes an in-phase and a quadrature branch held −90° apart from 20 Hz to 20 kHz. Both outputs are all-pass filtered, since the relationship belongs to the pair rather than to either signal. Two topologies — RBJ biquad cascade and Niemitalo polyphase — are selectable live and redesigned per sample rate by the same `seam_quadrature` engine X2UHJ uses internally |
| **ADDELAY** | 4ch → 4ch | Air-Absorption Delay: inherits DDELAY's exact metres-to-samples integer delay (next-prime rounding included) and adds a minimum-phase air-absorption filter fitted to the ISO 9613-1 α·d distance-dependent high-frequency roll-off. Shelf and three-section RBJ high-shelf cascade topologies are switchable live, with an optional 1/r geometric-spreading attenuation. All four channels share one distance, so the inter-channel phase is preserved |

### Works — SSCDO#2

| Plugin | I/O | Description |
|---|---|---|
| **LMO** | → 4ch | The generator of Studio sul Corpo d'Ombra #2 (Cortegiani, Tedesco): on each of four channels, two narrow bands of noise through 24th-order Butterworth high- and low-pass filters, which beat at a distance Δ. The band centre, from B♭0 to B♭4 at A = 442 Hz on a logarithmic fader, glides exponentially over a set time, the same interval every second; the level is anchored at 96 kHz, so the bands sound the same at any sample rate |
| **STUNEDREV** | 4ch → 4ch | The APF of Studio sul Corpo d'Ombra #2 (Cortegiani, Tedesco): four independent lines of 42 Moorer all-pass sections in series, one per face of STONED, tuned by √2, φ, e and π. Each delay is a time in milliseconds moved to the next prime at the session's rate, so each face returns the sound on its own time scale, from seconds to minutes. One arena sized exactly at activation, and a RESET that empties it while playing |
| **DELRM** | 4ch → 4ch | delRM of Studio sul Corpo d'Ombra #2 (Cortegiani, Tedesco): four channels, each processing its own input. Channels 1 and 3 add the input to itself delayed; channels 2 and 4 multiply the delayed input, the input and its integral, into a compressor, the score's 11:1 by default, with drive, threshold, ratio, attack and release under five sliders for each of the two. The delay is DDELAY's distance in metres moved to the next prime, one for the four channels. Input meters and the gain reduction of channels 2 and 4, drawn in opposite directions |
| **CHOIR** | 4ch → 4ch | The choir of Studio sul Corpo d'Ombra #2 (Cortegiani, Tedesco): on each of four channels, 16 narrow bands listen to the input around the harmonics of a fundamental and make 16 voices of noise sing around stretched harmonics, each voice as loud as its band of the input. The voices sing on the third block of the piece's noise, decorrelated from LMO and from each other. A 4×16 grid shows, band by band, what the choir is hearing, and a RESET silences the bands that are still ringing |

### Works — canto alla durata

| Plugin | I/O | Description |
|---|---|---|
| **ALOGOS** | 4ch → 4ch | The irrational all-pass memory for canto alla durata (Silvi), successor of INPHIREV: four faces of Moorer all-pass sections whose delays follow one geometric spiral through A B C D A′ B′ … The scale of the spiral is φ, √2, e or π, its density 1, 2 or 4 sections per factor, and g a menu of its own (1/φ, 1/√2, 1/e, 1/π, √(√2−1)). The first delay is the acoustic distance from TETRAREC to STONE on a grid of its own per STONE id; every later delay is a power of the scale above it, moved to the next prime. The memory is sized for the setting by a worker thread, never in the audio thread; the window prints the decay that follows, and a RESET empties the memory while playing. With the defaults it is INPHIREV, delay for delay |

### Screenshots

The 25 windows photographed after the UI standard landed, in the order
of the families above; a plugin joins the gallery when its photo exists.

| SDMX | B2XROT | XYPRROT | M2XHGR |
|:---:|:---:|:---:|:---:|
| ![SDMX](docs/img/sdmx.png) | ![B2XROT](docs/img/b2xrot.png) | ![XYPRROT](docs/img/xyprrot.png) | ![M2XHGR](docs/img/m2xhgr.png) |

| LR2XHGR | ABMODULEX | BAMODULEX | BASTOOGE |
|:---:|:---:|:---:|:---:|
| ![LR2XHGR](docs/img/lr2xhgr.png) | ![ABMODULEX](docs/img/abmodulex.png) | ![BAMODULEX](docs/img/bamodulex.png) | ![BASTOOGE](docs/img/bastooge.png) |

| BASTONE | X2UHJ | LTBURST | LTGLIDE |
|:---:|:---:|:---:|:---:|
| ![BASTONE](docs/img/bastone.png) | ![X2UHJ](docs/img/x2uhj.png) | ![LTBURST](docs/img/ltburst.png) | ![LTGLIDE](docs/img/ltglide.png) |

| MULTIPINK | STRX | LESSNESS | GRAPPOLO |
|:---:|:---:|:---:|:---:|
| ![MULTIPINK](docs/img/multipink.png) | ![STRX](docs/img/strx.png) | ![LESSNESS](docs/img/lessness.png) | ![GRAPPOLO](docs/img/grappolo.png) |

| DSLAR | DDELAY | HILBERT | ADDELAY |
|:---:|:---:|:---:|:---:|
| ![DSLAR](docs/img/dslar.png) | ![DDELAY](docs/img/ddelay.png) | ![HILBERT](docs/img/hilbert.png) | ![ADDELAY](docs/img/addelay.png) |

| LMO | STUNEDREV | DELRM | CHOIR |
|:---:|:---:|:---:|:---:|
| ![LMO](docs/img/lmo.png) | ![STUNEDREV](docs/img/stunedrev.png) | ![DELRM](docs/img/delrm.png) | ![CHOIR](docs/img/choir.png) |

| ALOGOS |
|:---:|
| ![ALOGOS](docs/img/alogos.png) |

<!-- END plugins -->

## Installation

Prebuilt VST3 bundles are attached to each
[release](https://github.com/s-e-a-m/seam-ltm/releases/latest). The macOS
builds are **universal binaries** (Intel `x86_64` + Apple Silicon `arm64`)
and run on **macOS 11 Big Sur and later**.
Each plugin has its own `*.vst3.zip`, and
`seam-ltm-<version>-macOS-all.zip` carries the whole suite together with the
calibration bus described below.

> To build from source instead, skip to [Requirements](#requirements).

### macOS

The bundles are **not code-signed or notarized** (no Apple Developer ID).
Gatekeeper will therefore quarantine them on download and refuse to load them
until you clear the quarantine attribute. This is a one-time step per download.

```bash
# 1. Unzip the downloaded bundle(s)
cd ~/Downloads
unzip 'multipink-*-macOS.vst3.zip'

# 2. Install into the standard user VST3 path
cp -R multipink.vst3 ~/Library/Audio/Plug-Ins/VST3/

# 3. Clear the Gatekeeper quarantine flag (-r: .vst3 is a bundle/directory)
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/multipink.vst3

# 4. Rescan plugins in your DAW
```

To install and unblock **all** plugins at once:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/*.vst3
```

Verify a bundle is clean (the command should print **no**
`com.apple.quarantine` line):

```bash
xattr -l ~/Library/Audio/Plug-Ins/VST3/multipink.vst3
```

Alternatively, after the first blocked load attempt you can authorize each
plugin via **System Settings → Privacy & Security → "Open Anyway"** — but the
`xattr` route is faster and covers every plugin in one command.

#### The hub

**MULTIPINK**, **LTGLIDE** and **STRX** reach each other through
`libseamhub.dylib`, a small shared library that lives outside the bundles.
Static state stops at the edge of a `.vst3` module, so three separate bundles
need one shared object to hold the hub — see
`plugins/_common/hub/README.md` for the full rationale.
The hub also writes a text sheet of each calibration session, by default to
`~/Documents/SEAM/sheets` (change it with `sheet-folder = <path>` in
`~/Library/Application Support/SEAM/hub.conf`).

A source build installs it automatically, from the tree that builds the
plugins and links them into the VST3 folder (the default); a tests-only tree
or one configured with `-DSMTG_CREATE_PLUGIN_LINK=OFF` leaves the installed
copy alone. Installing from a release, copy it by hand from
`seam-ltm-<version>-macOS-all.zip`:

```bash
mkdir -p ~/Library/Application\ Support/SEAM
cp libseamhub.dylib ~/Library/Application\ Support/SEAM/
xattr -dr com.apple.quarantine ~/Library/Application\ Support/SEAM/libseamhub.dylib
```

The client looks in `~/Library/Application Support/SEAM` first and in
`/Library/Application Support/SEAM` second. Setting `SEAM_HUB_PATH`
overrides both: it then becomes the only location tried, so that an
explicitly pointed-at library is the one that loads.
When the library is missing the three plugins still load and play, and STRX
reports `hub unavailable` on its status line.

### Linux

Copy the `.vst3` bundles into a standard VST3 search path:

```bash
mkdir -p ~/.vst3
cp -R *.vst3 ~/.vst3/
```

No quarantine mechanism exists on Linux; the plugins load once your host
rescans them.

## Requirements

### VST3 SDK

The plugins depend on the [VST3 SDK](https://github.com/steinbergmedia/vst3sdk),
cloned **with submodules** alongside this repo:

```bash
git clone --recursive https://github.com/steinbergmedia/vst3sdk.git
```

> **Note:** the `--recursive` flag is essential — it pulls VSTGUI and other
> components needed for the build.

The expected directory layout is:

```
some-folder/
├── vst3sdk/       ← git clone --recursive here
└── seam-ltm/      ← this repo
```

If your SDK is elsewhere, pass the path at configure time:

```bash
cmake -B build-release -DSEAM_VST3SDK_DIR=/path/to/vst3sdk
```

### CMake

- CMake 3.25+

### macOS

- Xcode (not just Command Line Tools — the SDK cmake needs the full app)
- Tested on macOS 15 Sequoia

### Linux (Arch / Manjaro)

```bash
sudo pacman -S base-devel cmake gcc pkg-config \
    libx11 libxcb xcb-util xcb-util-cursor \
    cairo pango fontconfig freetype2 \
    libxkbcommon gtk3
```

### Linux (Debian / Ubuntu)

```bash
sudo apt install build-essential cmake pkg-config \
    libx11-dev libxcb1-dev libxcb-util-dev libxcb-cursor-dev \
    libcairo2-dev libpango1.0-dev libfontconfig1-dev libfreetype6-dev \
    libxkbcommon-dev libgtk-3-dev
```

### GCC 15 note

The VSTGUI header `iplatformtaskexecutor.h` is missing `#include <cstdint>`,
which causes a build failure on GCC 15+ (Arch, Manjaro, Fedora).
The CMake configuration **patches this automatically** at configure time —
no manual intervention needed.

## Build

### macOS

```bash
cmake -B build-release -DCMAKE_BUILD_TYPE=Release -GXcode
cmake --build build-release --config Release -j8
```

Plugins are output to `build-release/VST3/Release/` and automatically
symlinked to `~/Library/Audio/Plug-Ins/VST3/`.

### Linux

```bash
cmake -B build-release -DCMAKE_BUILD_TYPE=Release
cmake --build build-release --config Release -j$(nproc)
```

Plugins are output to `build-release/VST3/Release/`.
To install system-wide:

```bash
# Copy all .vst3 bundles to the standard VST3 path
cp -r build-release/VST3/Release/*.vst3 ~/.vst3/
```

Most Linux DAWs (Ardour, REAPER, Bitwig, Carla) scan `~/.vst3/` automatically.

## Design

### DSP
Each plugin implements its DSP in a single `processMatrix`, `processBlock`
or `processAudio` template, supporting both 32-bit and 64-bit sample formats.
The math follows the Faust reference implementations in the
[SEAM Faust libraries](https://github.com/s-e-a-m/faust-libraries) —
`seam.stereophony.lib`, `seam.ambisonics.lib`, `seam.analyzers.lib`,
`seam.linkwitz.lib`, `seam.noises.lib`, `seam.discipio.lib` and
`seam.math.lib`.
Faust is the specification and readable C++ is the deliverable: every
processor header opens with a `FAUST REFERENCE` block naming the definition
it re-implements by hand, so that a student can read the DSP from the source
in front of them.
Code shared between plugins lives in `plugins/_common/` — the Haar bank, the
quadrature designer, the FFT, the rotation matrices, the meters — and the
peer-aware message hub lives in `plugins/_common/hub/`, compiled once
into its own dylib because static state does not cross `.vst3` module
boundaries.

### GUI
All plugins share a consistent visual identity:

- Two formats decided by the control count: **S**, 300 px wide and a single
  column, up to about five fine controls; **L**, 460 px or wider and two
  columns, from about six. Height varies with content
- Zones in a fixed vertical order: HEADER, SETUP, OPS, FINE, FOOTER
- **Source Code Pro Light** monospace font throughout
- Dark background (#292c2f), light text
- Horizontal sliders with center-origin fill (bipolar rotation controls)
- SEAM logo at bottom

The window grammar is written down in [doc/style/ui-style.md](doc/style/ui-style.md),
started from `plugins/_template/`, and checked by `tools/check-uidesc.py` as
part of `ctest`.

### Architecture
Built on `SingleComponentEffect` (processor + controller in one class).
No external dependencies beyond the VST3 SDK and VSTGUI.
Cross-platform: macOS (Xcode) and Linux (GCC/Clang).

## Theory

The plugin suite covers the Blumlein &rarr; Gerzon lineage of spatial audio,
the measurement practice that a loudspeaker array needs, and one work of
live electronics:

- **Blumlein (1933)**: sum-and-difference matrix for MS stereophony
- **Gerzon (1973)**: Ambisonics as a generalization of Blumlein's principles
- **Haar transform**: orthogonal encoding of stereo/mono signals into Ambisonic B-format
- **Linkwitz (1978, 1980)**: shaped tone-burst testing, the signal LTBURST and LTGLIDE emit
- **Di Scipio**: the LAR homeostatic feedback system that DSLAR re-implements

## License

GPL-3.0 — see [LICENSE](LICENSE).

## Online documentation

The plugin suite is presented at <https://s-e-a-m.github.io/seam-ltm/>.

The single source for both this README and that page is `doc/plugins.toml`.
Edit the registry, then regenerate:

    make -C doc doc        # rewrites the tables in this README
    make -C doc publish    # regenerates the site page and copies the screenshots
    make -C doc test       # checks the registry, the README and the page

The screenshots are rendered, not taken by hand: `tools/seam-host` loads each built bundle and photographs its real editor at 2x (see `tools/README.md`).

    make -C doc shots              # renders new or rebuilt plugins into docs/img/auto/ (git-ignored)
    make -C doc promote P=<name>   # copies an approved image to docs/img/, which the site publishes

The same host takes each plugin through the checks otherwise done by hand in a DAW, and writes a report per plugin; the undisputed part gates the test suite (`seam_check_<plugin>`).

    make -C doc check              # build/check/<name>/report.md for new or rebuilt plugins (needs .venv)

The plugin tables above sit between `<!-- BEGIN plugins -->` and `<!-- END plugins -->` and are generated: edit the registry, not the tables.
Build instructions, the VST3 SDK and installation paths deliberately stay here and do not go on the site — they age with the code, and a stale copy on a website is worse than no copy.

## Author

Giuseppe Silvi — [s-e-a-m](https://github.com/s-e-a-m)
