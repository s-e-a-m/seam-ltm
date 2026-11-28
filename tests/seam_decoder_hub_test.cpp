// seam_decoder_hub.h and seam_decoder_readout.h: what a decoder says on the
// hub, and the rows of its readout (plan 3 of the hub).
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"
#include "seam_decoder_hub.h"
#include "seam_decoder_readout.h"
#include <cstring>
#include <string>

using namespace Seam;

TEST_CASE("decoder state: fields") {
    const SeamHubState s = decoder::makeDecoderState(3, 2, true, st::Body::Stone, 160.0, true, false, 80.0, 48000.0);
    CHECK(s.kind == (uint32_t)kSeamHubDecoder);
    CHECK(s.stoneId == 3);
    CHECK(s.active == 1);
    CHECK(s.sampleRate == 48000.0);
    CHECK(s.u.decoder.test == 2);
    CHECK(s.u.decoder.bypass == 1);
    CHECK(s.u.decoder.stoneOfModel == 1);
    CHECK(s.u.decoder.cutHz == 160.0);
    CHECK(s.u.decoder.commonId == 0);
    CHECK(s.u.decoder.differenceId == 0);
    CHECK(s.u.decoder.pieceOn == 1);
    CHECK(s.u.decoder.subOn == 0);
    CHECK(s.u.decoder.subHz == 80.0);
    CHECK(s._pad == 0);
    CHECK(s.u.decoder._pad == 0);
    CHECK(decoder::makeDecoderState(0, 0, false, st::Body::Mk2g, 160, false, false, 80, 48000).u.decoder.stoneOfModel == 2);
}

TEST_CASE("decoder state: carries the calibration ids") {
    const SeamHubState s = decoder::makeDecoderState(1, 0, false, st::Body::Stone, 160.0, false, false, 80.0,
                                                     48000.0, 12, 7);
    CHECK(s.u.decoder.commonId == 12);
    CHECK(s.u.decoder.differenceId == 7);
    CHECK(decoder::makeDecoderState(1, 0, false, st::Body::Stone, 160.0, false, false, 80.0, 48000.0)
              .u.decoder.commonId == 0);
}

TEST_CASE("decoder state: equal inputs give equal bytes") {
    const SeamHubState a = decoder::makeDecoderState(1, 1, false, st::Body::Mk2g, 137.5, false, true, 90.0, 96000.0);
    const SeamHubState b = decoder::makeDecoderState(1, 1, false, st::Body::Mk2g, 137.5, false, true, 90.0, 96000.0);
    CHECK(std::memcmp(&a, &b, sizeof a) == 0);
}

TEST_CASE("readout: two rows, what no control shows") {
    decoder::ReadoutValues v;
    v.cut = 160.0; v.f0 = 310.283; v.q = 0.9214; v.gainDb = -2.92; v.test = 0; v.bypass = false;
    v.body = 1; v.subOn = false; v.subHz = 80.0; v.hub = 1; v.instance = 1; v.stone = 1;
    char r[2][96];
    decoder::formatReadout(v, r);
    CHECK(std::string(r[0]) == "W BELL 310 Hz \xC2\xB7 Q 0.92 \xC2\xB7 -2.9 dB");
    CHECK(std::string(r[1]) == "NORMAL \xC2\xB7 HUB bastone#1");
    v.body = 2; v.subOn = true; v.subHz = 120.4; v.test = 2; v.bypass = true; v.stone = 0;
    decoder::formatReadout(v, r);
    CHECK(std::string(r[1]) == "TEST X \xC2\xB7 BYPASS \xC2\xB7 DIPOLE WITHOUT HIGH-PASS \xC2\xB7 HUB bastone#1 \xC2\xB7 UNDECLARED");
    v.hub = 0;
    v.test = 1;
    decoder::formatReadout(v, r);
    CHECK(std::string(r[1]) == "TEST W \xC2\xB7 BYPASS \xC2\xB7 HUB UNAVAILABLE");
    // 560 px across the window at InfoFont 11 (6.6 px a character): 84 characters.
    for (auto& row : r) CHECK(std::strlen(row) < 84);
}

TEST_CASE("readout: a calibration section in the table's cells") {
    decoder::SectionCells c = decoder::sectionCells({sections::Type::Peak, 111.4, 2.0, -6.0});
    CHECK(std::string(c.type) == "PEAK");
    CHECK(std::string(c.hz) == "111");
    CHECK(std::string(c.q) == "2.00");
    CHECK(std::string(c.db) == "-6.0");
    c = decoder::sectionCells({sections::Type::HighShelf, 16000.0, 0.707, 18.0});
    CHECK(std::string(c.type) == "HIGH SHELF");
    CHECK(std::string(c.hz) == "16000");
    CHECK(std::string(c.q) == "0.71");
    CHECK(std::string(c.db) == "+18.0");
    c = decoder::sectionCells({sections::Type::LowShelf, 65.5, 0.7, -15.0});
    CHECK(std::string(c.type) == "LOW SHELF");
    CHECK(std::string(c.hz) == "66");
}
