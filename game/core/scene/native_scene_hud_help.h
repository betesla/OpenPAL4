#pragma once
#include "core/scene/minimap_scene_ui_actions.h"
#include <functional>
namespace pal4 {
class IGameArenaLoadRuntime;
class NativeHelpWindow;
// Original HelpClick's event/document/ModalFrame boundary. All XML handles
// belong to the borrowed game runtime; this adapter owns only the name scope.
class NativeSceneHudHelpRuntime final:public IMinimapSceneUiHelpRuntime {
public:
    NativeSceneHudHelpRuntime(IGameArenaLoadRuntime&,NativeHelpWindow&,
        std::uint32_t game,std::uint32_t manager,std::function<std::uint32_t(std::uint32_t)> read);
    std::uint32_t ReadWord(std::uint32_t)override;
    std::uint32_t InitializeDocument()override;
    void DestroyDocument(std::uint32_t)override;
    std::uint32_t FindFrame(std::uint32_t,std::uint32_t)override;
    void BeginFrameName(std::string_view)override;
    void EndFrameName()override;
    MinimapSceneUiAttributeLookup FindAttribute(std::uint32_t,std::string_view)override;
    std::uint32_t CreateFrameAttribute(std::string_view,std::uint32_t)override;
    void AddAttribute(std::uint32_t,std::uint32_t)override;
    void DestroyAttribute(std::uint32_t)override;
    void SetExistingAttribute(std::uint32_t,std::uint32_t)override;
    std::uint32_t Game()override;
    void InitializeStateAndUi(std::uint32_t,std::uint32_t,std::uint32_t)override;
    std::uint32_t FrameManager()override;
    void ProcessEvent(std::uint32_t,std::uint32_t,MinimapSceneUiEventData)override;
    void SetWindowVisible(std::uint32_t,bool)override;
    bool DialogIsVisible(std::uint32_t)override;
    std::uint32_t MinimapManager()override;
    void WriteByte(std::uint32_t,std::uint8_t)override;
    void PlayMusic(std::string_view,std::uint32_t)override;
    std::uint32_t ActorControl()override;
    std::int32_t ActorControlMode(std::uint32_t)override;
    void SetActorControlMode(std::uint32_t,std::uint32_t,std::int32_t)override;
    void UpdateCharacterMovementState(std::uint32_t)override;
    std::uint32_t InputManager()override;
    void ResetInputState(std::uint32_t)override;
private:
    IGameArenaLoadRuntime& config_;NativeHelpWindow& help_;std::uint32_t game_,manager_;
    std::function<std::uint32_t(std::uint32_t)> read_;bool name_scope_{};
};
}
