// seam-host shot — render a plugin's real editor to a 2x PNG.
#pragma once

#include "host_core.h"

#include <string>

namespace seamhost {

// 0 on success; 3 (editor/capture error) with `error` filled otherwise.
// The PNG is written to `<pngPath>.tmp` and renamed, so a failure never
// leaves a partial file at `pngPath`.
int shot(HostedPlugin& plugin, const std::string& pngPath, std::string& error);

} // namespace seamhost
