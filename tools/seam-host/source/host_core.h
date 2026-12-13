// seam-host — host core: load a bundle once, make instances, process audio.
//
// What every seam-host command stands on. A PluginModule is the .vst3
// loaded once, with what its factory says about the plugin (name, vendor,
// subcategories). An Instance is one component + controller pair created
// from it, initialised, connected and synchronised, which can be set up,
// activated and fed audio the way a DAW does.
//
// The module outlives its instances (shared_ptr): the module's code must
// stay mapped until the last object it made is gone. Instances of one
// module share its static state (multipink's slot pool, the hub's
// numbering), which is why `check` runs them one after another.
//
// Nothing here knows about SEAM: the core reads only what any VST3 plugin
// declares. SEAM facts live in seam_layer.
//
// The loading sequence follows the SDK's editorhost sample
// (public.sdk/samples/vst-hosting/editorhost/source/editorhost.cpp,
// App::openEditor); PlugProvider does the initialise/connect/sync work.
#pragma once

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "pluginterfaces/vst/vstspeaker.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace seamhost {

class Instance;

class PluginModule : public std::enable_shared_from_this<PluginModule> {
public:
    // nullptr, with `error` filled, when the bundle cannot be loaded or has
    // no audio-effect class.
    static std::shared_ptr<PluginModule> load(const std::string& bundlePath, std::string& error);
    ~PluginModule();

    const std::string& name() const;
    const std::string& vendor() const;
    const std::string& subCategories() const;
    // The subcategories name "Generator" (e.g. "Fx|Generator").
    bool isGenerator() const;

    // A fresh instance, initialised and connected but not set up or active.
    std::unique_ptr<Instance> create(std::string& error);

    PluginModule(const PluginModule&) = delete;
    PluginModule& operator=(const PluginModule&) = delete;

private:
    PluginModule();
    struct Impl;
    std::unique_ptr<Impl> impl;
    friend class Instance;
};

struct BusInfo {
    std::string name;
    int channels = 0;
    Steinberg::Vst::SpeakerArrangement arrangement = 0;
};

struct ParamInfo {
    Steinberg::Vst::ParamID id = 0;
    std::string title, units;
    Steinberg::int32 stepCount = 0;
    double defaultNorm = 0.0;
    Steinberg::int32 flags = 0;
};

using ParamChanges = std::vector<std::pair<Steinberg::Vst::ParamID, double>>;

class Instance {
public:
    ~Instance();

    const std::string& name() const;
    Steinberg::Vst::IEditController* controller() const;

    std::vector<BusInfo> inputs() const;
    std::vector<BusInfo> outputs() const;
    std::vector<ParamInfo> params() const;

    // setupProcessing at `rate` with blocks up to `maxBlock`; the instance
    // must be inactive. Main buses (index 0) are activated the first time.
    bool setup(double rate, Steinberg::int32 maxBlock);
    bool setActive(bool on);
    bool setProcessing(bool on);
    bool activateBus(bool input, int index, bool on);
    bool busActive(bool input, int index) const;

    // The ProcessContext handed to the plugin says playing or stopped.
    // Continuous time always advances with the samples processed; project
    // time advances only while playing, as in a DAW.
    void setTransport(bool playing);
    // Where the next block starts, in samples of continuous and project
    // time: a fresh instance is placed where the one it stands for stood.
    void setPosition(Steinberg::Vst::TSamples samples);
    Steinberg::Vst::TSamples position() const;
    // The context handed to the last process() call.
    const Steinberg::Vst::ProcessContext& lastContext() const;

    // One block of `frames` samples on the main buses. `in` has one pointer
    // per input channel, `out` one per output channel (bus 0 only). The
    // changes land at sample offset 0 and are mirrored to the controller.
    // The output of an inactive output bus is zeroed after the call.
    bool process(const float* const* in, float* const* out, Steinberg::int32 frames,
                 const ParamChanges& changesAtStart);

    bool getState(std::vector<char>& component, std::vector<char>& controller);
    bool setState(const std::vector<char>& component, const std::vector<char>& controller);

    Steinberg::uint32 latency() const;
    Steinberg::uint32 tail() const;
    double rate() const;

    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;

private:
    Instance();
    struct Impl;
    std::unique_ptr<Impl> impl;
    friend class PluginModule;
};

} // namespace seamhost
