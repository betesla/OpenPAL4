#pragma once
#include "scene_inspector.h"

namespace pal4::vulkan {
struct AtomicBatch;
namespace inspection {
struct Source {
    std::string member,node,slot,texture,lightmap;
    std::shared_ptr<const portable::SceneGeometry> geometry;
};
using Sources=std::vector<Source>;
Sources Describe(const portable::Scene&);
class Bind {
public:
    Bind(const Sources&,std::size_t index) noexcept;
    ~Bind();
    Bind(const Bind&)=delete;
    Bind& operator=(const Bind&)=delete;
private:
    const Source* previous_;
};
bool Bound() noexcept;
// Returns a pick marker only during explicit diagnostic frames.
std::optional<std::array<float,3>> Capture(const AtomicBatch&,const std::array<float,16>& objectToWorld,
    const std::array<float,16>& mvp,const std::optional<portable::RenderCamera>& camera,
    const portable::RenderFogRuntimeState& fog,unsigned width,unsigned height,
    bool srgb,std::array<float,4>& color,portable::SceneMaterial** captured=nullptr);
}
}
