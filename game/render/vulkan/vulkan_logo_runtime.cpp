#include "../../app/sdl/audio_bindings.h"
#include "vulkan_logo_runtime.h"

#include "vulkan_logo_presentation.h"
#include "../../media/audio/audio.h"
#include "../../app/sdl/sdl_global_state.h"
#include "../../ui/rmlui/rmlui_player_views.h"
#include "../../app/sdl/ui_frame_service.h"
#include "core/session/game_session.h"
#include "core/resources/game_path.h"
#include "core/resources/package.h"
#include <bit>
#include <fstream>
#include <stdexcept>
#include <utility>

namespace pal4::vulkan {
namespace {
constexpr std::uint32_t manager = 0x2000u, camera = 0x3000u, cameraManager = 0x3100u;
constexpr std::uint32_t globalData = 0x4000u, music = 0x5000u, screen = 0x6000u;
constexpr std::uint32_t movie = 0x7000u, console = 0x8000u, effectSlot = kVulkanLogoObjectToken + 4u;

void Require(bool condition, const char* message) {
    if (!condition) throw std::logic_error(message);
}

class Runtime final : public IVulkanLogoRuntime {
public:
    Runtime(portable::ChapterHost& host, portable::RenderBackend& backend, portable::UiReader reader,
            sdl_game::ChapterSdlGlobalState& global, sdl_game::RmlChapterMenu& menu,
            sdl_game::UiFrameService& ui, VulkanLogoServices services)
        : host_(host), backend_(backend), reader_(std::move(reader)), global_(global), menu_(menu),
          ui_(ui), services_(std::move(services)) {
        Require(reader_ && services_.processWaits && services_.advanceScreenEffect && services_.drawScreenEffect &&
                services_.moviePlaying && services_.drawMovie && services_.drawConsole && services_.publishUiEvent &&
                services_.drawVersion, "Logo application services are incomplete");
    }

    void PrepareFrame() override {
        Require(presentation_ && cameraActive_, "Logo camera has not been activated");
        presentation_->PrepareFrame();
    }
    void PauseMusic(bool paused) override {
        paused_ = paused;
        if (audio_) audio_->PauseMusic(paused_);
    }
    std::uint32_t ReadWord(std::uint32_t address) override {
        Require(address == manager + 412u && presentation_, "Logo UI camera is unavailable");
        return camera;
    }
    void WriteWord(std::uint32_t address, std::uint32_t value) override {
        if (address == effectSlot) effectWords_.first = value;
        else if (address == effectSlot + 4u) effectWords_.second = value;
        else WriteFloat(address, std::bit_cast<float>(value));
    }
    std::uint32_t GlobalData() override { return globalData; }
    void SaveDialogSettings(std::uint32_t token) override {
        Require(token == globalData, "invalid Logo settings owner");
        global_.Save();
    }
    std::uint32_t UIFrameManager() override { return manager; }
    void SetUIFlag(std::uint32_t token, std::uint32_t value) override {
        Require(token == manager && value == 1u, "invalid Logo UI input flag");
        inputEnabled_ = true;
    }
    std::uint32_t MusicPlayer() override { return music; }
    void FadeInMusic(std::uint32_t token, std::string_view track, double seconds, std::uint32_t flags) override {
        Require(token == music && track == "P01-1.mp3" && seconds == 3.0 && !flags && !audio_,
                "invalid Logo music request");
        std::ifstream stream(portable::ResolveOriginalPath(host_.game_data + "/Music/p01-1.smp"), std::ios::binary);
        if (!stream) throw std::runtime_error("Logo music package unavailable");
        portable::PackageReader package(stream);
        portable::MusicPlayback playback;
        playback.member = "p01-1.mp3";
        playback.loop = true;
        playback.fade_in_seconds = static_cast<float>(seconds);
        auto audio = std::make_unique<sdl_game::Audio>(sdl_game::MakeAudioBindings(host_));
        audio->PlayMusic(package.Read(playback.member), playback);
        audio->PauseMusic(paused_);
        audio_ = std::move(audio);
    }
    void AddUIElement(std::uint32_t token, std::string_view name) override {
        Require(token == manager && name == "ZJM" && !presentation_, "invalid Logo world request");
        presentation_ = std::make_unique<VulkanLogoPresentation>(host_.game_data, backend_, reader_, true);
    }
    void SetupUICamera(std::uint32_t token, std::uint32_t enabled) override {
        Require(token == camera && enabled == 1u && presentation_, "invalid Logo camera setup");
        presentation_->PrepareFrame();
    }
    void SendUIEvent(std::uint32_t token, std::uint32_t event, std::uint32_t first, std::uint32_t second) override {
        Require(token == manager, "invalid Logo UI event owner");
        services_.publishUiEvent(event, first, second);
    }
    std::uint32_t CameraManager() override { return cameraManager; }
    std::uint32_t UICameraName() override { return camera; }
    void ActivateCamera(std::uint32_t token, std::uint32_t name) override {
        Require(token == cameraManager && name == camera && presentation_, "invalid Logo camera activation");
        cameraActive_ = true;
    }
    void ToggleWindows(std::uint32_t token, bool enabled) override {
        Require(token == manager && inputEnabled_, "Logo UI has not been enabled");
        if (enabled) menu_.ResumeUi();
        else {
            menu_.PointerCancel();
            menu_.SuspendUi();
        }
        windowsOpen_ = enabled;
    }
    bool EffectNeedsUpdate(std::uint32_t handle) override {
        Require(handle == effectSlot, "invalid Logo effect slot");
        return presentation_ && presentation_->EffectActive();
    }
    void HandleEffect(std::uint32_t handle, std::uint32_t mode) override {
        Require(handle == effectSlot && !mode && presentation_, "invalid Logo effect release");
        presentation_->StopEffect();
        effectWords_ = {};
    }
    LogoEffectHandle CreateEffect(std::uint32_t token, std::string_view name,
                                  const std::array<float,3>& position, std::uint32_t selector,
                                  std::uint32_t flags) override {
        Require(token == manager && name == "ZJM" && selector == 0xffffffffu && !flags && presentation_,
                "invalid Logo effect launch");
        temporaryEffect_ = presentation_->StartEffect(position);
        return temporaryEffect_;
    }
    void ResetTemporaryEffectHandle() override {
        Require(temporaryEffect_.second && effectWords_.first == temporaryEffect_.first &&
                effectWords_.second == temporaryEffect_.second, "Logo effect handle was not transferred");
        temporaryEffect_ = {};
    }
    void SetEffectProperties(std::uint32_t handle, const std::array<float,3>& scale, std::uint8_t enabled) override {
        Require(EffectNeedsUpdate(handle) && !enabled, "invalid Logo effect transform");
        presentation_->SetEffectScale(scale);
    }
    void CleanupEffects(std::uint32_t token) override {
        Require(token == manager, "invalid Logo effect owner");
        ResetOwners();
    }

