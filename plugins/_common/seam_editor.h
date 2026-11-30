//──────────────────────────────────────────────────────────────────────────
// SEAM-LTM · seam_editor — the editor every plugin of the suite opens.
//
// Every window has one size: its template sets minSize = maxSize
// (doc/style/ui-style.md). VSTGUI's VST3Editor answers canResize() with yes
// whatever the template says ("this can change dynamically"), and Reaper
// then lets the window's corner be dragged, leaving an empty margin
// (Giuseppe, 2026-11-30). FixedEditor says no, and holds the host to the
// size the editor already has. tools/check-uidesc.py refuses a plain
// VST3Editor anywhere under plugins/*/source.
// Written 2026-11-30 by the agent.
//──────────────────────────────────────────────────────────────────────────
#pragma once
#include "vstgui/plugin-bindings/vst3editor.h"

namespace Seam {

class FixedEditor : public VSTGUI::VST3Editor {
public:
    using VSTGUI::VST3Editor::VST3Editor;

    Steinberg::tresult PLUGIN_API canResize() override { return Steinberg::kResultFalse; }

    Steinberg::tresult PLUGIN_API checkSizeConstraint(Steinberg::ViewRect* rect) override {
        if (!rect) return Steinberg::kInvalidArgument;
        const Steinberg::ViewRect& now = getRect();   // the template's size once open
        if (now.getWidth() > 0 && now.getHeight() > 0) {
            rect->right = rect->left + now.getWidth();
            rect->bottom = rect->top + now.getHeight();
        }
        return Steinberg::kResultTrue;
    }
};

} // namespace Seam
