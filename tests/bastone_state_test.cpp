// bastone_state.h: BASTONE's parameters between threads, its append-only
// state, and the mailbox that carries a calibration to the audio thread.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "bastone_state.h"
#include "base/source/fstreamer.h"
#include "public.sdk/source/common/memorystream.h"
#include <atomic>
#include <cmath>
#include <initializer_list>
#include <thread>
#include <vector>

using namespace Seam;
using namespace Seam::bastone;
using Steinberg::IBStream;
using Steinberg::MemoryStream;

static void rewindStream(MemoryStream& s) { Steinberg::int64 p = 0; s.seek(0, IBStream::kIBSeekSet, &p); }
static void writeBlob(MemoryStream& s, const std::vector<double>& fields) {
    Steinberg::IBStreamer w(&s, kLittleEndian);
    for (double v : fields) w.writeDouble(v);
    rewindStream(s);
}

TEST_CASE("state: the blob has 248 fields") {
    CHECK(kStateFields == 248);   // plan 3's 178, then plan 4's 70
}

// Plan 4: the fit settings, the blocks' gains and the stored difference data.
TEST_CASE("bastone state: round trip of the fit fields") {
    ParamBox a;
    a.storeFitLo(80.0); a.storeFitHi(12000.0); a.storeRoom(0.0);
    sections::Set cal[2];
    cal[kCalCommon].gainDb = -7.5;
    cal[kCalDifference].gainDb = -1.0;
    FitData fd;
    fd.diffValid = true;
    fd.diff.body = 2; fd.diff.cutHz = 180.0;
    for (int i = 0; i < 31; ++i) { fd.diff.r0[i] = 0.25 * i - 3.0; fd.diff.valid[i] = (i % 3) != 0; }
    MemoryStream s;
    writeState(&s, a, cal, fd);
    rewindStream(s);
    ParamBox b; sections::Set back[2]; FitData fb;
    CHECK(readState(&s, b, back, &fb) == kStateFields);
    CHECK(b.fitLo() == 80.0); CHECK(b.fitHi() == 12000.0); CHECK(b.room() == 0.0);
    CHECK(back[kCalCommon].gainDb == -7.5);
    CHECK(back[kCalDifference].gainDb == -1.0);
    CHECK(fb.diffValid);
    CHECK(fb.diff.body == 2); CHECK(fb.diff.cutHz == 180.0);
    for (int i = 0; i < 31; ++i) {
        CHECK(fb.diff.valid[i] == ((i % 3) != 0));
        if (fb.diff.valid[i]) CHECK(fb.diff.r0[i] == 0.25 * i - 3.0);
    }
}

TEST_CASE("bastone state: a plan-3 blob of 178 keeps the new defaults") {
    ParamBox a; sections::Set cal[2];
    MemoryStream full; writeState(&full, a, cal); rewindStream(full);
    std::vector<double> v(178);
    Steinberg::IBStreamer r(&full, kLittleEndian);
    for (double& x : v) r.readDouble(x);
    MemoryStream s; writeBlob(s, v);
    ParamBox b; sections::Set back[2]; FitData fb;
    fb.diffValid = true;
    CHECK(readState(&s, b, back, &fb) == 178);
    CHECK(b.fitLo() == 63.0); CHECK(b.fitHi() == 16000.0); CHECK(b.room() == 200.0);
    CHECK(back[0].gainDb == 0.0); CHECK(back[1].gainDb == 0.0);
    CHECK_FALSE(fb.diffValid);
}

TEST_CASE("bastone state: broken fit fields are clamped") {
    std::vector<double> v(kStateFields, 0.0);
    v[0] = 160.0; v[3] = 1.0; v[6] = 80.0;
    v[178] = std::nan(""); v[179] = 1e9;       // gains: NaN -> 0, too high -> +24
    v[180] = std::nan(""); v[181] = 1e9; v[182] = -5.0;
    v[183] = 1.0; v[184] = 9.0; v[185] = 1e9;
    for (int i = 0; i < 31; ++i) { v[186 + i] = 1.0; v[217 + i] = 1.0; }
    v[186 + 4] = 75.0;                          // beyond +-60 dB: the band is dropped
    v[186 + 5] = std::nan("");
    MemoryStream s; writeBlob(s, v);
    ParamBox b; sections::Set cal[2]; FitData fb;
    readState(&s, b, cal, &fb);
    CHECK(cal[kCalCommon].gainDb == 0.0);
    CHECK(cal[kCalDifference].gainDb == 24.0);
    CHECK(b.fitLo() == 63.0); CHECK(b.fitHi() == 20000.0); CHECK(b.room() == 0.0);
    CHECK(fb.diffValid);
    CHECK(fb.diff.body == 1); CHECK(fb.diff.cutHz == kCutMax);
    CHECK(fb.diff.valid[3] == 1); CHECK(fb.diff.valid[4] == 0); CHECK(fb.diff.valid[5] == 0);
}


