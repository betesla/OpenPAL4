#pragma once

#include "core/scripting/script_npc_lifecycle.h"

#include <cstdint>

namespace pal4 {

class NativeArenaNpcSceneLoader;
class IBaseObjectMaterialRuntime;

// Binds visibility and scripted creation/deletion to the current NPC owner.
class NativeScriptNpcVisibilityRuntime final : public IScriptNpcLifecycleRuntime {
public:
    NativeScriptNpcVisibilityRuntime(NativeArenaNpcSceneLoader& npcs,
                                     std::uint32_t arena,std::uint32_t game=0u,
                                     IBaseObjectMaterialRuntime* materials=nullptr)
        : npcs_(npcs), arena_(arena),game_(game),materials_(materials) {}

    [[nodiscard]] std::uint32_t NpcManager() override;
    [[nodiscard]] std::uint32_t FindNpc(
        std::uint32_t manager, std::string_view name) override;
    [[nodiscard]] std::uint32_t ArenaManager() override;
    [[nodiscard]] std::uint32_t LeaveNpcScript(
        std::uint32_t arena, std::uint32_t npc) override;
    void SetStateFlag(std::uint32_t npc, std::uint32_t flag) override;
    [[nodiscard]] std::uint32_t EnterNpcScript(
        std::uint32_t arena, std::uint32_t npc) override;
    std::uint32_t ReadWord(std::uint32_t address) override;
    void WriteWord(std::uint32_t address,std::uint32_t value) override;
    std::uint32_t CreateOrGetInfo(std::uint32_t manager,std::string_view name,
        std::string_view resource,std::array<std::uint32_t,3> position,
        std::array<std::uint32_t,3> rotation) override;
    std::uint32_t CreateAndLoadNpc(std::uint32_t manager,std::uint32_t name,
        std::uint32_t resource,std::uint32_t position,std::uint32_t rotation,
        std::uint32_t info,std::uint32_t enabled) override;
    void DeleteNpc(std::uint32_t manager,std::uint32_t name) override;
    std::uint32_t RemoveNpcInfo(std::uint32_t manager,std::uint32_t name) override;

private:
    NativeArenaNpcSceneLoader& npcs_;
    std::uint32_t arena_;
    std::uint32_t game_;
    IBaseObjectMaterialRuntime* materials_;
};

}  // namespace pal4
