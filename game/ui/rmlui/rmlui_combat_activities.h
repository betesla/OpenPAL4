#pragma once

#include "../../app/combat/scene_platform.h"
#include "rmlui_combat_pages.h"
#include <array>
#include <memory>

class ChapterUiFrameManager;
class ChapterUiInputServices;
namespace pal4::sdl_game {

// Owns the original activity stack, events and +416 UI timer. The input
// services are borrowed from the actual application/media owner.
class RmlCombatActivities final : public ICombatUiFrameManager {
public:
    using Key=std::function<bool(std::uint32_t)>;
    using Keys=std::array<Key,4>;

    explicit RmlCombatActivities(::ChapterUiInputServices&);
    ~RmlCombatActivities() override;
    RmlCombatActivities(const RmlCombatActivities&)=delete;
    RmlCombatActivities& operator=(const RmlCombatActivities&)=delete;
    void EnableFrameManager() override;
    ::ChapterUiFrameManager& Manager() noexcept;
    void Bind(Keys);
    void Sync(const std::array<bool,4>& visible);
    void Unbind();
    bool DispatchKey(std::uint32_t);
    // Called from the simulation's Combat UI update, separately from drawing.
    void Advance(float elapsed);
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
