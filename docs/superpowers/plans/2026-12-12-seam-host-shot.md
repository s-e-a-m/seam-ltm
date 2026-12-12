# seam-host shot Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** A command-line host, `seam-host`, that loads a built `.vst3`, renders its real editor to a 2x PNG, and a Make target that keeps `docs/img/auto/` up to date incrementally.

**Architecture:** A plain macOS executable under `tools/seam-host/`, built from the SDK's `editorhost` sample but stripped to a CLI: a host core (load, instantiate, connect, defaults) kept apart from the `shot` command (off-screen window, capture, PNG).
`doc/Makefile` drives it with one pattern rule per plugin, so Make's timestamps give the incremental behaviour.

**Tech Stack:** C++17 / Objective-C++ (`.mm`), VST3 SDK hosting (`public.sdk/source/vst/hosting`, `PlugProvider`), Cocoa/AppKit, CMake (Xcode generator), Python 3 standard library for tests, GNU Make.

**Spec:** `docs/superpowers/specs/2026-12-12-seam-host-shot-design.md`

## Global Constraints

- macOS only; the target is added under `if(APPLE)`.
- No change to any file under `plugins/` (anti-goal: "Any change to plugin source to make the tool work").
- Output at 2x under the registry's existing file name (`<name>.png`), no 1x copy.
- Generated images go to `docs/img/auto/`, which is git-ignored; only `make -C doc promote P=<name>` copies into `docs/img/`.
- Default bundle source `BUNDLES ?= ../build/VST3/Release` (relative to `doc/`).
- No automatic commit or push anywhere.
- The SDK lives at `/Users/giuseppe/Documents/github/seam/sdk/vst3sdk`; configure with `-DSEAM_VST3SDK_DIR=/Users/giuseppe/Documents/github/seam/sdk/vst3sdk`. The build tree `build/` uses the Xcode generator; build with `--config Release`.
- Code, comments and docs in English; prose one sentence per line.

## Review Focus

1. **Hub side effect.** Plugins that are hub members (`ltglide`, `strx`, `multipink`, `lessness`, …) register on load and start a session sheet in the operator's folder (`~/Documents/SEAM/sheets`), exactly the problem the root `CMakeLists.txt` solves for the validator. Expected: running `seam-host` never writes into the operator's sheets. Owned by Task 2.
2. **Custom views drawn empty.** 12 plugins draw parts of their window in C++. Expected: those regions are drawn in the PNG, not left as background. Owned by Task 3 (hilbert readout crop test).
3. **Wrong size.** A capture at 1x, or including window chrome. Expected: PNG is exactly 2 × the view's `getSize` in both dimensions. Owned by Task 3.
4. **A plugin that fails to load or has no editor** must not stop `make shots` silently with a half-written PNG. Expected: non-zero exit, message naming the bundle, no output file left behind. Owned by Tasks 1 and 3.
5. **Rebuilding one plugin re-renders everything.** Expected: after one bundle is rebuilt, `make -C doc shots` renders that plugin only. Owned by Task 4.

---

### Task 1: Host core and CLI skeleton

**Files:**
- Create: `tools/seam-host/CMakeLists.txt`
- Create: `tools/seam-host/source/host_core.h`, `tools/seam-host/source/host_core.mm`
- Create: `tools/seam-host/source/main.mm`
- Create: `tools/test_seam_host.py`
- Modify: `CMakeLists.txt` (root) — `add_subdirectory(tools/seam-host)` inside `if(APPLE)`, after the plugin block
- Modify: `tests/CMakeLists.txt` — register the Python test inside the existing `if(Python3_Interpreter_FOUND)` block, only `if(APPLE AND SEAM_BUILD_PLUGINS)`

