// SEAM-LTM · grappolo_export — the proof, beside a measurement, that the
// microphones were matched. Plain text, read by the operator first.
#pragma once
#include "grappolo_view.h"

#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <system_error>

namespace Seam { namespace grappolo {

struct SaveContext {
    std::tm when{};
    double  sampleRate = 48000.0;
    Target  target{-23.0, Origin::ManualChosen, "manual"};
    double  splDbC = 0.0;
};

inline std::string formatTable(const Snapshot& s, const Board& b, const SaveContext& c) {
    char stamp[32] = "", line[256];
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", &c.when);
    std::string out = "# SEAM grappolo - microphones matched in a cluster\n";
    auto add = [&](const char* format, auto... args) {
        std::snprintf(line, sizeof line, format, args...);
        out += line;
    };
    add("saved:        %s\n", stamp);
    add("sample-rate:  %.0f Hz\n", c.sampleRate);
    add("target:       %.1f dBFS (%s)\n", tenth(c.target.db), c.target.text.c_str());
    if (c.splDbC > 0.0) {
        const std::string full = fullScaleText(b, c.target.db, c.splDbC);
        add("sound level:  %.1f dB(C)%s%s\n", c.splDbC, full.empty() ? "" : ", ", full.c_str());
    } else {
        out += "sound level:  not given\n";
    }
    add("observed:     %.1f s\n", s.seconds);
    out += "\nposition:     \nnote:         \n\n";

    if (s.seconds < kSettleSec) {
        add("# NOT SETTLED. Saved before %.0f seconds of signal: there are no rows because\n"
            "# there are no readings yet.\n", kSettleSec);
        return out;
    }

    out += "# level_db: broadband RMS, dBFS. diff_db: over microphone 1, 250 Hz - 2 kHz;\n"
           "# positive means the microphone reads high, so its gain goes DOWN.\n"
           "mic  level_db  diff_db  polarity  note\n";
    for (int i = 0; i < b.count; ++i) {
        const Cell& cell = b.cell[i];
        const bool read = !cell.number.empty();
        char level[16] = "-";
        if (read) std::snprintf(level, sizeof level, "%.1f", tenth(s.mic[i].levelDb));
        const char* diff = !read ? "-" : i == 0 ? "ref" : cell.number.c_str();
        const char* polarity = cell.polarity == Polarity::Same     ? "same"
                             : cell.polarity == Polarity::Inverted ? "inverted"
                             : cell.polarity == Polarity::Opposed  ? "opposed" : "?";
        if (cell.note.empty())
            add("%-3d  %8s  %7s  %s\n", i + 1, level, diff, polarity);
        else
            add("%-3d  %8s  %7s  %-8s  %s\n", i + 1, level, diff, polarity, cell.note.c_str());
    }
    return out;
}

// <dir>/YYYY-MM-DD-HHMMSS-grappolo.txt. The folder is created when only it is
// missing; when its parent is missing the volume is not mounted, and nothing
// is made up in its place.
inline bool writeTable(const std::string& dir, const Snapshot& s, const Board& b,
                       const SaveContext& c, std::string* pathOut, std::string* error) {
    if (!(s.seconds > 0.0)) {
        if (error) *error = "no audio: nothing saved";
        return false;
    }
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) fs::create_directory(dir, ec);   // one level only
    if (!fs::is_directory(dir, ec)) {
        if (error) *error = "cannot write to " + dir + " - volume not mounted?";
        return false;
    }
    char stamp[32] = "";
    std::strftime(stamp, sizeof stamp, "%Y-%m-%d-%H%M%S", &c.when);
    FILE* f = nullptr;
    std::string path;
    for (int k = 1; !f && k <= 9; ++k) {   // "x": never over an existing file
        path = dir + "/" + stamp + "-grappolo" + (k > 1 ? "-" + std::to_string(k) : "") + ".txt";
        f = std::fopen(path.c_str(), "wbx");
    }
    if (!f) {
        if (error) *error = "cannot write to " + dir;
        return false;
    }
    const std::string text = formatTable(s, b, c);
    const bool wrote  = std::fwrite(text.data(), 1, text.size(), f) == text.size();
    const bool closed = std::fclose(f) == 0;
    if (!wrote || !closed) {
        if (error) *error = "short write to " + path;
        return false;
    }
    if (pathOut) *pathOut = path;
    return true;
}

}} // namespace Seam::grappolo
