// GRAPPOLO's file: what it says, where it goes, and when it refuses.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "grappolo_export.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace Seam::grappolo;
namespace fs = std::filesystem;

namespace {

Snapshot equal(double seconds = 20.0) {
    Snapshot s;
    s.seconds = seconds;
    s.sampleRate = 96000.0;
    for (auto& m : s.mic) {
        m.levelDb = -23.0; m.corr = 1.0;
        m.present = true; m.silent = false;
    }
    s.mic[1].diffDb = 0.4;
    s.mic[2].corr = -0.99;
    return s;
}

SaveContext context() {
    SaveContext c;
    c.when.tm_year = 126; c.when.tm_mon = 11; c.when.tm_mday = 29;
    c.when.tm_hour = 18;  c.when.tm_min = 5;  c.when.tm_sec = 7;
    c.sampleRate = 96000.0;
    c.target = {-23.0, Origin::Hub, "multipink#1"};
    c.splDbC = 90.0;
    return c;
}

bool has(const std::string& text, const std::string& what) { return text.find(what) != std::string::npos; }

struct TempDir {
    fs::path path;
    TempDir() {
        std::string t = (fs::temp_directory_path() / "grappoloXXXXXX").string();
        path = ::mkdtemp(t.data());
    }
    ~TempDir() { fs::remove_all(path); }
};

} // namespace

TEST_CASE("the file says when, how and what") {
    const Snapshot s = equal();
    const std::string t = formatTable(s, makeBoard(s, 4, -23.0), context());
    CAPTURE(t);
    CHECK(has(t, "saved:        2026-12-29 18:05:07\n"));
    CHECK(has(t, "sample-rate:  96000 Hz\n"));
    CHECK(has(t, "target:       -23.0 dBFS (multipink#1)\n"));
    CHECK(has(t, "sound level:  90.0 dB(C), 0 dBFS = 113 dB(C)\n"));
    CHECK(has(t, "mic  level_db  diff_db  polarity  note\n"));
    CHECK(has(t, "1       -23.0      ref  same\n"));
    CHECK(has(t, "2       -23.0     +0.4  same\n"));
    CHECK(has(t, "3       -23.0      0.0  inverted  INVERTED\n"));
    CHECK_FALSE(has(t, "\n5 "));   // four microphones, four rows
}

TEST_CASE("the sound level not given") {
    const Snapshot s = equal();
    SaveContext c = context();
    c.splDbC = 0.0;
    CHECK(has(formatTable(s, makeBoard(s, 4, -23.0), c), "sound level:  not given\n"));
}

TEST_CASE("a microphone without a reading has no number in the file") {
    Snapshot s = equal();
    s.mic[3].silent = true;
    CHECK(has(formatTable(s, makeBoard(s, 4, -23.0), context()), "4           -        -  ?         no signal\n"));
}

TEST_CASE("the file does not state a full scale that is not true") {
    Snapshot s = equal();
    s.mic[0].levelDb = -30.0;
    CHECK(has(formatTable(s, makeBoard(s, 4, -23.0), context()),
              "sound level:  90.0 dB(C), 0 dBFS: mic 1 not at target\n"));
}

TEST_CASE("with no audio nothing is written") {
    TempDir d;
    const Snapshot s;
    std::string path, error;
    CHECK_FALSE(writeTable(d.path.string(), s, makeBoard(s, 4, -23.0), context(), &path, &error));
    CHECK(error == "no audio: nothing saved");
    CHECK(fs::is_empty(d.path));
}

TEST_CASE("before ten seconds there are no rows") {
    const Snapshot s = equal(5.0);
    const std::string t = formatTable(s, makeBoard(s, 4, -23.0), context());
    CHECK(has(t, "# NOT SETTLED"));
    CHECK_FALSE(has(t, "mic  level_db"));
}

TEST_CASE("the file is written, and a second one in the same second too") {
    TempDir d;
    const Snapshot s = equal();
    const Board b = makeBoard(s, 4, -23.0);
    std::string path, error;
    REQUIRE(writeTable(d.path.string(), s, b, context(), &path, &error));
    CHECK(path == (d.path / "2026-12-29-180507-grappolo.txt").string());
    std::ifstream f(path);
    std::stringstream read;
    read << f.rdbuf();
    CHECK(read.str() == formatTable(s, b, context()));
    REQUIRE(writeTable(d.path.string(), s, b, context(), &path, &error));
    CHECK(path == (d.path / "2026-12-29-180507-grappolo-2.txt").string());
}

TEST_CASE("the folder is created, one level only") {
    TempDir d;
    const Snapshot s = equal();
    const Board b = makeBoard(s, 4, -23.0);
    std::string path, error;
    CHECK(writeTable((d.path / "grappolo").string(), s, b, context(), &path, &error));
    CHECK(fs::exists(path));

    // The volume is not mounted: nothing is made up in its place.
    const std::string missing = (d.path / "NotMounted" / "grappolo").string();
    path.clear();
    CHECK_FALSE(writeTable(missing, s, b, context(), &path, &error));
    CHECK(has(error, missing));
    CHECK(path.empty());
    CHECK_FALSE(fs::exists(d.path / "NotMounted"));
}
