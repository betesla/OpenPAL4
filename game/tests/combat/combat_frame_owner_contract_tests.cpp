#include "core/combat/combat_frame_owner.h"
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

struct Device final : RenderDevice {
    RenderDeviceInfo dimensions;
    std::vector<std::string> calls;
    bool active{},pending{},fail_discard{};
    RenderCamera last_camera;
    bool resourceChangesAllowed() const override { return !active && !pending; }
    bool setRenderTarget(RenderTexture*, std::string&) override { return false; }
    bool downsampleTexture(RenderTexture&, RenderTexture&, std::string&) override { return false; }
    bool filterTexture(RenderTexture&, RenderTexture&, std::uint32_t,
                       std::string&) override { return false; }
    bool renderShadowMask(RenderTexture&, ActorRenderer&, const RenderCamera&,
                          std::string&) override { return false; }
    bool setCamera(const RenderCamera& camera, std::string& error) override {
        if (active) { error = "camera changed during frame"; return false; }
        last_camera = camera;
        calls.emplace_back("camera");
        return true;
    }
    bool classifySphere(const std::array<float, 4>&, SphereVisibility&,
                        std::string&) override { return false; }
    bool setAmbientLight(const std::array<float, 4>&,
                         std::string&) override { return true; }
    RenderFogRuntimeState sceneFogState() const override { return {}; }
    bool setSceneFogState(const RenderFogRuntimeState&,
                          std::string&) override { return true; }
    bool clearAmbientLight(std::string&) override { return true; }
    bool beginFrame(const std::array<std::uint8_t, 4>&,
                    std::string&) override {
        Check(!active, "nested BeginFrame reached fake device");
        active = true;
        calls.emplace_back("begin");
        return true;
    }
    bool resumeAfterExternalDraw(std::string&) override { return true; }
    bool restoreAfterExternalRenderer(std::string&) override { return true; }
    bool captureRgba(std::vector<std::uint8_t>&,
                     std::string&) override { return false; }
    bool endFrame(std::string&) override {
        Check(active, "EndFrame reached fake device while idle");
        active = false;
        pending = true;
        calls.emplace_back("end");
        return true;
    }
    bool present(std::string&) override {
        Check(pending && !active,"present without a completed frame");pending=false;
        calls.emplace_back("present");
        return true;
    }
    bool discardCompletedFrame(std::string& error) override {
        Check(pending && !active,"discard without a completed frame");
        if(fail_discard){error="controlled discard failure";return false;}pending=false;
        calls.emplace_back("discard");return true;
    }
    const RenderDeviceInfo& info() const override { return dimensions; }
};

struct Backend final : RenderBackend {
    Device device_owner;
    RenderDevice& device() override { return device_owner; }
    std::unique_ptr<RenderTexture> createRenderTexture(
        const RenderTextureOptions&, std::string&) override { return {}; }
    std::unique_ptr<SceneRenderer> createScene() override { return {}; }
    std::unique_ptr<ActorRenderer> createActor() override { return {}; }
    std::unique_ptr<EffectRenderer> createEffect() override { return {}; }
    std::unique_ptr<ShadowCamera> createShadowCamera() override { return {}; }
};

struct UncalledPhases final : pal4::ICombatSystemFrameServices {
    bool Inactive() override { throw std::logic_error("state>6 queried inactive"); }
    void World(std::uint32_t) override { throw std::logic_error("state>6 drew World"); }
    void GameObject(std::uint32_t) override { throw std::logic_error("state>6 drew effects"); }
    void Actors(std::uint32_t) override { throw std::logic_error("state>6 drew Actors"); }
    void Ui(std::uint32_t) override { throw std::logic_error("state>6 drew UI"); }
    void Console(std::uint32_t) override { throw std::logic_error("state>6 drew Console"); }
    void Debug(std::uint32_t) override { throw std::logic_error("state>6 drew Debug"); }
};

