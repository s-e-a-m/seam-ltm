// Prints an impulse response of the decoder engine (seam_decoder.h) for the
// Faust/C++ A/B (faust-bastone-ab.sh):
//   bastone-ir-dump <body> <fc> <fs> <n> <test> <flat> <in> <face> <case> [gains]
// body 1 = S.T.ONE, 2 = S.T.OOGE mk2g; a unit impulse on ACN input <in>
// (0..3), output face <face> (0..3 = LFU, RFD, RBU, LBD). <case> is a fixed
// configuration that faust-bastone-ab.sh writes in Faust with the same values:
//   empty  every block empty, sub off
//   full   difference {peak 300 Hz Q 1.5 +2 dB}; common {low shelf 65.5 Hz
//          Q 0.7 -15 dB, peak 1516 Hz Q 2 -4 dB, high shelf 16 kHz Q 0.7
//          +6 dB}; block gains -1.5 dB (difference) and -6 dB (common); piece {peak 3150 Hz Q 4 -3 dB}; sub on at 80 Hz
// With a 10th argument `gains` it prints FLAT's two linear gains, gw and gf,
// as the engine chose them (seam_decoder_flat.h), for the A/B to pass to the
// Faust, which takes them as arguments.
// Everything is set before prepare(), which snaps it: the A/B compares the
// static chain, as the Faust describes it, not the glides.
#include "seam_decoder.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using namespace Seam;

int main(int argc, char* argv[]) {
    if (argc < 10) {
        fprintf(stderr, "usage: %s <body> <fc> <fs> <n> <test> <flat> <in> <face> <empty|full> [gains]\n", argv[0]);
        return 2;
    }
    const int body  = atoi(argv[1]);
    const double fc = atof(argv[2]);
    const double fs = atof(argv[3]);
    const int n     = atoi(argv[4]);
    const int test  = atoi(argv[5]);
    const bool byp  = atoi(argv[6]) != 0;
    const int inCh  = atoi(argv[7]);
    const int face  = atoi(argv[8]);
    const bool full = std::strcmp(argv[9], "full") == 0;
    if (test < 0 || test > 4 || inCh < 0 || inCh > 3 || face < 0 || face > 3) {
        fprintf(stderr, "test 0..4, in 0..3, face 0..3\n");
        return 2;
    }
    decoder::Engine e;
    e.setBody(body == 1 ? st::Body::Stone : st::Body::Mk2g);
    e.setCut(fc);
    e.setTest((decoder::Test)test);
    e.setBypass(byp);
    if (full) {
        using sections::Type;
        sections::Set d; d.count = 1; d.s[0] = {Type::Peak, 300.0, 1.5, 2.0}; d.gainDb = -1.5;
        sections::Set c; c.count = 3; c.gainDb = -6.0;
        c.s[0] = {Type::LowShelf, 65.5, 0.7, -15.0};
        c.s[1] = {Type::Peak, 1516.0, 2.0, -4.0};
        c.s[2] = {Type::HighShelf, 16000.0, 0.7, 6.0};
        e.setCalibration(decoder::Block::Difference, d);
        e.setCalibration(decoder::Block::Common, c);
        piece::PieceSection p; p.on = true; p.type = Type::Peak; p.hz = 3150.0; p.q = 4.0; p.gainDb = -3.0;
        e.setPiece(0, p);
        e.setSub(true, 80.0);
    }
    e.prepare(fs);
    if (argc > 10 && std::strcmp(argv[10], "gains") == 0) {
        printf("%.17g %.17g\n", e.flatGains().w, e.flatGains().f);
        return 0;
    }
    std::vector<double> buf[8];
    for (auto& b : buf) b.assign(n, 0.0);
    buf[inCh][0] = 1.0;
    const double* in[4] = {buf[0].data(), buf[1].data(), buf[2].data(), buf[3].data()};
    double* out[4] = {buf[4].data(), buf[5].data(), buf[6].data(), buf[7].data()};
    e.process(in, out, n);
    for (int k = 0; k < n; ++k) printf("%.17g\n", out[face][k]);
    return 0;
}
