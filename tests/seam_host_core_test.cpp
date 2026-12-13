// seam-host core — module and instance, on real bundles of this tree.
//
// Bundle paths come from the environment (SEAM_HOST_SDMX, SEAM_HOST_HILBERT,
// SEAM_HOST_LTGLIDE), set by tests/CMakeLists.txt; SEAM_HUB_CONF points the
// hub members' sheets into the build tree, never the operator's folder.
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest/doctest.h"

#include "host_core.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

using namespace seamhost;
using Steinberg::Vst::ParamID;

namespace {

std::string env(const char* name) {
    const char* v = std::getenv(name);
    REQUIRE_MESSAGE(v != nullptr, name << " is not set");
    return v;
}

std::shared_ptr<PluginModule> loadModule(const char* var) {
    std::string error;
    auto m = PluginModule::load(env(var), error);
    REQUIRE_MESSAGE(m != nullptr, error);
    return m;
}

std::unique_ptr<Instance> start(PluginModule& m, bool playing = true) {
    std::string error;
    auto i = m.create(error);
    REQUIRE_MESSAGE(i != nullptr, error);
    REQUIRE(i->setup(48000.0, 512));
    REQUIRE(i->setActive(true));
    REQUIRE(i->setProcessing(true));
    i->setTransport(playing);
    return i;
}

// Runs `blocks` blocks of 512: a 1 kHz sine at -12 dBFS on every input
// channel (or silence when `sine` is false). Returns the output channels.
std::vector<std::vector<float>> run(Instance& inst, int blocks, bool sine = true,
                                    std::vector<std::pair<ParamID, double>> first = {}) {
    const int n = 512;
    const int inCh = inst.inputs().empty() ? 0 : inst.inputs()[0].channels;
    const int outCh = inst.outputs()[0].channels;
    std::vector<std::vector<float>> in(inCh, std::vector<float>(n));
    std::vector<std::vector<float>> out(outCh, std::vector<float>(n));
    std::vector<std::vector<float>> all(outCh);
    std::vector<const float*> inp(inCh);
    std::vector<float*> outp(outCh);
    const double amp = std::pow(10.0, -12.0 / 20.0);
    for (int b = 0; b < blocks; ++b) {
        for (int c = 0; c < inCh; ++c) {
            for (int k = 0; k < n; ++k)
                in[c][k] = sine ? float(amp * std::sin(2.0 * M_PI * 1000.0 * (b * n + k) / 48000.0)) : 0.0f;
            inp[c] = in[c].data();
        }
        for (int c = 0; c < outCh; ++c)
            outp[c] = out[c].data();
        REQUIRE(inst.process(inp.data(), outp.data(), n, b == 0 ? first : std::vector<std::pair<ParamID, double>>{}));
        for (int c = 0; c < outCh; ++c)
            all[c].insert(all[c].end(), out[c].begin(), out[c].end());
    }
    return all;
}

float peak(const std::vector<std::vector<float>>& chans) {
    float p = 0.0f;
    for (auto& c : chans)
        for (float s : c)
            p = std::max(p, std::fabs(s));
    return p;
}

} // namespace

TEST_CASE("sdmx processes a sine to finite, non-silent stereo") {
    auto m = loadModule("SEAM_HOST_SDMX");
    auto i = start(*m);
    auto out = run(*i, 20);
    REQUIRE(out.size() == 2);
    for (auto& c : out)
        for (float s : c)
            CHECK(std::isfinite(s));
    CHECK(peak(out) > 0.0f);
}

TEST_CASE("hilbert is mono in, stereo out") {
    auto m = loadModule("SEAM_HOST_HILBERT");
    std::string error;
    auto i = m->create(error);
    REQUIRE_MESSAGE(i != nullptr, error);
    REQUIRE(i->inputs().size() == 1);
    REQUIRE(i->outputs().size() == 1);
    CHECK(i->inputs()[0].channels == 1);
    CHECK(i->outputs()[0].channels == 2);
}

TEST_CASE("ltglide is silent without transport and sounds with it") {
    auto m = loadModule("SEAM_HOST_LTGLIDE");
    {
        auto i = start(*m, false);
        CHECK(peak(run(*i, 190, false)) == 0.0f);
    }
    auto i = start(*m, true);
    CHECK(peak(run(*i, 190, false)) > 0.0f);
}

TEST_CASE("ltglide is a generator, sdmx is not") {
    CHECK(loadModule("SEAM_HOST_LTGLIDE")->isGenerator());
    CHECK_FALSE(loadModule("SEAM_HOST_SDMX")->isGenerator());
}

TEST_CASE("two instances from one module, one after another, give identical output") {
    auto m = loadModule("SEAM_HOST_SDMX");
    std::vector<std::vector<float>> a, b;
    {
        auto i = start(*m);
        a = run(*i, 10);
    }
    {
        auto i = start(*m);
        b = run(*i, 10);
    }
    CHECK(a == b);
}

TEST_CASE("state round-trips: save, load, save gives the same bytes and values") {
    auto m = loadModule("SEAM_HOST_HILBERT");
    std::vector<char> comp, ctrl;
    std::vector<std::pair<ParamID, double>> before;
    {
        auto i = start(*m);
        std::vector<std::pair<ParamID, double>> set;
        for (auto& p : i->params())
            set.push_back({p.id, 0.37});
        REQUIRE_FALSE(set.empty());
        run(*i, 4, true, set);
        REQUIRE(i->getState(comp, ctrl));
        for (auto& p : i->params())
            before.push_back({p.id, i->controller()->getParamNormalized(p.id)});
    }
    std::string error;
    auto b = m->create(error);
    REQUIRE_MESSAGE(b != nullptr, error);
    REQUIRE(b->setup(48000.0, 512));
    REQUIRE(b->setState(comp, ctrl));
    std::vector<char> comp2, ctrl2;
    REQUIRE(b->getState(comp2, ctrl2));
    CHECK(comp2 == comp);
    CHECK(ctrl2 == ctrl);
    // States store float32 (this suite's convention): a value set as a
    // double comes back within float precision, not bit for bit.
    for (auto& [id, v] : before)
        CHECK_MESSAGE(std::fabs(b->controller()->getParamNormalized(id) - v) < 1e-6, "param " << id);
    // The loaded instance still processes.
    REQUIRE(b->setActive(true));
    REQUIRE(b->setProcessing(true));
    b->setTransport(true);
    CHECK(peak(run(*b, 4)) > 0.0f);
}

TEST_CASE("an instance can be placed where another one stands, and project time stops with the transport") {
    auto m = loadModule("SEAM_HOST_SDMX");
    auto i = start(*m);
    i->setPosition(12345);
    run(*i, 1);
    CHECK(i->lastContext().continousTimeSamples == 12345);
    CHECK(i->lastContext().projectTimeSamples == 12345);
    CHECK(i->position() == 12345 + 512);
    i->setTransport(false);
    run(*i, 2);
    CHECK(i->lastContext().continousTimeSamples == 12345 + 3 * 512 - 512);
    CHECK(i->lastContext().projectTimeSamples == 12345 + 512); // stopped: project time holds
}
