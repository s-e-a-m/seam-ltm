// seam-host — test signals. See signals.h.
#include "signals.h"

#include "multipink_pink.h"

#include <cmath>
#include <vector>

namespace seamhost {

struct Signal::Impl {
    SignalSpec spec;
    double rate = 48000;
    double amp = 0;
    double pinkScale = 1;
    uint64_t n = 0;
    uint32_t state = 0;
    Seam::multipink::PinkDesign design;
    std::vector<float> pinkState;
};

Signal::Signal(const SignalSpec& spec, double rate) : impl(std::make_unique<Impl>()) {
    impl->spec = spec;
    impl->rate = rate;
    impl->amp = std::pow(10.0, spec.dbfs / 20.0);
    impl->state = spec.seed;
    if (spec.kind == SignalSpec::Pink) {
        impl->design.design(rate);
        impl->pinkState.assign(size_t(Seam::multipink::PinkDesign::kMaxSections), 0.0f);
        // Pink's RMS equals white's at the same level.
        impl->pinkScale = std::pow(10.0, -impl->design.rmsGainDb() / 20.0);
    }
}

Signal::~Signal() = default;

void Signal::render(float* out, int frames) {
    auto& s = *impl;
    switch (s.spec.kind) {
    case SignalSpec::Silence:
        for (int k = 0; k < frames; ++k)
            out[k] = 0.0f;
        break;
    case SignalSpec::Sine:
        for (int k = 0; k < frames; ++k)
            out[k] = float(s.amp * std::sin(2.0 * M_PI * s.spec.hz * double(s.n + uint64_t(k)) / s.rate));
        break;
    case SignalSpec::Impulse:
        for (int k = 0; k < frames; ++k)
            out[k] = (s.n + uint64_t(k) == 0) ? float(s.amp) : 0.0f;
        break;
    case SignalSpec::White:
        s.state = Seam::multipink::whiteNoiseRow(s.state, out, frames);
        for (int k = 0; k < frames; ++k)
            out[k] = float(out[k] * s.amp);
        break;
    case SignalSpec::Pink:
        s.state = Seam::multipink::whiteNoiseRow(s.state, out, frames);
        Seam::multipink::pinkFilterBlock(s.design, out, 1, frames, s.pinkState.data(), 1);
        for (int k = 0; k < frames; ++k)
            out[k] = float(out[k] * s.pinkScale * s.amp);
        break;
    }
    s.n += uint64_t(frames);
}

} // namespace seamhost
