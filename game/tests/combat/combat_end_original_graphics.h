#pragma once
#include <filesystem>
#include <memory>
struct SDL_Window;
class ChapterUiSession;class ChapterCombatUi;class ChapterUiFrameManager;class ChapterCombatHints;
namespace pal4 {class NativeScriptEventRouter;class ICombatSystemFrameServices;class ICombatSystemStartRenderRuntime;}
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatStartOwner;class RenderBackend;
class CombatSceneRender;class CombatCameraProvider;class GameCameraSystem;struct ChapterHost;
// Owns one EGL/GLES context shared by the real librw backend and CEGUI.
// Its frame-phase provider and System/router outlive this fixture.
class CombatEndOriginalGraphics final {
public:
    CombatEndOriginalGraphics(const std::filesystem::path&,ChapterCombatSystemOwner&,
                              NativeScriptEventRouter&,ICombatSystemFrameServices&);
    ~CombatEndOriginalGraphics();
    CombatEndOriginalGraphics(const CombatEndOriginalGraphics&)=delete;
    CombatEndOriginalGraphics& operator=(const CombatEndOriginalGraphics&)=delete;
    void BindStart(CombatStartOwner&);
    void UnbindStart();
    [[nodiscard]] RenderBackend& Backend();
    [[nodiscard]] CombatSceneRender& Renderer();
    [[nodiscard]] CombatCameraProvider& Camera();
    [[nodiscard]] GameCameraSystem& Cameras();
    [[nodiscard]] ChapterUiSession& UiSession();
    [[nodiscard]] ChapterCombatUi& Ui();
    [[nodiscard]] ChapterHost& Host();
    [[nodiscard]] ChapterUiFrameManager& Frames();
    [[nodiscard]] ChapterCombatHints& Hints();
    [[nodiscard]] SDL_Window* Window();
    [[nodiscard]] ICombatSystemStartRenderRuntime& RenderSlot();
private:struct Impl;std::unique_ptr<Impl> impl_;
};
}
