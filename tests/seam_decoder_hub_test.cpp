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

TEST_CASE("decoder state: equal inputs give equal bytes") {
    const SeamHubState a = decoder::makeDecoderState(1, 1, false, st::Body::Mk2g, 137.5, false, true, 90.0, 96000.0);
    const SeamHubState b = decoder::makeDecoderState(1, 1, false, st::Body::Mk2g, 137.5, false, true, 90.0, 96000.0);
    CHECK(std::memcmp(&a, &b, sizeof a) == 0);
}

TEST_CASE("readout: the four rows") {
    decoder::ReadoutValues v;
    v.cut = 160.0; v.f0 = 310.283; v.q = 0.9214; v.gainDb = -2.92; v.test = 0; v.bypass = false;
    v.body = 1; v.subOn = false; v.subHz = 80.0; v.hub = 1; v.instance = 1; v.stone = 1;
    char r[4][96];
    decoder::formatReadout(v, r);
    CHECK(std::string(r[0]) == "W BELL 310 Hz \xC2\xB7 Q 0.92 \xC2\xB7 -2.9 dB");
    CHECK(std::string(r[1]) == "S.T.ONE \xC2\xB7 CUT 160 Hz \xC2\xB7 SUB OFF");
    CHECK(std::string(r[2]) == "NORMAL");
    CHECK(std::string(r[3]) == "HUB bastone#1 \xC2\xB7 STONE 1");
    v.body = 2; v.subOn = true; v.subHz = 120.4; v.test = 2; v.bypass = true; v.stone = 0;
    decoder::formatReadout(v, r);
    CHECK(std::string(r[1]) == "S.T.OOGE mk2g \xC2\xB7 CUT 160 Hz \xC2\xB7 SUB 120 Hz");
    CHECK(std::string(r[2]) == "TEST X \xC2\xB7 BYPASS \xC2\xB7 DIPOLE WITHOUT HIGH-PASS");
    CHECK(std::string(r[3]) == "HUB bastone#1 \xC2\xB7 STONE ? \xC2\xB7 UNDECLARED");
    v.hub = 0;
    decoder::formatReadout(v, r);
    CHECK(std::string(r[3]) == "HUB UNAVAILABLE");
    v.test = 1;
    decoder::formatReadout(v, r);
    CHECK(std::string(r[2]) == "TEST W \xC2\xB7 BYPASS");
    for (auto& row : r) CHECK(std::strlen(row) < 70);
}

TEST_CASE("readout: a calibration section") {
    char r[96];
    decoder::formatSection({sections::Type::Peak, 111.4, 2.0, -6.0}, r, sizeof r);
    CHECK(std::string(r) == "PEAK 111 Hz \xC2\xB7 Q 2.00 \xC2\xB7 -6.0 dB");
    decoder::formatSection({sections::Type::HighShelf, 16000.0, 0.707, 18.0}, r, sizeof r);
    CHECK(std::string(r) == "HIGH SHELF 16000 Hz \xC2\xB7 Q 0.71 \xC2\xB7 +18.0 dB");
    decoder::formatSection({sections::Type::LowShelf, 65.5, 0.7, -15.0}, r, sizeof r);
    CHECK(std::string(r) == "LOW SHELF 66 Hz \xC2\xB7 Q 0.70 \xC2\xB7 -15.0 dB");
}
