#pragma once
#include "core/session/state_registry.h"
#include <functional>
#include <memory>

namespace pal4::portable {
// All callbacks bind actual application resources and outlive this state.
// The Logo callback must defer the transition until state dispatch returns.
struct ChapterGameOverServices {
    std::function<void()> reset_screen_effect;
    std::function<void()> open_ui_package;
    // Loads CombatOver.PNG while the original UI package scope is open.
    std::function<void()> load_image;
    std::function<void()> close_ui_package;
    std::function<void()> release_image;
    std::function<void(std::uint32_t,std::uint32_t,std::uint32_t,std::uint8_t)> draw_image;
    std::function<void()> request_logo;
    std::uint32_t width{},height{};
};
class ChapterGameOverState final : public IChapterState {
public:
    explicit ChapterGameOverState(ChapterGameOverServices);
    ~ChapterGameOverState() override;
    ChapterGameOverState(const ChapterGameOverState&)=delete;
    ChapterGameOverState& operator=(const ChapterGameOverState&)=delete;
    std::uint32_t Id() const noexcept override {return 7u;}
    bool Enter(std::uint32_t previous,std::uint32_t argument) override;
    void Leave(std::uint32_t next) override;
    std::uint32_t Update(float elapsed) override;
    void Render(std::uint32_t frame) override;
    bool NeedsLeave() const noexcept override;
    bool CanRetire() const noexcept override;
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
}
