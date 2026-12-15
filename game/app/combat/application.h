#pragma once
#include "platform.h"
#include "effects.h"
#include "media/audio/openal_sound_3d.h"
#include "media/audio/sound_asset.h"
#include <functional>
#include <memory>
struct SDL_Window;
union SDL_Event;
class ChapterUiFrameManager;
namespace pal4 {class ICombatSystemStartRenderRuntime;class IGlobalKeyDownSpecialRuntime;}
namespace pal4::portable {class ChapterCombatScripts;class CombatCameraProvider;class CombatSceneRender;class RenderBackend;}
namespace pal4::sdl_game {
class ChapterCombatAudio;class ChapterCombatInput;class Media;class SdlCombatRenderCallbackSlot;
// The factory must return the application's actual render, scene, UI, task,
// actor, frame and retirement services. All borrowed dependencies outlive Close.
class ChapterCombatApplication final {
public:
    using InputFactory=std::function<std::unique_ptr<portable::ICombatStartInputCallback>(portable::CombatStartOwner&)>;
    using PlatformFactory=std::function<ChapterCombatPlatformInputs(ChapterCombatEffects&,
        ChapterCombatAudio&,ChapterUiFrameManager&,InputFactory)>;
    ChapterCombatApplication(portable::ChapterApplicationStates&,portable::ChapterCombatScripts&,
        portable::ChapterCombatSystemOwner&,portable::RenderBackend&,
        SdlCombatRenderCallbackSlot&,SDL_Window*,NativeScriptEventRouter&,
        portable::SoundReader,std::uint64_t,portable::OpenAlDistanceModel,
        portable::EffectPlayback::PlanLoader,portable::EffectTextures&,portable::GameplayCrtRandom&,
        portable::ParticleCounts&,portable::EffectObjectCounts&,portable::EffectRangeRandom&,
        INativeEffectSound&,Media&,IGlobalKeyDownSpecialRuntime*,PlatformFactory,
        std::function<void()> factory_failure_cleanup,ChapterUiFrameManager* shared_frames=nullptr);
    ~ChapterCombatApplication();
    ChapterCombatApplication(const ChapterCombatApplication&)=delete;
    ChapterCombatApplication& operator=(const ChapterCombatApplication&)=delete;
    ChapterCombatPlatform& Platform() noexcept;
    ChapterCombatInput& Input();
    void ObserveEvent(const SDL_Event&) noexcept;
    bool DispatchPointer();
    void PumpAudio();
    void PauseAudio(bool paused) noexcept;
    void SetElapsed(float);
    void ClosePlatform();
    void Close();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
