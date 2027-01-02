#pragma once
#include "ui/game/dialog_assets.h"
#include "ui/rmlui/host/log_target.h"
#include <memory>
#include <string>
namespace Rml {class Context;class RenderInterface;}
namespace pal4::rmlui {
// Common game-thread owner. Renderer outlives this runtime; views are destroyed first.
class HostRuntime final {
public:
    // With a source reader, game fonts come from original definitions/package.
    // Without one, standalone development hosts use the generated font catalog.
    // Optional installed custom-fonts.txt adds explicit project aliases; their
    // bytes remain borrowed by RmlUi until Shutdown and are not global fallback.
    HostRuntime(std::string assets,LogTarget log,Rml::RenderInterface& renderer,portable::UiReader reader={});
    ~HostRuntime();
    HostRuntime(const HostRuntime&)=delete;HostRuntime& operator=(const HostRuntime&)=delete;
    Rml::Context& Context();const std::string& AssetRoot() const;
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
