#include "render/librw/librw_backend.h"
#include "render/librw/librw_device.h"
#include "render/librw/librw_combat_matfx.h"
#include "render/librw/librw_render_backend.h"
#include "core/combat/combat_camera_provider.h"
#include "core/objects/object_memory.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace pal4::portable;

namespace {
void Check(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}

Scene TriangleInFrontOf(const GameCameraPose& camera) {
    Scene scene;
    const std::array<float, 3> center = camera.target;
    const auto point = [&](float right, float up) {
        std::array<float, 3> result{};
        for (unsigned axis = 0; axis < 3; ++axis)
            result[axis] = center[axis] + camera.right[axis] * right +
                           camera.up[axis] * up;
        return result;
    };
    const auto vertices = std::array{
        point(-60.0f, -45.0f), point(60.0f, -45.0f), point(0.0f, 55.0f)};
    scene.minimum = vertices[0];
    scene.maximum = vertices[0];
    for (const auto& position : vertices) {
        Vertex vertex{};
        for (unsigned axis = 0; axis < 3; ++axis) {
            vertex.position[axis] = position[axis];
            scene.minimum[axis] = std::min(scene.minimum[axis], position[axis]);
            scene.maximum[axis] = std::max(scene.maximum[axis], position[axis]);
        }
        vertex.color[0] = 1.0f;
        vertex.color[3] = 1.0f;
        scene.vertices.push_back(vertex);
    }
    Draw draw{};
    draw.count = 3;
    draw.diffuse = -1;
    draw.lightmap = -1;
    draw.color[0] = draw.color[1] = draw.color[2] = draw.color[3] = 1.0f;
    scene.draws.push_back(draw);
    return scene;
}
}  // namespace

int main() {
    try {
        std::string error;
        auto backend = pal4::graphics::CreateOffscreenLibrwBackend(error);
        Check(bool(backend), error.empty() ? "offscreen librw backend unavailable" : error);
        auto& device = backend->device();
        GameCameraSystem cameras;
        CombatCameraProvider combat(cameras);
        const auto main_before = cameras.Pose();
        ObjectMemory memory;
        const auto owner = memory.Allocate(520);
        memory.WriteDword(owner + 68, 0x12345678);
        pal4::graphics::LibrwCombatMatFxServices services(*backend, combat, memory, owner);
        CombatMatFxSession session(services);
        Check(session.Initialize(owner) == CombatCameraProvider::kCameraToken,
              "MatFX did not configure the named CombatCamera");
        Check(session.Ready() && memory.ReadDword(owner + 68) == 0,
              "MatFX did not clear the actual combat owner tail");

        auto renderer = backend->createScene();
        auto lease = pal4::graphics::AcquireLibrwMatFxPipeline(*backend);
        std::weak_ptr<void> weak = lease;
        lease.reset();
        session.Reset();
        Check(!services.EffectReady() && !weak.expired(),
              "scene must retain the MatFX pipeline after session reset");
        {
            auto activation = combat.Activate();
            const auto pose = combat.Pose();
            const auto scene = TriangleInFrontOf(pose);
            renderer->Build(scene);
            Check(renderer->stats().triangles == 1,
                  "offscreen fixture did not build one real scene triangle");
            Check(device.setAmbientLight({1.0f, 1.0f, 1.0f, 1.0f}, error), error);
            const auto combat_render_pose = combat.RenderPose(4.0f / 3.0f);
            Check(device.setCamera(combat_render_pose, error), error);
            auto& native_device = dynamic_cast<pal4::graphics::LibrwDevice&>(device);
            Check(native_device.CaptureCameraRuntimeState().pose == combat_render_pose,
                  "librw device did not retain the named CombatCamera render pose");
            Check(device.beginFrame({0, 0, 0, 255}, error), error);
            renderer->Render();
            std::vector<std::uint8_t> pixels;
            Check(device.captureRgba(pixels, error), error);
            Check(device.endFrame(error), error);
            Check(device.present(error), error);

            std::size_t red_pixels{};
            for (std::size_t i = 0; i + 3 < pixels.size(); i += 4)
                if (pixels[i] > 32 && pixels[i] > pixels[i + 1] * 2 &&
                    pixels[i] > pixels[i + 2] * 2)
                    ++red_pixels;
            Check(red_pixels > 100,
                  "real librw BeginFrame/world draw did not consume CombatCamera pose");
            const auto main_render_pose = cameras.RenderPose(4.0f / 3.0f);
            Check(device.setCamera(main_render_pose, error), error);
            Check(native_device.CaptureCameraRuntimeState().pose == main_render_pose,
                  "librw device did not restore the MainCamera render pose");
            static_cast<void>(activation);
        }
        const auto main_after = cameras.Pose();
        Check(!combat.Active() && main_after.eye == main_before.eye &&
                  main_after.target == main_before.target,
              "combat frame activation did not restore MainCamera ownership");
        renderer.reset();
        Check(weak.expired(), "last scene must release the shared pipeline");
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    std::cout << "named CombatCamera pose reached librw BeginFrame and visible offscreen draw\n";
}
