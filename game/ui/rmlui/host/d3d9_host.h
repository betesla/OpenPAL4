#pragma once
#include "ui/game/dialog_assets.h"
#include <functional>
#include <memory>
#include <string>
struct IDirect3DDevice9;
namespace Rml {class Context;}
namespace pal4::rmlui {
// Borrows the actual game device and current target/viewport, inside an already
// begun scene. Owns a COM reference, managed textures and CPU geometry only.
// Views die before this host, which dies before the game device/engine owner.
class D3D9Host final {
public:
    D3D9Host(IDirect3DDevice9*,std::string assets,const std::string& log,portable::UiReader original_images={});
    ~D3D9Host();
    D3D9Host(const D3D9Host&)=delete;D3D9Host& operator=(const D3D9Host&)=delete;
    Rml::Context& Context();const std::string& AssetRoot() const;
    void Draw(const std::function<void()>& draw,bool nearest_sampling=false);
    // Device/reset ownership stays with the platform. Managed textures and CPU
    // geometry survive ordinary D3D9 Reset; no default-pool allocation is retained.
    void OnLostDevice();void OnResetDevice();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
