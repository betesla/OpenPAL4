#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <functional>
#include <memory>
#include <string>

namespace pal4::portable {
class SceneHudMovementBinding {
public:
    void Bind(const void* owner,std::function<void()> update,
              std::function<std::uint8_t()> pointer_input_flag={});
    void Unbind(const void* owner) noexcept;
    void RequireBound() const;
    void Update() const;
    // Original 4C02E0 reads portrait+F6, the HUD mouse-down/up gate.
    // It is unrelated to the countdown duration or StaticTimer visibility.
    [[nodiscard]] std::uint8_t PointerInputFlag() const;
private:
    const void* owner_{};
    std::function<void()> update_;
    std::function<std::uint8_t()> pointer_input_flag_;
};
// CPU visibility/input state; original HUD drawing belongs to the shared compositor.
struct SceneUi {
    std::uint32_t game_state{1},scene_events{},interaction_resets{};
    std::uint32_t help_topic{}; // UIFrameManager+0x144; original HUD show sets1.
    bool hud_visible{},jump_hint_visible{},progress_visible{};
    std::array<float,2> jump_hint_position{};
    float jump_progress{};
    bool minimap_expanded{true}; // Original HUD constructor's +0xf5, retained across scene loads.
    std::string cursor{"default.cur"};
    // True only if the state gate actually delivered the HUD event.
    bool ShowScene(bool visible);
    // WorldState sends this event directly, without the state-query gate used
    // by ShowScene for controller-driven visibility changes.
    void OnWorldActorEvent(bool visible);
    void HideInteraction();
};
void WriteSceneUiReport(std::ostream& output,const SceneUi& ui);
} // namespace pal4::portable
