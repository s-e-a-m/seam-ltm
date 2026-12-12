// seam-host — the suite's command-line host.
//
//   seam-host shot <bundle.vst3> -o <file.png>
//
// Exit codes: 0 ok, 1 usage error, 2 load error, 3 editor/capture error.
// Errors go to stderr, prefixed "seam-host: ".
#include "host_core.h"

#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr int kOk = 0, kUsage = 1, kLoad = 2, kEditor = 3;

int usage() {
    std::fprintf(stderr, "usage: seam-host shot <bundle.vst3> -o <file.png>\n");
    return kUsage;
}

int fail(int code, const std::string& message) {
    std::fprintf(stderr, "seam-host: %s\n", message.c_str());
    return code;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 5 || std::strcmp(argv[1], "shot") != 0 || std::strcmp(argv[3], "-o") != 0)
        return usage();
    const std::string bundle = argv[2];
    const std::string png = argv[4];

    std::string error;
    auto plugin = seamhost::HostedPlugin::load(bundle, error);
    if (!plugin)
        return fail(kLoad, error);

    (void)png;
    (void)kOk;
    return fail(kEditor, "shot not implemented");
}
