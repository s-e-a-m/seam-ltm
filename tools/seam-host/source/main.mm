// seam-host — the suite's command-line host.
//
//   seam-host shot <bundle.vst3> -o <file.png>
//   seam-host check <bundle.vst3> -o <dir> [--scenarios <dir>] [--gate]
//
// Exit codes: 0 ok, 1 usage or scenario error, 2 load error, 3 editor/
// capture error, 4 the check's gate does not hold.
// Errors go to stderr, prefixed "seam-host: ".
#include "check.h"
#include "host_core.h"
#include "shot.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <unistd.h>

namespace {

constexpr int kOk = 0, kUsage = 1, kLoad = 2, kEditor = 3, kGate = 4;

int usage() {
    std::fprintf(stderr,
                 "usage: seam-host shot <bundle.vst3> -o <file.png>\n"
                 "       seam-host check <bundle.vst3> -o <dir> [--scenarios <dir>] [--gate]\n");
    return kUsage;
}

int fail(int code, const std::string& message) {
    std::fprintf(stderr, "seam-host: %s\n", message.c_str());
    return code;
}

// Plugins that join libseamhub start a session sheet when they activate,
// in the operator's sheet folder unless SEAM_HUB_CONF names another conf
// (plugins/_common/hub/seam_hub.cpp). A screenshot run is not a session:
// unless the caller chose a conf, seam-host writes its own and sends the
// sheets beside it. The directory is new for every run ($TMPDIR/
// seam-host.XXXXXX): the hub re-reads its conf at every sheet start and
// falls back to the operator's folder on an empty one, so a conf shared by
// concurrent runs (make -j) could be read while another run rewrites it.
// Must run before any module is loaded.
bool isolateHubSheets(std::string& error) {
    if (const char* c = std::getenv("SEAM_HUB_CONF"); c && *c)
        return true;
    std::string tmp = "/tmp";
    if (const char* t = std::getenv("TMPDIR"); t && *t)
        tmp = t;
    while (tmp.size() > 1 && tmp.back() == '/')
        tmp.pop_back();
    std::string pattern = tmp + "/seam-host.XXXXXX";
    if (!mkdtemp(pattern.data())) {
        error = "cannot create a directory under " + tmp;
        return false;
    }
    const std::string conf = pattern + "/hub.conf";
    std::ofstream f(conf, std::ios::trunc);
    f << "sheet-folder=" << pattern << "/sheets\n";
    f.close();
    if (!f) {
        error = "cannot write " + conf;
        return false;
    }
    setenv("SEAM_HUB_CONF", conf.c_str(), 1);
    return true;
}

} // namespace

int runCheck(int argc, char* argv[]) {
    seamhost::CheckOptions o;
#ifdef SEAM_HOST_SCENARIOS
    o.scenarioDir = SEAM_HOST_SCENARIOS;
#endif
    if (argc < 3)
        return usage();
    o.bundle = argv[2];
    for (int k = 3; k < argc; ++k) {
        const std::string a = argv[k];
        if (a == "-o" && k + 1 < argc)
            o.outDir = argv[++k];
        else if (a == "--scenarios" && k + 1 < argc)
            o.scenarioDir = argv[++k];
        else if (a == "--gate")
            o.gateOnly = true;
        else
            return usage();
    }
    if (o.outDir.empty() || o.scenarioDir.empty())
        return usage();
    // A hidden option for the mutation tests: a fault injected on purpose
    // must turn the gate red (tools/test_seam_host.py).
    if (const char* f = std::getenv("SEAM_HOST_FAULT"))
        o.faults.name = f;

    std::string error;
    if (!isolateHubSheets(error))
        return fail(kLoad, error);
    const int code = seamhost::check(o, error);
    if (code == kUsage || code == kLoad)
        return fail(code, error);
    return code;
}

int main(int argc, char* argv[]) {
    if (argc >= 2 && std::strcmp(argv[1], "check") == 0)
        return runCheck(argc, argv);
    if (argc != 5 || std::strcmp(argv[1], "shot") != 0 || std::strcmp(argv[3], "-o") != 0)
        return usage();
    const std::string bundle = argv[2];
    const std::string png = argv[4];

    std::string error;
    if (!isolateHubSheets(error))
        return fail(kLoad, error);
    auto module = seamhost::PluginModule::load(bundle, error);
    if (!module)
        return fail(kLoad, error);
    auto plugin = module->create(error);
    if (!plugin)
        return fail(kLoad, error);
    // Activate, as a DAW does as soon as a plugin sits on a track: some
    // members of the suite only take their place (libseamhub registration,
    // instance numbers) in setActive(true), and their windows show it.
    // No audio is processed. 48 kHz / 512 is an arbitrary, ordinary setup.
    plugin->setup(48000.0, 512);
    plugin->setActive(true);

    const int code = seamhost::shot(*plugin, png, error);
    return code == kOk ? kOk : fail(code, error);
}
