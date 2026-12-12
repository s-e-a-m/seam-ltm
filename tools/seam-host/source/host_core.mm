// seam-host — host core. See host_core.h.
#include "host_core.h"

#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace seamhost {

namespace {
// The host context handed to every plugin (IHostApplication). One per
// process, as in editorhost; PlugProvider reads it from the factory.
HostApplication& hostContext() {
    static HostApplication context;
    return context;
}
} // namespace

struct HostedPlugin::Impl {
    VST3::Hosting::Module::Ptr module;
    IPtr<PlugProvider> provider;
    IPtr<IComponent> component;
    IPtr<IEditController> controller;
    bool active = false;
    std::string name;
};

HostedPlugin::HostedPlugin() : impl(std::make_unique<Impl>()) {}

HostedPlugin::~HostedPlugin() {
    if (impl->active)
        impl->component->setActive(false);
    impl->component = nullptr;
    // Controller before provider, provider before module: the module's
    // code must stay mapped until the last object it made is gone.
    impl->controller = nullptr;
    impl->provider = nullptr;
    impl->module = nullptr;
}

std::unique_ptr<HostedPlugin> HostedPlugin::load(const std::string& bundlePath,
                                                 std::string& error) {
    PluginContextFactory::instance().setPluginContext(&hostContext());

    std::unique_ptr<HostedPlugin> p(new HostedPlugin());
    std::string moduleError;
    p->impl->module = VST3::Hosting::Module::create(bundlePath, moduleError);
    if (!p->impl->module) {
        error = "cannot load " + bundlePath + (moduleError.empty() ? "" : ": " + moduleError);
        return nullptr;
    }

    auto factory = p->impl->module->getFactory();
    for (auto& classInfo : factory.classInfos()) {
        if (classInfo.category() != kVstAudioEffectClass)
            continue;
        auto provider = owned(new PlugProvider(factory, classInfo, true));
        if (!provider->initialize()) {
            error = "cannot start " + classInfo.name() + " in " + bundlePath;
            return nullptr;
        }
        p->impl->provider = provider;
        p->impl->name = classInfo.name();
        break;
    }
    if (!p->impl->provider) {
        error = "no audio effect class in " + bundlePath;
        return nullptr;
    }

    // getController() returns an extra reference (editorhost releases it).
    IEditController* c = p->impl->provider->getController();
    if (!c) {
        error = "no edit controller in " + bundlePath;
        return nullptr;
    }
    p->impl->controller = owned(c);

    // Activate, as a DAW does as soon as a plugin sits on a track: some
    // members of the suite only take their place (libseamhub registration,
    // instance numbers) in setActive(true), and their windows show it.
    // No audio is processed. 48 kHz / 512 is an arbitrary, ordinary setup.
    IComponent* comp = p->impl->provider->getComponent();
    if (comp) {
        p->impl->component = owned(comp);
        if (FUnknownPtr<IAudioProcessor> proc(comp); proc) {
            ProcessSetup setup{kRealtime, kSample32, 512, 48000.0};
            proc->setupProcessing(setup);
        }
        p->impl->active = comp->setActive(true) == kResultOk;
    }
    return p;
}

IEditController* HostedPlugin::controller() const { return impl->controller.get(); }
const std::string& HostedPlugin::name() const { return impl->name; }

} // namespace seamhost
