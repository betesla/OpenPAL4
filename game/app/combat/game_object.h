#pragma once
#include "core/objects/game_object_frame_lifecycle.h"
#include <array>
namespace pal4::portable {
class ChapterCombatSystemOwner;class CombatActorManagerIdentity;class CombatCameraProvider;class EffectSystemRegistry;class EffectGroupRenderer;class ChapterApplicationStates;class ICombatScreenCatalog;
}
namespace pal4::sdl_game {
// Borrows real process and camera-slot identities in the System's ObjectMemory.
class ChapterCombatGameObject final : public IGameObjectFrameLifecycleRuntime {
public:
    ChapterCombatGameObject(portable::ChapterCombatSystemOwner&,portable::CombatActorManagerIdentity&,
        portable::EffectSystemRegistry&,portable::CombatCameraProvider&,portable::ICombatScreenCatalog&,
        portable::ChapterApplicationStates&,portable::EffectGroupRenderer& geometry);
    ~ChapterCombatGameObject() override;
    ChapterCombatGameObject(const ChapterCombatGameObject&)=delete;
    ChapterCombatGameObject& operator=(const ChapterCombatGameObject&)=delete;
    void Deinitialize();
    std::uint32_t ReadWord(std::uint32_t) override;
    void WriteWord(std::uint32_t,std::uint32_t) override;
    void WriteByte(std::uint32_t,std::uint8_t) override;
    std::uint32_t Allocate(std::uint32_t) override;
    void Free(std::uint32_t) override;
    void InitEffectSystem(std::uint32_t) override;
    void ResetManager(std::uint32_t) override;
    void CleanupTree(std::uint32_t,std::uint32_t) override;
    void GetFirstElement(std::uint32_t,std::uint32_t) override;
    std::uint32_t NextNode(std::uint32_t) override;
    void RemoveNode(std::uint32_t,std::uint32_t) override;
    std::uint32_t DestroyEffectSystem(std::uint32_t) override;
    void DisableEffectSystem(std::uint32_t) override;
    std::uint32_t GameInstance() override;
    std::uint32_t CombatSystem() override;
    std::uint32_t CurrentCameraSlot(std::uint32_t) override;
    void EnableEffectSystem(std::uint32_t,std::uint32_t,std::uint32_t) override;
    std::uint32_t InitializeManagers(std::uint32_t) override;
private:
    portable::ChapterCombatSystemOwner& system_;portable::CombatActorManagerIdentity& manager_;
    portable::EffectSystemRegistry& registry_;portable::CombatCameraProvider& camera_;
    portable::ICombatScreenCatalog& catalog_;
    portable::ChapterApplicationStates& application_;portable::EffectGroupRenderer& geometry_;
    std::array<std::uint32_t,1> game_identity_{},camera_slot_{};
    std::uint32_t game_token_{},camera_slot_token_{};
};
}