**Interfaces:**
- Produces:
  - `namespace seamhost { class HostedPlugin; }` in `host_core.h`
  - `static std::unique_ptr<HostedPlugin> HostedPlugin::load(const std::string& bundlePath, std::string& error);` — returns `nullptr` and fills `error` when the module cannot be loaded or exposes no `kVstAudioEffectClass`.
  - `Steinberg::Vst::IEditController* HostedPlugin::controller() const;`
  - `const std::string& HostedPlugin::name() const;` — the class name from the factory.
  - CLI: `seam-host shot <bundle.vst3> -o <file.png>`; exit codes `0` ok, `1` usage error, `2` load error, `3` editor/capture error. Errors go to stderr prefixed `seam-host: `.
  - Executable path in the Xcode tree: `build/bin/<Config>/seam-host` (plain executable, not an `.app` bundle).

- [ ] **Step 1: Write the failing tests** in `tools/test_seam_host.py` (stdlib `unittest` + `subprocess`; arguments: path to `seam-host`, then `--sdmx <bundle>`, `--hilbert <bundle>`, `--hilbert-uidesc <path>`, `--hub-member <bundle>` — later tasks use the rest).

```python
def test_usage_without_arguments(self):
    r = run([SEAM_HOST])
    self.assertEqual(r.returncode, 1)
    self.assertIn("usage: seam-host shot", r.stderr)

def test_missing_bundle_is_a_load_error(self):
    out = tmp / "x.png"
    r = run([SEAM_HOST, "shot", "/nonexistent.vst3", "-o", str(out)])
    self.assertEqual(r.returncode, 2)
    self.assertIn("/nonexistent.vst3", r.stderr)
    self.assertFalse(out.exists())
```

Register it in `tests/CMakeLists.txt` as `seam_host_test`, passing `$<TARGET_FILE:seam-host>` and the bundles from each plugin target's `SMTG_PLUGIN_PACKAGE_PATH` property (`sdmx`, `hilbert`, `ltglide`), plus `${CMAKE_SOURCE_DIR}/plugins/hilbert/resource/hilbert.uidesc`.

- [ ] **Step 2: Run to verify it fails**

Run: `cmake -S . -B build -DSEAM_VST3SDK_DIR=/Users/giuseppe/Documents/github/seam/sdk/vst3sdk && cmake --build build --config Release --target seam-host`
Expected: fails — target `seam-host` does not exist.

- [ ] **Step 3: Implement the target, `HostedPlugin::load`, and `main.mm` argument parsing**

