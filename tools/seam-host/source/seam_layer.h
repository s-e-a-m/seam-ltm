// seam-host — the SEAM layer: what `check` may know only about our plugins.
//
// The core never depends on these facts (roadmap: others' plugins go
// through the same checks). They switch on when the factory vendor is SEAM.
#pragma once

#include "host_core.h"

#include <ctime>
#include <optional>
#include <string>

namespace seamhost {

bool isSeam(const PluginModule& module);

// The POWER parameter of the suite's UI standard (doc/style/ui-style.md),
// found by its title. "On means sounding": off is silence, not a bypass.
std::optional<Steinberg::Vst::ParamID> powerParam(const Instance& instance);

// Copies the hub sheets written since `since` from the folder the per-run
// hub conf names (SEAM_HUB_CONF, set by seam-host) into `<outDir>/hub/`.
// Returns how many were copied.
int collectHubSheets(const std::string& outDir, std::time_t since);

} // namespace seamhost
