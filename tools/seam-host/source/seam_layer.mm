// seam-host — the SEAM layer. See seam_layer.h.
#include "seam_layer.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace seamhost {

bool isSeam(const PluginModule& module) { return module.vendor() == "SEAM"; }

std::optional<Steinberg::Vst::ParamID> powerParam(const Instance& instance) {
    for (auto& p : instance.params())
        if (p.title == "Power")
            return p.id;
    return std::nullopt;
}

int collectHubSheets(const std::string& outDir, std::time_t since) {
    const char* conf = std::getenv("SEAM_HUB_CONF");
    if (!conf || !*conf)
        return 0;
    std::ifstream f(conf);
    std::string line, folder;
    while (std::getline(f, line))
        if (line.rfind("sheet-folder=", 0) == 0)
            folder = line.substr(13);
    std::error_code ec;
    if (folder.empty() || !fs::is_directory(folder, ec))
        return 0;
    int copied = 0;
    const fs::path dest = fs::path(outDir) / "hub";
    for (auto& e : fs::directory_iterator(folder, ec)) {
        if (!e.is_regular_file(ec))
            continue;
        const auto t = fs::last_write_time(e.path(), ec);
        const auto sys = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
            t - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
        if (std::chrono::system_clock::to_time_t(sys) + 1 < since)
            continue;
        fs::create_directories(dest, ec);
        fs::copy_file(e.path(), dest / e.path().filename(), fs::copy_options::overwrite_existing, ec);
        if (!ec)
            ++copied;
    }
    return copied;
}

} // namespace seamhost
