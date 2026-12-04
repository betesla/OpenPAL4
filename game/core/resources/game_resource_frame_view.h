#pragma once
#include "core/resources/game_resource_manager.h"
#include <span>
namespace pal4 {
// Non-owning original resource prefix within an actual actor/monster object.
// No object reinterpret_cast, copied state or second policy implementation.
// The caller retains the canonical storage throughout every synchronous call.
class GameResourceFrameView {
public:
    static constexpr std::size_t word_count=92;
    explicit GameResourceFrameView(std::span<std::uint32_t,word_count> storage):words(storage){}
    GameResourceFrameView(GameResourceManager& owner):words(owner.words){}
    std::span<std::uint32_t,word_count> words;
    void Construct();
    [[nodiscard]] bool CleanupCamera(IGameResourceManagerRuntime&);
    [[nodiscard]] std::uint32_t RenderCamera(std::uint32_t enabled,std::uint32_t context,IGameResourceManagerRuntime&);
    [[nodiscard]] bool UpdateAndRenderClump(float,IGameResourceFrameRuntime&,IRwDictSchemaUpdateRuntime&);
    [[nodiscard]] bool RenderClump(std::uint32_t camera,IGameResourceManagerRuntime&);
    [[nodiscard]] bool RenderClump2(std::uint32_t camera,IGameResourceManagerRuntime&);
    void FinalizeClumpLoad(IGameResourcePoseRuntime&);
    [[nodiscard]] std::uint32_t RebuildClumpFrame(IGameResourcePoseRuntime&,bool update_main);
    [[nodiscard]] std::uint32_t CalculateBoundingBox(IGameResourcePoseRuntime&);
    [[nodiscard]] std::uint32_t UpdateClumpTransform(const ResourceVec3&,bool relative,IGameResourcePoseRuntime&);
    void UpdateClumpRotation(const ResourceVec3&,bool relative,IGameResourcePoseRuntime&);
    void UpdateClumpPosition(const ResourceVec3&,bool relative,IGameResourcePoseRuntime&);
    [[nodiscard]] std::uint32_t ResetClumpTransform(IGameResourcePoseRuntime&);
};
static_assert(GameResourceFrameView::word_count==std::tuple_size_v<decltype(GameResourceManager::words)>);
}
