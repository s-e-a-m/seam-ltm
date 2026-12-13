// seam-host — the engine: render one scenario run through a live instance.
//
// A run is a concrete timeline: one scenario, one expansion of its `*`
// (one parameter, one bus), one sample rate, one block size. The engine
// creates a fresh instance, brings it to the operating point, and processes
// the signal block by block, splitting a block wherever a gesture falls so
// that every gesture lands on its exact sample.
//
// What the engine records is what `check` needs to judge: the output, the
// rate segments (a `rate` gesture changes the rate mid-run), and for every
// gesture where it fell and, for gestures that restart the plugin, the
// state it restarted with, so a fresh instance can be compared from there.
#pragma once

#include "host_core.h"
#include "signals.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace seamhost {

struct RunGesture {
    double t = 0;
    std::string what;              // as in the scenario
    std::vector<std::string> args; // `*` already resolved
    std::string label;             // e.g. "param 3 1.0"
};

struct RunPlan {
    std::string scenario, expansion;
    SignalSpec signal;
    double length = 3.0;
    double rate = 48000;
    int block = 512;
    std::vector<RunGesture> gestures;
    // Applied at the first block: the operating point (SEAM: Power on).
    ParamChanges operatingPoint;
    std::optional<Steinberg::Vst::ParamID> bypassParam, powerParam;
};

struct Segment {
    size_t start = 0; // first sample of the segment in the output
    double rate = 0;
    double t0 = 0;    // time of that sample
};

struct GestureMark {
    RunGesture gesture;
    size_t sample = 0;     // where it fell in the output
    bool clearing = false; // active, rate, bus: the plugin restarts
    bool restart = false;  // the plugin runs again from here (active on, rate, bus on)
    size_t until = 0;      // next gesture's sample, or the end
    bool walking = false;  // a parameter walk is in progress here
    bool signalOn = true, playing = true;
    Steinberg::Vst::TSamples position = 0; // the transport's position at the mark
    std::vector<char> stateComponent, stateController; // at the restart
};

struct RunOutput {
    std::vector<std::vector<float>> out;
    std::vector<Segment> segments;
    std::vector<GestureMark> marks;
    std::optional<double> signalOff; // time of the last `signal off`
    std::string error;               // empty when the run went through
};

// The hidden fault a mutation test asks for (SEAM_HOST_FAULT), or "".
struct Faults {
    std::string name;
};

// The input stream of `spec` at `rate`, positioned at time `t`.
std::unique_ptr<Signal> signalAt(const SignalSpec& spec, double rate, double t);

RunOutput render(PluginModule& module, const RunPlan& plan, const Faults& faults);

// A fresh instance restored from `mark`'s state, at `rate` / `block`,
// fed the plan's signal from `mark` for `frames` samples.
std::vector<std::vector<float>> renderFresh(PluginModule& module, const RunPlan& plan,
                                            const GestureMark& mark, double rate,
                                            size_t frames, std::string& error);

} // namespace seamhost