    float ReadFloat(std::uint32_t address) override {
        Require(address == kVulkanLogoObjectToken + 12u, "invalid Logo version timer");
        return versionTimer_;
    }
    void WriteFloat(std::uint32_t address, float value) override {
        Require(address == kVulkanLogoObjectToken + 12u, "invalid Logo version timer");
        versionTimer_ = value;
    }
    std::uint32_t ScreenEffect() override { return screen; }
    void AdvanceScreenEffect(std::uint32_t token, float elapsed) override {
        Require(token == screen, "invalid Logo screen effect owner");
        services_.advanceScreenEffect(elapsed);
    }
    void ProcessScriptWaitHandlers(double elapsed) override { services_.processWaits(elapsed); }
    void UpdateUI(std::uint32_t token, double elapsed) override {
        Require(token == manager && windowsOpen_ && audio_, "Logo UI update is unavailable");
        uiElapsed_ += static_cast<float>(elapsed);
        audio_->Poll();
    }
    std::uint32_t UpdateEffects(std::uint32_t token, double elapsed) override {
        Require(token == manager && presentation_, "Logo world update is unavailable");
        presentation_->Advance(static_cast<float>(elapsed));
        return 0u;
    }
    std::uint32_t BinkPlayer() override { return movie; }
    bool IsBinkPlaying(std::uint32_t token) override {
        Require(token == movie + 4u, "invalid Logo movie state");
        return services_.moviePlaying();
    }
    void PreRenderUI(std::uint32_t token, std::uint32_t) override {
        Require(token == manager && presentation_, "Logo world render is unavailable");
        presentation_->Render();
    }
    void DrawScreenEffect(std::uint32_t token, std::uint32_t frame) override {
        Require(token == screen, "invalid Logo screen effect render owner");
        services_.drawScreenEffect(frame);
    }
    void RenderBink(std::uint32_t token, std::uint32_t frame) override {
        Require(token == movie, "invalid Logo movie render owner");
        services_.drawMovie(frame);
    }
    void RenderUI(std::uint32_t token, std::uint32_t) override {
        Require(token == manager && windowsOpen_, "Logo UI render is unavailable");
        ui_.Draw([this] { menu_.Draw(std::exchange(uiElapsed_, 0.f)); });
    }
    std::uint32_t Console() override { return console; }
    void RenderConsole(std::uint32_t token, std::uint32_t frame) override {
        Require(token == console, "invalid Logo console render owner");
        services_.drawConsole(frame);
    }
    std::uint32_t GameHeight() override { return 600u; }
    void DrawVersionText(std::string_view text, std::int32_t x, std::int32_t y,
                         std::int32_t width, std::int32_t height, std::uint32_t mode,
                         std::uint32_t color, std::uint32_t flags) override {
        services_.drawVersion(text, x, y, width, height, mode, color, flags);
    }
    void RollbackLogoEnter() noexcept override {
        if (windowsOpen_) {
            try {
                menu_.PointerCancel();
                menu_.SuspendUi();
            } catch (...) {}
        }
        ResetOwners();
    }

private:
    void ResetOwners() noexcept {
        presentation_.reset();
        audio_.reset();
        temporaryEffect_ = effectWords_ = {};
        uiElapsed_ = versionTimer_ = 0.f;
        windowsOpen_ = cameraActive_ = inputEnabled_ = false;
    }

    portable::ChapterHost& host_;
    portable::RenderBackend& backend_;
    portable::UiReader reader_;
    sdl_game::ChapterSdlGlobalState& global_;
    sdl_game::RmlChapterMenu& menu_;
    sdl_game::UiFrameService& ui_;
    VulkanLogoServices services_;
    std::unique_ptr<sdl_game::Audio> audio_;
    std::unique_ptr<VulkanLogoPresentation> presentation_;
    LogoEffectHandle effectWords_{}, temporaryEffect_{};
    float versionTimer_{}, uiElapsed_{};
    bool paused_{}, inputEnabled_{}, cameraActive_{}, windowsOpen_{};
};
}

std::shared_ptr<IVulkanLogoRuntime> CreateVulkanLogoRuntime(
    portable::ChapterHost& host, portable::RenderBackend& backend, portable::UiReader reader,
    sdl_game::ChapterSdlGlobalState& global, sdl_game::RmlChapterMenu& menu, sdl_game::UiFrameService& ui,
    VulkanLogoServices services) {
    return std::make_shared<Runtime>(host, backend, std::move(reader), global, menu, ui, std::move(services));
}
}
