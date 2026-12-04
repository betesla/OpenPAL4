#include "core/combat/combat_system_render.h"
#include "core/combat/combat_scene_render.h"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace pal4::portable;
void Check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}
void SharedStateZeroPhaseOrder() {
    struct Backend final : RenderBackend {
        RenderDevice& device() override { throw std::logic_error("state0 device access"); }
        std::unique_ptr<RenderTexture> createRenderTexture(const RenderTextureOptions&,std::string&) override { return {}; }
        std::unique_ptr<SceneRenderer> createScene() override { return {}; }
        std::unique_ptr<ActorRenderer> createActor() override { return {}; }
        std::unique_ptr<EffectRenderer> createEffect() override { return {}; }
        std::unique_ptr<ShadowCamera> createShadowCamera() override { return {}; }
    } backend;
    GameCameraSystem cameras;
    CombatCameraProvider camera(cameras);
    struct StateZero final : pal4::ICombatSystemFrameServices {
        std::vector<std::string> calls;
        bool Inactive() override { throw std::logic_error("state0 Inactive call"); }
        void World(std::uint32_t) override { throw std::logic_error("state0 World call"); }
        void GameObject(std::uint32_t) override { throw std::logic_error("state0 effects call"); }
        void Actors(std::uint32_t) override { throw std::logic_error("state0 Actors call"); }
        void Ui(std::uint32_t) override { calls.push_back("ui"); }
        void Console(std::uint32_t) override { calls.push_back("console"); }
        void Debug(std::uint32_t) override { throw std::logic_error("state0 Debug call"); }
    } services;
    CombatSceneRender renderer(backend,camera,services,
        []{return static_cast<CombatWorldScene*>(nullptr);},[]{return 0u;});
    renderer.Render(1);
    Check(services.calls == std::vector<std::string>{"ui", "console"},
          "shared Combat state0 order changed");
}
}

int main() {
    try {
        SharedStateZeroPhaseOrder();
        std::cout << "Combat scene render contract: shared state0 UI/Console order passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Combat scene render contract failed: " << error.what() << '\n';
        return 1;
    }
}