Sources: `host_core.mm`, `main.mm`, plus the SDK's `public.sdk/source/vst/hosting/plugprovider.cpp` and `module_mac.mm`, compiled `-fobjc-arc` for the `.mm` files as the editorhost's `CMakeLists.txt` does; link `sdk_hosting` (or the SDK's hosting sources, whichever the SDK exposes as a target) and `-framework Cocoa`.
`load` follows `editorhost.cpp` lines 141–195: `VST3::Hosting::Module::create`, first class whose category is `kVstAudioEffectClass`, `PlugProvider(factory, classInfo, true)` (which initialises and connects component and controller and syncs the controller to the component's default state).
`shot` in this task stops after a successful load with exit `3` and the message `seam-host: shot not implemented` (Task 3 replaces it).

- [ ] **Step 4: Run to verify it passes**

Run: `cmake --build build --config Release --target seam-host && ctest --test-dir build -C Release -R seam_host_test --output-on-failure`
Expected: the two tests above PASS (later tests not yet written).

- [ ] **Step 5: Commit**

```bash
git add tools/seam-host tools/test_seam_host.py CMakeLists.txt tests/CMakeLists.txt
git commit -m "feat(seam-host): host core and CLI skeleton"
```

---

### Task 2: Keep the operator's sheets untouched

**Files:**
- Modify: `tools/seam-host/source/main.mm`
- Modify: `tools/test_seam_host.py`

**Interfaces:**
- Consumes: `HostedPlugin::load` (Task 1).
- Produces: before any module is loaded, if `SEAM_HUB_CONF` is unset or empty, `seam-host` writes `$TMPDIR/seam-host/hub.conf` containing `sheet-folder=$TMPDIR/seam-host/sheets\n` and calls `setenv("SEAM_HUB_CONF", …)`. A set `SEAM_HUB_CONF` is respected as is. (`$TMPDIR` falls back to `/tmp` when unset.)

- [ ] **Step 1: Write the failing test**

```python
def test_hub_sheet_goes_to_tmpdir_not_operator(self):
    env = {k: v for k, v in os.environ.items() if k != "SEAM_HUB_CONF"}
    env["TMPDIR"] = str(tmp)
    run([SEAM_HOST, "shot", HUB_MEMBER, "-o", str(tmp / "m.png")], env=env)
    self.assertTrue((tmp / "seam-host" / "hub.conf").exists())
    sheets = list((tmp / "seam-host" / "sheets").glob("*-seam-sheet.txt"))
    self.assertEqual(len(sheets), 1)
```

(`HUB_MEMBER` is the `ltglide` bundle. The test does not depend on `shot` succeeding: loading is enough for the member to register.)

- [ ] **Step 2: Run to verify it fails**

Run: `ctest --test-dir build -C Release -R seam_host_test --output-on-failure`
Expected: FAIL — `hub.conf` missing. Note: this red run writes one sheet into the operator's folder; delete it afterwards (the newest `*-seam-sheet.txt` in `~/Documents/SEAM/sheets`, after checking its time stamp).

If the sheet does not appear even with the conf in place, the member registers later than load (e.g. on `setActive`); then have `load` activate the component (`setActive(true)` / `setActive(false)`), as the validator does, and say so in the commit.

- [ ] **Step 3: Implement the conf fallback in `main.mm`**

- [ ] **Step 4: Run to verify it passes**

Run: `ctest --test-dir build -C Release -R seam_host_test --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add tools/seam-host/source/main.mm tools/test_seam_host.py
git commit -m "feat(seam-host): hub sheets go to TMPDIR unless SEAM_HUB_CONF is set"
```

---

### Task 3: The `shot` command

**Files:**
- Create: `tools/seam-host/source/shot.h`, `tools/seam-host/source/shot.mm`
- Modify: `tools/seam-host/source/main.mm`
- Modify: `tools/test_seam_host.py`

**Interfaces:**
- Consumes: `HostedPlugin::controller()` (Task 1).
- Produces: `int seamhost::shot(HostedPlugin& plugin, const std::string& pngPath, std::string& error);` returning the exit codes of Task 1 (`0` or `3`).

- [ ] **Step 1: Write the failing tests**

The test file gets a stdlib PNG reader (`read_png(path) -> (width, height, rows)`: IHDR, concatenated IDAT through `zlib`, the five PNG filter types, 8-bit RGB/RGBA).

```python
def test_sdmx_size_is_twice_the_view(self):
    out = tmp / "sdmx.png"
    r = run([SEAM_HOST, "shot", SDMX, "-o", str(out)])
    self.assertEqual(r.returncode, 0, r.stderr)
    w, h, _ = read_png(out)
    self.assertEqual((w, h), (600, 400))   # sdmx template size="300, 200"

def test_hilbert_readout_custom_view_is_drawn(self):
    out = tmp / "hilbert.png"
    self.assertEqual(run([SEAM_HOST, "shot", HILBERT, "-o", str(out)]).returncode, 0)
    x, y, cw, ch = absolute_rect(HILBERT_UIDESC, "HilbertReadout")  # origin summed over ancestors
    crop = pixels(out, 2*x, 2*y, 2*cw, 2*ch)
    self.assertGreater(len(set(crop)), 1)

def test_no_file_left_on_failure(self):
    out = tmp / "none.png"
    r = run([SEAM_HOST, "shot", "/nonexistent.vst3", "-o", str(out)])
    self.assertNotEqual(r.returncode, 0)
    self.assertFalse(out.exists())
```

- [ ] **Step 2: Run to verify they fail**

Run: `ctest --test-dir build -C Release -R seam_host_test --output-on-failure`
Expected: the two shot tests FAIL with exit `3`, "shot not implemented".

- [ ] **Step 3: Implement `seamhost::shot` in `shot.mm`**

`[NSApplication sharedApplication]` with activation policy `NSApplicationActivationPolicyProhibited`; `controller->createView(ViewType::kEditor)`; `getSize`; a borderless `NSWindow` placed off-screen holding an `NSView` of that size; `attached(nsview, kPlatformTypeNSView)`.
Spin the run loop for 0.25 s so timer-driven views draw once, then capture the content view with `bitmapImageRepForCachingDisplayInRect:` / `cacheDisplayInRect:toBitmapImageRep:` into an `NSBitmapImageRep` whose pixel size is 2 × the point size, and write it with `representationUsingType:NSBitmapImageFileTypePNG`.
Write to `<pngPath>.tmp` and rename on success, so a failure never leaves a PNG.
If the cached capture comes back blank for layer-backed VSTGUI views, use the VSTGUI frame instead (`renderBitmapOffscreen` in `vstgui/lib/coffscreencontext.h`, scale factor 2) — the hilbert test decides.
`removed()` and release the view before returning.

- [ ] **Step 4: Run to verify they pass, then confirm by mutation**

Run: `ctest --test-dir build -C Release -R seam_host_test --output-on-failure`
Expected: all PASS.
Mutation check: temporarily skip the 0.25 s run-loop spin or capture at 1x and confirm the size or readout test goes RED; restore.

- [ ] **Step 5: Commit**

```bash
git add tools/seam-host tools/test_seam_host.py
git commit -m "feat(seam-host): shot renders the real editor at 2x"
```

---

### Task 4: `make shots`, `make promote`, ignore rule, docs

**Files:**
- Modify: `doc/Makefile`
- Modify: `.gitignore` — add `docs/img/auto/`
- Modify: `tools/README.md` — a `seam-host` section (what it does, the hub conf fallback, exit codes)
- Modify: `doc/Makefile` header comment (Italian, like the existing one) describing `shots` and `promote`

**Interfaces:**
- Consumes: CLI from Tasks 1–3.
- Produces:
  - `SEAM_HOST ?= ../build/bin/Release/seam-host`, `BUNDLES ?= ../build/VST3/Release`
  - `PLUGINS := $(notdir $(basename $(wildcard $(BUNDLES)/*.vst3)))`
  - `shots: $(PLUGINS:%=../docs/img/auto/%.png)`
  - `.SECONDEXPANSION:` then `../docs/img/auto/%.png: $(BUNDLES)/$$*.vst3/Contents/MacOS/$$* ../plugins/$$*/resource/$$*.uidesc` → `mkdir -p` then `$(SEAM_HOST) shot $(BUNDLES)/$*.vst3 -o $@`. Secondary expansion is required: in a plain pattern rule GNU Make substitutes only the first `%` of each prerequisite, and these name the stem twice (macOS's make 3.81 supports it).
  - `promote:` requires `P`, fails with a message if `../docs/img/auto/$(P).png` is missing, else `cp` to `../docs/img/$(P).png`.
  - Both added to `.PHONY` (the pattern rule is not).

- [ ] **Step 1: First full run**

Run: `make -C doc shots`
Expected: 24 PNGs in `docs/img/auto/`, `git status` shows none of them.

- [ ] **Step 2: Incremental run**

Run: `make -C doc shots`
Expected: `Nothing to be done for 'shots'.` (or no seam-host invocation).
Run: `touch build/VST3/Release/sdmx.vst3/Contents/MacOS/sdmx && make -C doc shots`
Expected: exactly one `seam-host shot …sdmx.vst3` line.

- [ ] **Step 3: Promote**

Run: `make -C doc promote` → Expected: non-zero exit, message asking for `P=<name>`.
Run: `make -C doc promote P=sdmx` → Expected: `docs/img/sdmx.png` replaced; `git diff --stat` shows it. Restore it with `git checkout docs/img/sdmx.png` — promotion of real images is Giuseppe's call.

- [ ] **Step 4: Existing doc checks still pass**

Run: `make -C doc test && ctest --test-dir build -C Release -R "uidesc_lint|seam_host_test" --output-on-failure`
Expected: PASS.

- [ ] **Step 5: Commit**

```bash
git add doc/Makefile .gitignore tools/README.md
git commit -m "feat(doc): make shots renders editors incrementally into docs/img/auto"
```
