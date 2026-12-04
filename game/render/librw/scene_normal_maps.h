#pragma once

#include <cstddef>
#include <memory>
#include <string_view>

namespace rw { struct Texture; }
namespace pal4::portable { struct Texture; }

namespace pal4::graphics {

// Owns optional detail textures on the current rendering device. Populate
// before drawing and destroy before the graphics context is released.
class SceneNormalMaps {
public:
    SceneNormalMaps();
    ~SceneNormalMaps();
    SceneNormalMaps(const SceneNormalMaps&)=delete;
    SceneNormalMaps& operator=(const SceneNormalMaps&)=delete;
    void Add(std::string_view source_diffuse,const portable::Texture& normal);
    rw::Texture* Find(std::string_view source_diffuse)const noexcept;
    std::size_t Size()const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace pal4::graphics