TEST_CASE("state: round trip") {
    ParamBox a;
    a.storeCut(200.0); a.storeTest(decoder::Test::Y); a.storeBypass(true);
    a.storeBody(st::Body::Mk2g); a.storeStone(5); a.storeSubOn(true); a.storeSubHz(120.0);
    a.storeTap(decoder::Tap::Matrix);
    for (int i = 0; i < piece::kSections; ++i) {
        piece::PieceSection p; p.on = (i % 2) == 0; p.type = (sections::Type)(1 + i % 3);
        p.hz = 100.0 * (i + 1); p.q = 0.5 + i; p.gainDb = -6.0 + i;
        a.storePiece(i, p);
    }
    sections::Set cal[2];
    cal[kCalDifference].count = 1; cal[kCalDifference].s[0] = {sections::Type::Peak, 300.0, 1.5, 2.0};
    cal[kCalCommon].count = 2;
    cal[kCalCommon].s[0] = {sections::Type::LowShelf, 65.5, 0.7, -15.0};
    cal[kCalCommon].s[1] = {sections::Type::HighShelf, 16000.0, 0.7, 6.0};
    MemoryStream s;
    writeState(&s, a, cal);
    rewindStream(s);
    ParamBox b; sections::Set back[2];
    CHECK(readState(&s, b, back) == kStateFields);
    CHECK(b.cut() == 200.0); CHECK(b.test() == decoder::Test::Y); CHECK(b.bypass());
    CHECK(b.body() == st::Body::Mk2g); CHECK(b.stone() == 5); CHECK(b.subOn()); CHECK(b.subHz() == 120.0);
    CHECK(b.tap() == decoder::Tap::Matrix);
    for (int i = 0; i < piece::kSections; ++i) {
        const piece::PieceSection p = b.piece(i);
        CHECK(p.on == ((i % 2) == 0)); CHECK((int)p.type == 1 + i % 3);
        CHECK(p.hz == 100.0 * (i + 1)); CHECK(p.q == 0.5 + i); CHECK(p.gainDb == -6.0 + i);
    }
    CHECK(back[kCalDifference].count == 1); CHECK(back[kCalDifference].s[0].hz == 300.0);
    CHECK(back[kCalCommon].count == 2); CHECK(back[kCalCommon].s[1].type == sections::Type::HighShelf);
}

TEST_CASE("state: BASTOOGE's three doubles are read as cut, test, bypass") {
    MemoryStream s; writeBlob(s, {250.0, 2.0, 1.0});
    ParamBox b; sections::Set cal[2];
    CHECK(readState(&s, b, cal) == 3);
    CHECK(b.cut() == 250.0); CHECK(b.test() == decoder::Test::X); CHECK(b.bypass());
    CHECK(b.body() == st::Body::Stone); CHECK(b.stone() == 0); CHECK_FALSE(b.subOn());
    CHECK(b.subHz() == subhp::kHzDefault); CHECK(b.tap() == decoder::Tap::Input);
    CHECK_FALSE(b.piece(0).on); CHECK(b.piece(3).hz == piece::kDefaultHz[3]);
    CHECK(cal[0].count == 0); CHECK(cal[1].count == 0);
}

TEST_CASE("state: values clamped, NaN restores the default") {
    std::vector<double> v(kStateFields, std::nan(""));
    v[0] = 999.0;   // cut
    v[1] = 9.0;     // test
    v[3] = 7.0;     // body
    v[4] = 12.0;    // stone
    v[6] = 1.0;     // sub Hz
    MemoryStream s; writeBlob(s, v);
    ParamBox b; sections::Set cal[2];
    readState(&s, b, cal);
    CHECK(b.cut() == 250.0); CHECK(b.test() == decoder::Test::Normal);
    CHECK(b.body() == st::Body::Stone); CHECK(b.stone() == 0); CHECK(b.subHz() == subhp::kHzMin);
    CHECK(b.piece(0).hz == piece::kDefaultHz[0]);
    CHECK(cal[0].count == 0); CHECK(cal[1].count == 0);
}

