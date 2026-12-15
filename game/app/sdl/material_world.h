#pragma once
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace pal4::portable { class RenderBackend; struct Texture; }
namespace pal4::sdl_game {

// Original Q01 static world, rendered within the caller's active camera/frame.
// The backend must outlive this object; construction requires an idle device.
class MaterialWorld {
public:
    MaterialWorld(portable::RenderBackend&,const std::filesystem::path& data,
                  const std::filesystem::path& dump,
                  const std::function<void(const portable::Texture&,const std::string&)>& visit);
    ~MaterialWorld();
    MaterialWorld(const MaterialWorld&)=delete;
    MaterialWorld& operator=(const MaterialWorld&)=delete;
    void Render();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
