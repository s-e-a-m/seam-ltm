# seam-host — first step: automatic editor screenshots

Date: 2026-12-12.
Status: design, awaiting approval.

## Intent

Taking screenshots of the plugin windows in Reaper is the one slow, step-by-step chore left in the suite's workflow.
The screenshots serve two purposes only: discussing an interface together, and illustrating the documentation and the web page.
Neither needs a DAW: a rendered image of the real editor is enough.
Behaviour and the correctness of the process stay with Giuseppe, in Reaper, and this tool does not touch them.

`seam-host` is also the first step towards the analysis host discussed long ago in [#6](https://github.com/s-e-a-m/seam-ltm/issues/6) (signal generators, phase/group-delay/spectrum/null tests, XY scope).
Loading a `.vst3`, instantiating it and reading its parameters is the same groundwork whether the next thing is photographing the editor or pushing a sweep through the processor.

## Goals

- One command renders the real editor of a built plugin, custom views included, to PNG.
- A Make target renders the whole suite, and on later runs re-renders only the plugins whose build changed.
- Generated images land in `docs/img/auto/`, apart from the published ones, until Giuseppe has checked them.

## Non-goals

- No audio processing, signal generation or analysis: that is #6, to be re-scoped in a discussion after this step (much has changed since, the hub above all).
- No hub integration yet; seeing the hub from inside the host is a topic for that discussion.
- No automatic promotion to `docs/img/`, no automatic commit or push.
- No Windows/Linux support.

## Anti-goals

- A screenshot that differs from what Reaper shows (empty custom views, wrong defaults, wrong size) is a failure even if a PNG is written.
- Re-rendering and re-committing all twenty-four images every time one plugin is rebuilt.
- Any change to plugin source to make the tool work.

## Approaches

- **A — a small host loading the real `.vst3` (chosen).**
  Built from the SDK's `public.sdk/samples/vst-hosting/editorhost`: load the bundle, create processor and controller, `createView`, attach it to a hidden window, capture.
  It shows exactly the window Reaper shows, custom views included (12 of the 24 plugins have them), without touching plugin code.
  macOS-bound, which is where the suite is built.
  Meters appear at rest, as when a plugin opens on silence.
- **B — render from the `.uidesc`, relinking each plugin's custom views.**
  Runs without built bundles and could join ctest, but every plugin with custom views needs hand wiring, and the result can drift from the real window.
  Rejected for that drift.
- **C — driving Reaper with screen captures.**
  Slow and fragile: the chore itself, automated badly.
  Rejected.

Within A, a screenshot-only tool was also rejected: the loading groundwork is kept apart from the `shot` command so that #6's commands later sit on the same core instead of a rewrite.

## Design

- **Location:** `tools/seam-host/`, its own CMake target in the root build (it needs the SDK and VSTGUI, like the plugins).
- **Core** (`host_core.{h,cpp}`): load a bundle, find its audio-effect class, instantiate processor and controller, connect them, apply default parameter values.
- **Command** `seam-host shot <bundle.vst3> -o <file.png>`: open the editor in an off-screen window at its natural size, capture it, write the PNG.
  Exit non-zero, with a message, if the bundle has no editor or the capture is empty.
- **Make:** in `doc/Makefile`, a target `shots` with one pattern rule per plugin: `docs/img/auto/<name>.png` depends on the bundle's binary (`<name>.vst3/Contents/MacOS/<name>`) and on the plugin's `.uidesc`.
  Make's own timestamps give the incremental behaviour: the first run renders everything, later runs only what was rebuilt or is new.
  The bundle folder is a variable, `BUNDLES ?= ../build/VST3/Release`.
- **Promotion:** `make -C doc promote P=<name>` copies `docs/img/auto/<name>.png` to `docs/img/<name>.png`, run by hand once the image is checked.
  `docs/img/auto/` is git-ignored: the shared first look happens locally, and only promoted images are committed.
- **Documentation:** a section in `tools/README.md` for `seam-host`, and a line in `doc/` describing `shots` and `promote`.

## Calls made by Claude (to check)

- Output at 2x (Retina) under the registry's existing file name, so `plugins.toml` and `publish.py` need no change; a 1x copy is not produced.
- `docs/img/auto/` git-ignored rather than committed.
- Release bundles as the default source (the user-folder symlink belongs to the last build; see the release notes).

## Left to the builder

- How the capture is done on macOS (VSTGUI offscreen `renderBitmapOffscreen` on the frame, or a window snapshot), as long as custom views render.
- Whether the host needs a minimal run loop for views that draw on a timer.