TEST_CASE("state: a broken calibration is sanitized") {
    std::vector<double> v(kStateFields, 0.0);
    v[0] = 160.0; v[3] = 1.0; v[6] = 80.0;
    for (int i = 0; i < piece::kSections; ++i) { v[8 + 5 * i + 1] = 1; v[8 + 5 * i + 2] = 1000; v[8 + 5 * i + 3] = 1; }
    const int d = 8 + 40;            // difference block
    v[d] = 40.0;                     // count beyond 16
    for (int k = 0; k < 16; ++k) { v[d + 1 + 4 * k] = 1; v[d + 2 + 4 * k] = 100.0 + k; v[d + 3 + 4 * k] = 1.0; v[d + 4 + 4 * k] = 1.0; }
    v[d + 2 + 4 * 3] = std::nan("");  // section 3: NaN hz
    v[d + 1 + 4 * 5] = 7.0;           // section 5: type 7
    MemoryStream s; writeBlob(s, v);
    ParamBox b; sections::Set cal[2];
    readState(&s, b, cal);
    REQUIRE(cal[kCalDifference].count == 14);
    CHECK(cal[kCalDifference].s[3].hz == 104.0);
    CHECK(cal[kCalDifference].s[4].hz == 106.0);
}

// Every field of a published pair encodes the same counter k, inside the
// ranges sanitize() keeps (publish sanitizes), so a pair mixed from two
// publications shows as fields that disagree.
static sections::Section encode(int k) {
    return {sections::Type::Peak, 10.0 + 0.1 * k, 0.1 + 0.1 * (k % 190), -24.0 + (k % 48)};
}
static int decodeK(const sections::Section& x) { return (int)std::lround((x.hz - 10.0) * 10.0); }

TEST_CASE("calibration mailbox: no torn set") {
    const int kLast = 200000;
    CalMailbox box;
    std::atomic<bool> done{false};
    std::thread writer([&] {
        for (int k = 1; k <= kLast; ++k) {
            sections::Set s[2];
            for (int b = 0; b < 2; ++b) {
                s[b].count = 1 + k % 16;
                for (int i = 0; i < s[b].count; ++i) s[b].s[i] = encode(k);
            }
            box.publish(s);
        }
        done = true;
    });
    long taken = 0, torn = 0;
    int last = 0;
    while (!done.load() || taken < 10) {
        sections::Set s[2];
        if (!box.take(s)) continue;
        ++taken;
        const int k = decodeK(s[0].s[0]);
        if (k < last) ++torn;   // never older than what was already taken
        last = k;
        const sections::Section e = encode(k);
        for (int b = 0; b < 2; ++b) {
            if (s[b].count != 1 + k % 16) ++torn;
            for (int i = 0; i < s[b].count; ++i)
                if (s[b].s[i].hz != e.hz || s[b].s[i].q != e.q || s[b].s[i].gainDb != e.gainDb) ++torn;
        }
    }
    writer.join();
    sections::Set s[2];
    if (box.take(s)) last = decodeK(s[0].s[0]);
    CHECK(torn == 0);
    CHECK(taken > 0);
    CHECK(last == kLast);
}

// #23: a fresh instance has no valid fit, yet its fit fields must read back
// as written, or save -> load -> save differs (seam-host's state-roundtrip).
TEST_CASE("state: a fresh instance's save, load, save is byte-identical") {
    CHECK(FitData{}.diff.body == 1);
    CHECK(FitData{}.diff.cutHz == kCutDefault);
    ParamBox a; sections::Set cal[2]; FitData fd;
    MemoryStream s1; writeState(&s1, a, cal, fd); rewindStream(s1);
    ParamBox b; sections::Set back[2]; FitData fb;
    CHECK(readState(&s1, b, back, &fb) == kStateFields);
    MemoryStream s2; writeState(&s2, b, back, fb);
    Steinberg::int64 n1 = 0, n2 = 0;
    s1.seek(0, IBStream::kIBSeekEnd, &n1); s2.seek(0, IBStream::kIBSeekEnd, &n2);
    REQUIRE(n1 == n2);
    const char* p1 = s1.getData(); const char* p2 = s2.getData();
    int firstDiff = -1;
    for (Steinberg::int64 i = 0; i < n1; ++i) if (p1[i] != p2[i]) { firstDiff = (int)i; break; }
    CHECK(firstDiff == -1);
}
