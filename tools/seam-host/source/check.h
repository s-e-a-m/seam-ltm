// seam-host check — run scenarios on a plugin, judge the gate, write the record.
//
//   seam-host check <bundle.vst3> -o <dir> [--scenarios <dir>] [--gate]
//
// Writes <dir>/check.json and WAV excerpts (run and reference around each
// gesture). The layout of check.json is documented in tools/README.md.
#pragma once

#include "engine.h"

#include <string>

namespace seamhost {

struct CheckOptions {
    std::string bundle, outDir, scenarioDir;
    bool gateOnly = false;
    Faults faults;
};

// 0 when the gate holds, 4 when it does not, 1 for a scenario error,
// 2 when the plugin cannot be loaded; `error` says why for 1 and 2.
int check(const CheckOptions& options, std::string& error);

} // namespace seamhost
