// seam-host — the suite's command-line host.
//
//   seam-host shot <bundle.vst3> -o <file.png>
//
// Exit codes: 0 ok, 1 usage error, 2 load error, 3 editor/capture error.
// Errors go to stderr, prefixed "seam-host: ".
#include "host_core.h"
#include "shot.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/stat.h>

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

// Plugins that join libseamhub start a session sheet when they activate,
// in the operator's sheet folder unless SEAM_HUB_CONF names another conf
// (plugins/_common/hub/seam_hub.cpp). A screenshot run is not a session:
// unless the caller chose a conf, seam-host writes its own under $TMPDIR
// and sends the sheets there. Must run before any module is loaded.
bool isolateHubSheets(std::string& error) {
    if (const char* c = std::getenv("SEAM_HUB_CONF"); c && *c)
        return true;
    std::string tmp = "/tmp";
    if (const char* t = std::getenv("TMPDIR"); t && *t)
        tmp = t;
    while (tmp.size() > 1 && tmp.back() == '/')
        tmp.pop_back();
    const std::string dir = tmp + "/seam-host";
    const std::string conf = dir + "/hub.conf";
    mkdir(dir.c_str(), 0755);
    std::ofstream f(conf, std::ios::trunc);
    f << "sheet-folder=" << dir << "/sheets\n";
    f.close();
    if (!f) {
        error = "cannot write " + conf;
        return false;
    }
    setenv("SEAM_HUB_CONF", conf.c_str(), 1);
    return true;
}

} // namespace

int main(int argc, char* argv[]) {
    if (argc != 5 || std::strcmp(argv[1], "shot") != 0 || std::strcmp(argv[3], "-o") != 0)
        return usage();
    const std::string bundle = argv[2];
    const std::string png = argv[4];

    std::string error;
    if (!isolateHubSheets(error))
        return fail(kLoad, error);
    auto plugin = seamhost::HostedPlugin::load(bundle, error);
    if (!plugin)
        return fail(kLoad, error);

    const int code = seamhost::shot(*plugin, png, error);
    return code == kOk ? kOk : fail(code, error);
}