void OuterOrderAndReadbackCleanup() {
    Backend backend;
    GameCameraSystem cameras;
    cameras.SetCollision(false);
    CombatCameraProvider camera(cameras);
    Check(camera.Setup() == CombatCameraProvider::kCameraToken,
          "CombatCamera setup failed");
    UncalledPhases phases;
    CombatSceneRender renderer(backend, camera, phases,
        [] { return static_cast<CombatWorldScene*>(nullptr); }, [] { return 7u; });
    Scene world;
    world.minimum = {-10, -10, -10};
    world.maximum = {10, 10, 10};
    CombatRenderFrameOwner owner(backend, camera, renderer,
        [&] { renderer.PrepareFrameCamera(); },
        [&] { return &world; }, [] { return 0.016f; });
    owner.SetComposite([&] {
        Check(backend.device_owner.active, "composite ran outside the frame");
        backend.device_owner.calls.emplace_back("composite");
        bool rejected{};try{owner.SetComposite({});}catch(const std::logic_error&){rejected=true;}
        Check(rejected,"composite callback changed during active frame");
    });
    owner.SetReadback([&](RenderDevice& device) {
        Check(backend.device_owner.active, "readback ran outside the frame");
        Check(&device == &backend.device_owner, "readback received a foreign device");
        backend.device_owner.calls.emplace_back("readback");
    });

    owner.Render(1u);
    Check(backend.device_owner.calls ==
              std::vector<std::string>{"camera", "begin", "composite", "readback", "end"},
          "Combat outer owner order or Present ownership changed");
    Check(!backend.device_owner.active && !camera.Active(),
          "Combat outer owner leaked its device frame or camera activation");
    Check(backend.device_owner.last_camera.eye == cameras.RenderPose(4.f / 3.f, 2).eye,
          "normal frame did not submit CombatCamera to the device");
    std::string error;Check(backend.device_owner.present(error),"first frame presentation failed");

    camera.SelectCamera(true);
    owner.SetReadback([](RenderDevice&) {
        throw std::runtime_error("controlled readback failure");
    });
    bool failed{};
    try { owner.Render(2u); }
    catch (const std::runtime_error& error) {
        failed = std::string(error.what()) == "controlled readback failure";
    }
    Check(failed && backend.device_owner.resourceChangesAllowed() && !camera.Active(),
          "readback exception did not end the frame and restore camera activation");
    Check(backend.device_owner.calls.back() == "discard",
          "readback failure left a completed frame pending");
    Check(backend.device_owner.last_camera.eye == cameras.RenderPose(4.f / 3.f, 0).eye,
          "quick frame did not submit MainCamera to the actual camera consumer");
    bool readbackCalled{};
    owner.SetReadback([&](RenderDevice&){readbackCalled=true;});
    owner.SetComposite([]{throw std::runtime_error("controlled composite failure");});
    failed=false;try{owner.Render(3u);}catch(const std::runtime_error& e){failed=std::string(e.what())=="controlled composite failure";}
    Check(failed && !readbackCalled && backend.device_owner.resourceChangesAllowed() &&
        !camera.Active() && backend.device_owner.calls.back()=="discard",
        "composite failure did not discard the frame before readback");
    backend.device_owner.fail_discard=true;
    failed=false;try{owner.Render(4u);}catch(const std::runtime_error& e){
        const std::string message=e.what();failed=message.find("controlled composite failure")!=std::string::npos && message.find("controlled discard failure")!=std::string::npos;
    }
    Check(failed && backend.device_owner.pending && !camera.Active(),"first error or failed discard state was lost");
    backend.device_owner.fail_discard=false;Check(backend.device_owner.discardCompletedFrame(error),"failed discard could not be retried");
}
}

int main() {
    try {
        OuterOrderAndReadbackCleanup();
        std::cout << "Combat outer frame owner: camera/begin/render/readback/end and failure cleanup passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Combat outer frame owner contract failed: " << error.what() << '\n';
        return 1;
    }
}
