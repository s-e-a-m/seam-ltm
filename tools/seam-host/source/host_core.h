// seam-host — host core: load a bundle, instantiate it, connect its halves.
//
// What every seam-host command needs before it does anything of its own:
// the module, its audio-effect class, a component and a controller that
// are initialised, connected and synchronised to the component's default
// state. Kept apart from the commands (shot today) so later ones — the
// analysis tools of issue #6 — sit on the same ground.
//
// The loading sequence follows the SDK's editorhost sample
// (public.sdk/samples/vst-hosting/editorhost/source/editorhost.cpp,
// App::openEditor); PlugProvider does the initialise/connect/sync work.
#pragma once

#include "pluginterfaces/vst/ivsteditcontroller.h"

#include <memory>
#include <string>

namespace seamhost {

class HostedPlugin {
public:
    // nullptr, with `error` filled, when the module cannot be loaded or
    // exposes no audio-effect class whose component and controller start.
    static std::unique_ptr<HostedPlugin> load(const std::string& bundlePath,
                                              std::string& error);
    ~HostedPlugin();

    Steinberg::Vst::IEditController* controller() const;
    const std::string& name() const;

    HostedPlugin(const HostedPlugin&) = delete;
    HostedPlugin& operator=(const HostedPlugin&) = delete;

private:
    HostedPlugin();
    struct Impl;
    std::unique_ptr<Impl> impl;
};

} // namespace seamhost
