// seam-host — test signals: silence, sine, white, pink, impulse.
//
// SDK-free. Noise is the suite's own: white is multipink's LCG row
// (whiteNoiseRow), pink is that white through multipink's matched-Z pinking
// filter (pinkFilterBlock), so the host measures with the pink the suite
// ships. Every stream is seeded and reproducible.
//
// Levels: `dbfs` is the peak of a sine and the height of an impulse; white
// spans +-level; pink is scaled so its RMS equals the white's at the same
// level. Every channel of a run gets the same signal.
#pragma once

#include <cstdint>
#include <memory>

namespace seamhost {

struct SignalSpec {
    enum Kind { Silence, Sine, White, Pink, Impulse } kind = Silence;
    double hz = 0;
    double dbfs = -18;
    uint32_t seed = 1;
};

class Signal {
public:
    Signal(const SignalSpec& spec, double rate);
    ~Signal();
    // The next `frames` samples; successive calls continue the stream.
    void render(float* out, int frames);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace seamhost
