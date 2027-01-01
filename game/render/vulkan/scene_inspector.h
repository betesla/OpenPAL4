#pragma once
#include "core/effects/render_device.h"
#include "core/scene/scene.h"
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace pal4::portable {
// All resource references here own ordinary CPU data. None require the
// original frame, scene, inspector or Vulkan device to remain alive.
struct SceneGeometry {
    std::vector<Vertex> triangles; // authored world space, before animation
    std::array<float,3> minimum{},maximum{};
};
struct SceneMaterial {
    std::string slot,object,texture,lightmap,source,shader,owner;
    std::shared_ptr<const SceneGeometry> geometry;
    std::array<float,16> objectToWorld{},mvp{};
    std::array<float,4> color{};
    float cutoff{};
    int blend{},culling{};
    bool sky{};
};
struct SceneSnapshot {
    std::uint64_t serial{};
    std::string scene,view;
    unsigned width{},height{},depth{};
    bool pick{};
    std::optional<RenderCamera> camera;
    RenderFogRuntimeState fog;
    std::vector<SceneMaterial> materials;
};
using HeldSceneSnapshot=std::shared_ptr<const SceneSnapshot>;

// Render-thread API. Enable before building the original BSP / DFF resources.
// Staging is only allowed between complete view families. The patch multiplies
// RGB on one source slot; it never edits an uploaded texture shared by others.
void EnableSceneInspection(bool);
bool SceneInspectionEnabled() noexcept;
bool SceneViewActive() noexcept;
void SetScenePickPass(bool);
void SetSceneShaderSource(std::string source);
HeldSceneSnapshot LastSceneSnapshot();
bool StageScenePatch(std::string owner,std::string slot,std::array<float,3> rgb);
bool UndoScenePatch(const std::string& owner);
const SceneMaterial* PickScenePixel(const SceneSnapshot&,std::uint8_t r,std::uint8_t g,std::uint8_t b) noexcept;

// Main and one child view. A nested child cannot spawn a further reflection.
// Publish explicitly after rendering; throwing/unwinding abandons the view.
class SceneViewScope {
public:
    SceneViewScope(std::string scene,std::string view);
    SceneViewScope(const SceneViewScope&)=delete;
    SceneViewScope& operator=(const SceneViewScope&)=delete;
    ~SceneViewScope();
    HeldSceneSnapshot Publish();
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
